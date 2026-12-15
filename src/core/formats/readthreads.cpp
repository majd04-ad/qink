// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/readthreads.h"
#include "core/formats/loadprogress.h"
#include "core/formats/xmlpieces.h"

#include <QCoreApplication>
#include <QSemaphore>
#include <QThread>

#include <atomic>
#include <memory>

namespace QInkDoc::ReadThreads
{

namespace
{
std::atomic<qsizetype> chosenPieceBytes = 0;
std::atomic_bool threadsEnabled = true;
}

QThreadPool &pool()
{
    struct Pool {
        QThreadPool threads;
        Pool()
        {
            threads.setMaxThreadCount(QThread::idealThreadCount());
            threads.setThreadPriority(QThread::LowPriority);
            // Its threads end with the application, as Qt's own pool's do, not after it.
            qAddPostRoutine(+[] {
                pool().waitForDone();
            });
        }
    };
    static Pool made;
    return made.threads;
}

void setPieceBytes(qsizetype bytes)
{
    chosenPieceBytes = bytes;
}

qsizetype pieceBytes()
{
    const qsizetype bytes = chosenPieceBytes;
    return bytes > 0 ? bytes : XmlPieces::DefaultPieceBytes;
}

void setEnabled(bool enabled)
{
    threadsEnabled = enabled;
}

bool enabled()
{
    return threadsEnabled;
}

bool run(size_t count, const std::function<bool(size_t i, const std::atomic_bool &stop)> &read, const std::function<qreal()> &fraction, LoadProgress *progress)
{
    // Shared with the tasks: one may still be inside release() when this returns.
    struct State {
        std::atomic_bool stop = false;
        std::atomic_bool failed = false;
        QSemaphore finished;
    };
    const auto state = std::make_shared<State>();
    for (size_t i = 0; i < count; ++i) {
        pool().start([state, &read, i] {
            if (!state->stop && !read(i, state->stop)) {
                state->failed = true;
                state->stop = true;
            }
            state->finished.release();
        });
    }
    // Every read is waited for, as each reads from what lives on the caller's stack.
    do {
        if (progress) {
            progress->report(fraction());
            if (progress->cancelled()) {
                state->stop = true;
            }
        }
    } while (!state->finished.tryAcquire(static_cast<int>(count), 50));
    return !state->stop && !state->failed;
}

} // namespace QInkDoc::ReadThreads
