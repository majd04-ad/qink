// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/pdfrenderqueue.h"
#include "core/logging.h"

#include <QThread>

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>

PdfRenderQueue::PdfRenderQueue(QObject *parent)
    : QObject(parent)
    , m_thread(&PdfRenderQueue::run, this)
{
}

PdfRenderQueue::~PdfRenderQueue()
{
    m_abort = true; // the page being drawn is stopped, not waited for
    {
        const std::lock_guard lock(m_mutex);
        m_stop = true;
        m_queue.clear();
    }
    m_wake.notify_all();
    m_thread.join();
}

PdfRenderQueue::Key PdfRenderQueue::keyOf(const QInkDoc::PdfRef &source, int pageIndex, QSize size)
{
    return {source ? source->entryName : QString(), pageIndex, size.width(), size.height()};
}

QImage PdfRenderQueue::picture(const QInkDoc::PdfRef &source, int pageIndex, QSize size) const
{
    if (!source) {
        return QImage();
    }
    const auto exact = m_pictures.find(keyOf(source, pageIndex, size));
    if (exact != m_pictures.end()) {
        const_cast<Picture &>(exact->second).used = ++m_uses;
        return exact->second.image;
    }
    // The nearest size drawn: of the same page, the one whose width differs least.
    const QImage *nearest = nullptr;
    int nearestDistance = std::numeric_limits<int>::max();
    for (auto it = m_pictures.lower_bound({source->entryName, pageIndex, 0, 0});
         it != m_pictures.end() && std::get<0>(it->first) == source->entryName && std::get<1>(it->first) == pageIndex;
         ++it) {
        const int distance = std::abs(std::get<2>(it->first) - size.width());
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = &it->second.image;
        }
    }
    return nearest ? *nearest : QImage();
}

bool PdfRenderQueue::hasPicture(const QInkDoc::PdfRef &source, int pageIndex, QSize size) const
{
    return source && m_pictures.contains(keyOf(source, pageIndex, size));
}

void PdfRenderQueue::request(const std::vector<Request> &wanted)
{
    m_resting = false;
    m_wanted.clear();
    std::deque<Request> queue;
    for (const Request &request : wanted) {
        if (!request.source || request.size.isEmpty()) {
            continue;
        }
        const Key key = keyOf(request.source, request.pageIndex, request.size);
        if (!m_wanted.insert(key).second) {
            continue; // asked twice, as for two pages showing the same PDF page
        }
        const bool held = std::any_of(m_held.begin(), m_held.end(), [&key](const auto &result) {
            return result.first == key;
        });
        if (m_pictures.contains(key)) {
            m_pictures[key].used = ++m_uses;
        } else if (!m_failed.contains(key) && !held) {
            queue.push_back(request);
        }
    }
    {
        const std::lock_guard lock(m_mutex);
        std::erase_if(queue, [this](const Request &request) {
            return m_inFlight.contains(keyOf(request.source, request.pageIndex, request.size));
        });
        m_queue = std::move(queue);
    }
    m_wake.notify_all();
    dropOverBudget();
}

void PdfRenderQueue::rest()
{
    request({});
    keepOnly({});
    m_resting = true;
}

void PdfRenderQueue::keepOnly(const std::set<QString> &entryNames)
{
    const auto gone = [&entryNames](const Key &key) {
        return !entryNames.contains(std::get<0>(key));
    };
    for (auto it = m_pictures.begin(); it != m_pictures.end();) {
        if (gone(it->first)) {
            m_bytes -= it->second.image.sizeInBytes();
            it = m_pictures.erase(it);
        } else {
            ++it;
        }
    }
    std::erase_if(m_failed, gone);
    std::erase_if(m_wanted, gone);
    std::erase_if(m_held, [&gone](const auto &result) {
        return gone(result.first);
    });
    {
        const std::lock_guard lock(m_mutex);
        if (m_keep == entryNames) {
            return;
        }
        m_keep = entryNames;
        m_dropReaders = true;
        std::erase_if(m_queue, [&entryNames](const Request &request) {
            return !entryNames.contains(request.source->entryName);
        });
    }
    m_wake.notify_all();
}

void PdfRenderQueue::setRenderFunction(RenderFunction render)
{
    const std::lock_guard lock(m_mutex);
    m_render = std::move(render);
}

void PdfRenderQueue::setBudget(qint64 bytes)
{
    m_budget = bytes;
    dropOverBudget();
}

int PdfRenderQueue::renderedCount() const
{
    return m_rendered;
}

int PdfRenderQueue::renderedOnMainThread() const
{
    return m_renderedOnMainThread;
}

int PdfRenderQueue::waiting() const
{
    const std::lock_guard lock(m_mutex);
    return static_cast<int>(m_queue.size()) + (m_busy ? 1 : 0) + m_waitingResults + static_cast<int>(m_held.size());
}

