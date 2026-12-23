// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/pagedrawqueue.h"
#include "core/logging.h"

#include <QThread>

#include <algorithm>
#include <new>

namespace
{
std::atomic_bool threadedDrawing = true;
std::atomic<int> wholeDrawings = 0; // see drawnToTheEnd()
}

PageDrawQueue::PageDrawQueue(QObject *parent)
    : QObject(parent)
{
    m_pool.setMaxThreadCount(threadsFor(QThread::idealThreadCount()));
    m_pool.setThreadPriority(QThread::LowPriority);
}

PageDrawQueue::~PageDrawQueue()
{
    {
        const std::lock_guard lock(m_mutex);
        m_waiting.clear();
    }
    for (auto &[sequence, entry] : m_jobs) {
        entry.job->stop = true;
    }
    m_pool.waitForDone();
    // The results posted meanwhile go with this object; the pages are let go here, on the GUI
    // thread.
}

void PageDrawQueue::setThreaded(bool threaded)
{
    threadedDrawing = threaded;
}

bool PageDrawQueue::threaded()
{
    return threadedDrawing;
}

int PageDrawQueue::threadsFor(int idealThreadCount)
{
    return std::max(1, idealThreadCount - 1);
}

bool PageDrawQueue::same(const Entry &entry, const PageDrawRequest &request)
{
    // In place: the job's request (its page held beside it) is not copied for each comparison.
    const PageDrawRequest &asked = entry.job->request;
    return asked.pageNum == request.pageNum && asked.generation == request.generation && entry.page && request.page
        && entry.page->revision() == request.page->revision() && asked.settings == request.settings && asked.region == request.region
        && asked.pdf.cacheKey() == request.pdf.cacheKey() && entry.over == request.over;
}

void PageDrawQueue::request(std::vector<PageDrawRequest> wanted)
{
    if (!threaded()) {
        for (PageDrawRequest &request : wanted) {
            request.sequence = ++m_sequence;
            QImage image = PageRenderer::draw(*request.page, request.settings, request.region, request.pdf, nullptr, request.over.get());
            PageDrawResult result{std::move(request), std::move(image)};
            emit drawn(result);
        }
        return;
    }
    std::vector<quint64> dropped;
    {
        const std::lock_guard lock(m_mutex);
        std::deque<std::shared_ptr<Job>> order;
        std::vector<quint64> kept;
        for (PageDrawRequest &request : wanted) {
            const auto found = std::find_if(m_jobs.begin(), m_jobs.end(), [&request](const auto &item) {
                const Entry &entry = item.second;
                return !entry.job->stop && same(entry, request);
            });
            if (found != m_jobs.end()) {
                kept.push_back(found->first);
                if (!found->second.job->started) {
                    order.push_back(found->second.job);
                }
                continue;
            }
            request.sequence = ++m_sequence;
            auto job = std::make_shared<Job>();
            job->page = request.page.get();
            job->over = request.over.get();
            Entry entry{job, std::move(request.page), std::move(request.over)};
            job->request = std::move(request);
            order.push_back(job);
            kept.push_back(job->request.sequence);
            m_jobs.emplace(job->request.sequence, std::move(entry));
        }
        for (auto &[sequence, entry] : m_jobs) {
            if (std::find(kept.cbegin(), kept.cend(), sequence) != kept.cend()) {
                continue;
            }
            if (entry.job->started) {
                entry.job->stop = true; // let go when its worker reports
            } else {
                dropped.push_back(sequence); // never started now: let go at once
            }
        }
        m_waiting = std::move(order);
        const int wantedWorkers = std::min(static_cast<int>(m_waiting.size()), m_pool.maxThreadCount());
        while (m_workers < wantedWorkers) {
            ++m_workers;
            m_pool.start([this] {
                work();
            });
        }
    }
    for (const quint64 sequence : dropped) {
        m_jobs.erase(sequence);
    }
}

void PageDrawQueue::work()
{
    for (;;) {
        std::shared_ptr<Job> job;
        {
            const std::lock_guard lock(m_mutex);
            if (m_waiting.empty()) {
                --m_workers;
                return;
            }
            job = std::move(m_waiting.front());
            m_waiting.pop_front();
            job->started = true;
            ++m_running;
        }
        if (QThread::currentThread() == thread()) {
            ++m_drawnOnMainThread;
        }
        QImage image;
        if (!job->stop) {
            try {
                image = PageRenderer::draw(*job->page, job->request.settings, job->request.region, job->request.pdf, &job->stop, job->over);
            } catch (const std::bad_alloc &) {
                // The page keeps what it shows until it is drawn again. Thrown on, it would end QInk.
                qCWarning(lcUi) << "Not enough memory to draw a page";
            }
        }
        const bool stopped = job->stop;
        if (!stopped && !image.isNull()) {
            ++wholeDrawings;
        }
        const quint64 sequence = job->request.sequence;
        job.reset();
        {
            const std::lock_guard lock(m_mutex);
            --m_running;
        }
        QMetaObject::invokeMethod(
            this,
            [this, sequence, image = std::move(image), stopped]() mutable {
                finish(sequence, std::move(image), stopped);
            },
            Qt::QueuedConnection);
    }
}

void PageDrawQueue::finish(quint64 sequence, QImage image, bool stopped)
{
    const auto found = m_jobs.find(sequence);
    if (found == m_jobs.end()) {
        return;
    }
    const Entry entry = std::move(found->second);
    m_jobs.erase(found);
    if (stopped || entry.job->stop || image.isNull()) {
        return;
    }
    PageDrawResult result{entry.job->request, std::move(image)};
    result.request.page = entry.page;
    result.request.over = entry.over;
    emit drawn(result);
}

bool PageDrawQueue::started(const PageDrawRequest &request) const
{
    const std::lock_guard lock(m_mutex);
    return std::any_of(m_jobs.cbegin(), m_jobs.cend(), [&request](const auto &item) {
        return !item.second.job->stop && item.second.job->started && same(item.second, request);
    });
}

std::optional<PageDrawRequest> PageDrawQueue::begunWhole(size_t pageNum, quint64 generation, const PageRenderer::Settings &settings, qint64 pdfKey) const
{
    const std::lock_guard lock(m_mutex);
    for (const auto &[sequence, entry] : m_jobs) {
        const PageDrawRequest &asked = entry.job->request;
        if (entry.job->started && !entry.job->stop && asked.region.isEmpty() && asked.pageNum == pageNum && asked.generation == generation
            && asked.settings == settings && asked.pdf.cacheKey() == pdfKey) {
            PageDrawRequest request = asked;
            request.page = entry.page;
            request.over = entry.over;
            return request;
        }
    }
    return std::nullopt;
}

int PageDrawQueue::waiting() const
{
    const std::lock_guard lock(m_mutex);
    return static_cast<int>(m_waiting.size());
}

int PageDrawQueue::running() const
{
    const std::lock_guard lock(m_mutex);
    return m_running;
}

quint64 PageDrawQueue::nextSequence() const
{
    return m_sequence + 1;
}

int PageDrawQueue::unfinished() const
{
    return static_cast<int>(m_jobs.size());
}

int PageDrawQueue::drawnToTheEnd()
{
    return wholeDrawings;
}

int PageDrawQueue::drawnOnMainThread() const
{
    return m_drawnOnMainThread;
}
