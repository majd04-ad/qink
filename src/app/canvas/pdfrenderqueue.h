// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PDFRENDERQUEUE_H
#define PDFRENDERQUEUE_H

#include "core/formats/pdfreader.h"

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <tuple>
#include <vector>

// Draws PDF pages on a thread of its own, so that the pen and scrolling never wait for poppler, and
// keeps the pictures drawn, within a budget. One per canvas. Pictures are told apart by the PDF's
// entry name (its hash), the page and the size in pixels, so a result for a document no longer shown
// harms nothing.
class PdfRenderQueue : public QObject
{
    Q_OBJECT

public:
    struct Request {
        QInkDoc::PdfRef source;
        int pageIndex = 0;
        QSize size;
    };
    // Draws a page; runs on the queue's thread. A null image is a page that cannot be drawn. abort
    // turns true when the queue is going away: the drawing should stop.
    using RenderFunction = std::function<QImage(const QInkDoc::PdfRef &source, int pageIndex, QSize size, const std::atomic<bool> &abort)>;

    // The most the pictures kept may take, in bytes, the pages wanted now aside.
    static constexpr qint64 DefaultBudget = 256LL * 1024 * 1024;

    explicit PdfRenderQueue(QObject *parent = nullptr);
    // Waits for the page being drawn, if any, and drops the rest.
    ~PdfRenderQueue() override;

    // The picture of the page at this size if drawn, else the one drawn at the size nearest to it
    // (for the caller to stretch until the sharp one comes), else a null image.
    QImage picture(const QInkDoc::PdfRef &source, int pageIndex, QSize size) const;
    // Whether the picture of this size is drawn.
    bool hasPicture(const QInkDoc::PdfRef &source, int pageIndex, QSize size) const;
    // Draws these, in this order, unless drawn already or failed before at that size; requests not
    // in the list are dropped. The pictures of these are never dropped for the budget.
    void request(const std::vector<Request> &wanted);
    // The PDFs the document shows, by entry name: the pictures and readers of any other are let go.
    void keepOnly(const std::set<QString> &entryNames);

    // Lets go of all pictures and readers, and of what is drawn for earlier requests, until pages are
    // requested again.
    void rest();

    // While hold() is true, pictures drawn are held back, not kept or told, so that nothing drawn
    // meanwhile shows them; releaseHeld() takes them.
    void setHold(std::function<bool()> hold);
    void releaseHeld();

    // For tests: how pages are drawn (poppler, by default), the budget, the pictures drawn, how many
    // of them were drawn on the main thread (always 0), the requests waiting, and the bytes kept.
    void setRenderFunction(RenderFunction render);
    void setBudget(qint64 bytes);
    int renderedCount() const;
    int renderedOnMainThread() const;
    int waiting() const;
    qint64 cachedBytes() const;
    int readerCount() const; // poppler documents open on the queue's thread

signals:
    // The picture of the page at size is drawn.
    void ready(const QString &entryName, int pageIndex, QSize size);

private:
    using Key = std::tuple<QString, int, int, int>; // entry name, page, width, height
    struct Picture {
        QImage image;
        quint64 used = 0;
    };

    static Key keyOf(const QInkDoc::PdfRef &source, int pageIndex, QSize size);
    void run();
    // Takes a result on the main thread, or holds it back.
    void deliver(const Key &key, const QImage &image);
    void take(const Key &key, const QImage &image);
    void dropOverBudget();

    // Used on the main thread only.
    std::map<Key, Picture> m_pictures;
    std::set<Key> m_failed;
    std::set<Key> m_wanted;
    bool m_resting = false; // rest()
    mutable quint64 m_uses = 0;
    qint64 m_bytes = 0;
    qint64 m_budget = DefaultBudget;
    int m_waitingResults = 0; // drawn, not yet taken
    std::function<bool()> m_hold;
    std::vector<std::pair<Key, QImage>> m_held;

    // Shared with the thread, under m_mutex.
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Request> m_queue;
    bool m_stop = false;
    bool m_busy = false;
    // Being drawn, or drawn and not yet taken: not asked for again meanwhile.
    std::set<Key> m_inFlight;
    RenderFunction m_render;
    std::set<QString> m_keep; // the PDFs whose readers the thread keeps
    bool m_dropReaders = false; // m_keep changed: the thread lets go of the others' readers

    std::atomic<int> m_rendered = 0;
    std::atomic<int> m_renderedOnMainThread = 0;
    std::atomic<int> m_readerCount = 0;
    std::atomic<bool> m_abort = false; // set as the queue goes: the page being drawn is stopped
    std::thread m_thread;
};

#endif // PDFRENDERQUEUE_H
