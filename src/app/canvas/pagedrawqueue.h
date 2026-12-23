// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGEDRAWQUEUE_H
#define PAGEDRAWQUEUE_H

#include "app/canvas/pagerenderer.h"
#include "core/model/page.h"

#include <QImage>
#include <QObject>
#include <QRectF>
#include <QThreadPool>

#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

// A page to draw: a copy of it that never changes (shared, as PageList::share gives it), at a zoom
// and display scale, whole or a region of it, over the picture of its PDF page.
struct PageDrawRequest {
    size_t pageNum = 0;
    quint64 generation = 0; // the canvas's order of pages when asked: a result for another is stale
    std::shared_ptr<const QInkDoc::Page> page;
    PageRenderer::Settings settings;
    QRectF region; // in logical pixels of the page's picture; empty: the whole page
    QImage pdf;
    // Drawn over the page's elements, its elements alone: a thumbnail's selection shown. Requests
    // are the same only with the same copy of it.
    std::shared_ptr<const QInkDoc::Page> over;
    quint64 sequence = 0; // set by the queue, rising: a later request has a higher one
};

struct PageDrawResult {
    PageDrawRequest request;
    QImage image; // as PageRenderer::draw draws it
};

// Draws pages on worker threads, so that a page coming into view, a zoom or an edit never makes the
// pen or scrolling wait (ADR 0042). One per canvas, and one for the thumbnails. Workers draw from
// copies of pages that never change; the copies are held, and let go, on the GUI thread. The
// workers run at low priority and leave one core to the GUI thread.
class PageDrawQueue : public QObject
{
    Q_OBJECT
public:
    explicit PageDrawQueue(QObject *parent = nullptr);
    // Stops the pages being drawn and waits for them; the rest are dropped.
    ~PageDrawQueue() override;

    // Draws these, in this order. Requests waiting that are not among them are dropped, and pages
    // being drawn that are not are stopped: their pictures never come. Two requests are the same
    // when their page number, generation, page revision, settings, region and PDF picture match, and
    // they have the same copy of over; one asked for again is not drawn twice.
    void request(std::vector<PageDrawRequest> wanted);

    // While false, request() draws on the calling thread before it returns (tests, benchmark).
    static void setThreaded(bool threaded);
    static bool threaded();
    // Workers for a machine of this many cores: one core left to the GUI thread, at least one.
    static int threadsFor(int idealThreadCount);

    int waiting() const; // requests not yet started
    // Whether the drawing of a request asked for (the same, as request() has it) has begun: on the
    // GUI thread. Not threaded, none has.
    bool started(const PageDrawRequest &request) const;
    int running() const; // pages being drawn
    // Requests whose pages the queue still holds: waiting, being drawn, or drawn or stopped and not
    // yet handled on the GUI thread. On the GUI thread.
    int unfinished() const;
    // The whole page being drawn for these, if its drawing has begun, of whatever revision: asked
    // for again as it is, it is let finish. On the GUI thread.
    std::optional<PageDrawRequest> begunWhole(size_t pageNum, quint64 generation, const PageRenderer::Settings &settings, qint64 pdfKey) const;
    int drawnOnMainThread() const; // pages drawn on the GUI thread while threaded: always 0
    // Pages drawn to the end on worker threads, of all queues, those gone too (tests).
    static int drawnToTheEnd();
    // The sequence the next request will have: every request asked before has a lower one.
    quint64 nextSequence() const;

signals:
    // A page is drawn; on the GUI thread. A receiver may move the result away, the picture with
    // it: it is the picture's only copy, which a QPixmap takes over without copying its pixels.
    void drawn(PageDrawResult &result);

private:
    // Shared by the GUI thread and the worker drawing it.
    struct Job {
        PageDrawRequest request; // without its pages: the worker never holds a page's last copy
        const QInkDoc::Page *page = nullptr; // what the worker reads, held by m_jobs
        const QInkDoc::Page *over = nullptr; // likewise
        std::atomic_bool stop = false;
        bool started = false; // under m_mutex
    };
    // On the GUI thread: a job and its page, held until the job is drawn or stopped.
    struct Entry {
        std::shared_ptr<Job> job;
        std::shared_ptr<const QInkDoc::Page> page;
        std::shared_ptr<const QInkDoc::Page> over;
    };

    // Whether a job is of the same drawing as a request (see request()).
    static bool same(const Entry &entry, const PageDrawRequest &request);
    // A worker: draws jobs from the front of m_waiting until none are left.
    void work();
    // On the GUI thread: a job drawn (or stopped, image null) is let go, its picture told.
    void finish(quint64 sequence, QImage image, bool stopped);

    QThreadPool m_pool;
    // On the GUI thread: every job not yet finished, by sequence, holding its page.
    std::map<quint64, Entry> m_jobs;
    quint64 m_sequence = 0;

    // Shared with the workers, under m_mutex.
    mutable std::mutex m_mutex;
    std::deque<std::shared_ptr<Job>> m_waiting;
    int m_workers = 0; // worker loops started and not yet ended
    int m_running = 0;

    std::atomic<int> m_drawnOnMainThread = 0;
};

#endif // PAGEDRAWQUEUE_H
