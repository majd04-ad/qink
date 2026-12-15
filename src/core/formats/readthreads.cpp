// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/readthreads.h"
#include "core/formats/loadprogress.h"
#include "core/formats/xmlpieces.h"

#include <QSemaphore>

#include <QThread>

#include <atomic>

namespace QInkDoc::ReadThreads
{

namespace
{
std::atomic<qsizetype> chosenPieceBytes = 0;
std::atomic_bool threadsEnabled = true;
}

QThreadPool &pool()
{
    static QThreadPool threads;
    static const bool made = [] {
        threads.setMaxThreadCount(QThread::idealThreadCount());
        threads.setThreadPriority(QThread::LowPriority);
        return true;
    }();
    Q_UNUSED(made);
    return threads;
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
    std::atomic_bool stop = false;
    std::atomic_bool failed = false;
    QSemaphore finished;
    for (size_t i = 0; i < count; ++i) {
        pool().start([&, i] {
            if (!stop && !read(i, stop)) {
                failed = true;
                stop = true;
            }
            finished.release();
        });
    }
    // Every read is waited for, as each reads from what lives on the caller's stack.
    do {
        if (progress) {
            progress->report(fraction());
            if (progress->cancelled()) {
                stop = true;
            }
        }
    } while (!finished.tryAcquire(static_cast<int>(count), 50));
    return !stop && !failed;
}

} // namespace QInkDoc::ReadThreads
