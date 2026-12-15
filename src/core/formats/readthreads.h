// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef READTHREADS_H
#define READTHREADS_H

#include <QThreadPool>

#include <atomic>
#include <functional>

// The threads documents are read on: pieces of pages (XmlPieces), each read on a thread of its own.
namespace QInkDoc
{
class LoadProgress;
}

namespace QInkDoc::ReadThreads
{

// The pool documents are read with: as many threads as the machine runs at once, at low priority,
// so that the window stays responsive.
QThreadPool &pool();
// How many bytes a piece holds (XmlPieces::DefaultPieceBytes when 0), for tests and the benchmark.
void setPieceBytes(qsizetype bytes);
qsizetype pieceBytes();
// Whether threads are used at all (they are by default), for tests and the benchmark.
void setEnabled(bool enabled);
bool enabled();

// Runs read(i, stop) on the pool for each i below count, and waits for all of them. Meanwhile this
// thread alone reports fraction() to progress, and turns its cancel into stop, which each read
// is to heed between pages. False if a read returned false or reading was cancelled.
// It does not handle events while it waits: a read must not wait for the thread run is called on
// (a password prompt sent to the GUI thread), so documents are read so off the GUI thread (in
// BackgroundOpen), or with a prompt that answers where it is called.
bool run(size_t count, const std::function<bool(size_t i, const std::atomic_bool &stop)> &read, const std::function<qreal()> &fraction, LoadProgress *progress);

} // namespace QInkDoc::ReadThreads

#endif // READTHREADS_H
