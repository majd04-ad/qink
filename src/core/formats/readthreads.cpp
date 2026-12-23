// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/readthreads.h"
#include "core/formats/loadprogress.h"
#include "core/formats/xmlpieces.h"

#include <QCoreApplication>
#include <QSemaphore>
#include <QThread>

#include <atomic>
#include <exception>
#include <memory>
#include <mutex>
#include <utility>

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
        std::mutex mutex;
        std::exception_ptr thrown; // the first; under the mutex
        QSemaphore finished;
        void give(std::exception_ptr exception)
        {
            const std::lock_guard lock(mutex);
            if (!thrown) {
                thrown = std::move(exception);
            }
            stop = true;
        }
    };
    const auto state = std::make_shared<State>();
    for (size_t i = 0; i < count; ++i) {
        try {
            pool().start([state, &read, i] {
                try {
                    if (!state->stop && !read(i, state->stop)) {
                        state->failed = true;
                        state->stop = true;
                    }
                } catch (...) {
                    state->give(std::current_exception());
                }
                state->finished.release();
            });
        } catch (...) {
            // Not even started; those that are read from the caller's stack and are waited for.
            state->give(std::current_exception());
            state->finished.release();
        }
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
    if (state->thrown) {
        std::rethrow_exception(state->thrown);
    }
    return !state->stop && !state->failed;
}

} // namespace QInkDoc::ReadThreads