qint64 PdfRenderQueue::cachedBytes() const
{
    return m_bytes;
}

int PdfRenderQueue::readerCount() const
{
    return m_readerCount;
}

void PdfRenderQueue::run()
{
    // A reader per PDF, each with its own poppler document, used on this thread only.
    std::map<QString, std::unique_ptr<QInkDoc::Pdf::Reader>> readers;
    while (true) {
        Request request;
        RenderFunction render;
        std::vector<std::unique_ptr<QInkDoc::Pdf::Reader>> dropped; // let go once the lock is
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] {
                return m_stop || !m_queue.empty() || m_dropReaders;
            });
            if (m_stop) {
                return;
            }
            if (m_dropReaders) {
                m_dropReaders = false;
                for (auto it = readers.begin(); it != readers.end();) {
                    if (m_keep.contains(it->first)) {
                        ++it;
                    } else {
                        dropped.push_back(std::move(it->second));
                        it = readers.erase(it);
                    }
                }
                m_readerCount = static_cast<int>(readers.size());
            }
            if (m_queue.empty()) {
                continue;
            }
            request = std::move(m_queue.front());
            m_queue.pop_front();
            render = m_render;
            m_busy = true;
            m_inFlight.insert(keyOf(request.source, request.pageIndex, request.size));
            // Readers of PDFs no longer asked for are let go.
            std::erase_if(readers, [&](const auto &reader) {
                if (reader.first == request.source->entryName) {
                    return false;
                }
                for (const Request &waiting : m_queue) {
                    if (waiting.source->entryName == reader.first) {
                        return false;
                    }
                }
                return true;
            });
            m_readerCount = static_cast<int>(readers.size());
        }

        QImage image;
        try {
            if (render) {
                image = render(request.source, request.pageIndex, request.size, m_abort);
            } else {
                std::unique_ptr<QInkDoc::Pdf::Reader> &reader = readers[request.source->entryName];
                if (!reader) {
                    reader = std::make_unique<QInkDoc::Pdf::Reader>(request.source);
                    m_readerCount = static_cast<int>(readers.size());
                }
                image = reader->render(request.pageIndex, request.size, &m_abort);
            }
        } catch (const std::bad_alloc &) {
            // As a page that cannot be drawn: it shows paper. Thrown on, it would end QInk.
            qCWarning(lcUi) << "Not enough memory to draw a page of a PDF";
        }
        ++m_rendered;
        if (QThread::currentThread() == thread()) {
            ++m_renderedOnMainThread;
        }

        const Key key = keyOf(request.source, request.pageIndex, request.size);
        {
            const std::lock_guard lock(m_mutex);
            m_busy = false;
            ++m_waitingResults;
        }
        // Taken on the main thread; dropped with the queue if it is gone by then.
        QMetaObject::invokeMethod(
            this,
            [this, key, image]() {
                deliver(key, image);
            },
            Qt::QueuedConnection);
    }
}

void PdfRenderQueue::setHold(std::function<bool()> hold)
{
    m_hold = std::move(hold);
}

void PdfRenderQueue::releaseHeld()
{
    std::vector<std::pair<Key, QImage>> held;
    held.swap(m_held);
    for (const auto &[key, image] : held) {
        take(key, image);
    }
}

void PdfRenderQueue::deliver(const Key &key, const QImage &image)
{
    {
        const std::lock_guard lock(m_mutex);
        --m_waitingResults;
        m_inFlight.erase(key);
    }
    if (m_hold && m_hold()) {
        m_held.emplace_back(key, image);
        return;
    }
    take(key, image);
}

void PdfRenderQueue::take(const Key &key, const QImage &image)
{
    if (m_resting) {
        return;
    }
    if (image.isNull()) {
        m_failed.insert(key); // not asked for again at this size
        return;
    }
    Picture &picture = m_pictures[key];
    m_bytes -= picture.image.sizeInBytes();
    picture.image = image;
    picture.used = ++m_uses;
    m_bytes += image.sizeInBytes();
    dropOverBudget();
    emit ready(std::get<0>(key), std::get<1>(key), QSize(std::get<2>(key), std::get<3>(key)));
}

void PdfRenderQueue::dropOverBudget()
{
    while (m_bytes > m_budget) {
        auto oldest = m_pictures.end();
        for (auto it = m_pictures.begin(); it != m_pictures.end(); ++it) {
            if (!m_wanted.contains(it->first) && (oldest == m_pictures.end() || it->second.used < oldest->second.used)) {
                oldest = it;
            }
        }
        if (oldest == m_pictures.end()) {
            return; // only pictures wanted now are left
        }
        m_bytes -= oldest->second.image.sizeInBytes();
        m_pictures.erase(oldest);
    }
}
