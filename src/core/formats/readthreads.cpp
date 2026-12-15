// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/readthreads.h"
#include "core/formats/xmlpieces.h"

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

} // namespace QInkDoc::ReadThreads
