// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/pagerenderer.h"
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pdfrenderqueue.h"
#include "core/formats/qinkdoc.h"

#include <QImage>
#include <QPen>

#include <algorithm>
#include <cstdlib>

PageRenderer::PageRenderer(QInkDoc::Document &document)
    : m_document(document)
{
}

const std::vector<QPixmap> &PageRenderer::buffers() const
{
    return m_buffers;
}

void PageRenderer::setQueue(PageDrawQueue *queue)
{
    m_queue = queue;
}

void PageRenderer::copyBuffersFrom(const PageRenderer &other)
{
    m_buffers = other.m_buffers;
    m_pictures = other.m_pictures;
}

void PageRenderer::clear()
{
    m_buffers.clear();
    m_pictures.clear();
    m_held.clear();
    ++m_generation;
    if (m_queue) {
        m_queue->request({});
    }
}

void PageRenderer::insertPage(size_t pageNum)
{
    if (pageNum <= m_buffers.size()) {
        m_buffers.insert(m_buffers.begin() + static_cast<long>(pageNum), QPixmap());
        m_pictures.insert(m_pictures.begin() + static_cast<long>(pageNum), Picture());
    }
    m_held.clear();
    ++m_generation;
}

void PageRenderer::removePage(size_t pageNum)
{
    if (pageNum < m_buffers.size()) {
        m_buffers.erase(m_buffers.begin() + static_cast<long>(pageNum));
        m_pictures.erase(m_pictures.begin() + static_cast<long>(pageNum));
    }
    m_held.clear();
    ++m_generation;
}

void PageRenderer::movePage(size_t from, size_t to)
{
    m_held.clear();
    ++m_generation;
    if (from >= m_buffers.size() || to >= m_buffers.size() || from == to) {
        return;
    }
    const auto rotate = [from, to](auto &items) {
        const auto begin = items.begin();
        if (from < to) {
            std::rotate(begin + static_cast<long>(from), begin + static_cast<long>(from) + 1, begin + static_cast<long>(to) + 1);
        } else {
            std::rotate(begin + static_cast<long>(to), begin + static_cast<long>(from), begin + static_cast<long>(from) + 1);
        }
    };
    rotate(m_buffers);
    rotate(m_pictures);
}

bool PageRenderer::sharp(size_t pageNum, const QImage &pdf) const
{
    const Picture &picture = m_pictures.at(pageNum);
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    if (!current(pageNum, m_settings)) {
        return false;
    }
    // Its PDF page: a picture with one is not drawn again with a picture of the PDF page of another
    // size, or none (a new window's, or one the PDF pictures' budget let go): only with one of its
    // own size, newer.
    const bool exact =
        pdf.size() == QSize(page.pixelWidth(m_settings.zoom, m_settings.devicePixelRatio), page.pixelHeight(m_settings.zoom, m_settings.devicePixelRatio));
    return !page.hasPdf() || picture.pdfKey == pdf.cacheKey() || (picture.pdfKey != 0 && !exact);
}

void PageRenderer::placeholder(size_t pageNum)
{
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const qreal dpr = m_settings.devicePixelRatio;
    QPixmap pixmap(page.pixelWidth(m_settings.zoom, dpr), page.pixelHeight(m_settings.zoom, dpr));
    pixmap.setDevicePixelRatio(dpr);
    // The paper's colour alone: its lines too would take 11 ms on a slow core for a page at 260% on
    // a 200% display, over the 8 ms a frame leaves. They come with the ink.
    pixmap.fill(page.backgroundColor());
    m_buffers.at(pageNum) = pixmap;
    m_pictures.at(pageNum) = Picture{m_settings.zoom, dpr, page.revision(), false, false, 0};
}

void PageRenderer::requestPages(const Settings &settings, size_t firstVisible, size_t lastVisible, size_t firstKept, size_t lastKept)
{
    m_settings = settings;
    const QInkDoc::PageList &pages = m_document.pages;
    const size_t count = pages.size();
    m_buffers.resize(count);
    m_pictures.resize(count);
    // The pages wanted, in the order they are drawn: those in view from the middle out, then those
    // beyond it, nearest first, as long as their pictures fit the budget.
    std::vector<size_t> order;
    size_t visibleCount = 0;
    if (count > 0) {
        lastVisible = std::min(lastVisible, count - 1);
        firstVisible = std::min(firstVisible, lastVisible);
        lastKept = std::min(std::max(lastKept, lastVisible), count - 1);
        firstKept = std::min(firstKept, firstVisible);
        const size_t middle = (firstVisible + lastVisible) / 2;
        order.push_back(middle);
        for (size_t d = 1; middle >= firstVisible + d || middle + d <= lastVisible; ++d) {
            if (middle >= firstVisible + d) {
                order.push_back(middle - d);
            }
            if (middle + d <= lastVisible) {
                order.push_back(middle + d);
            }
        }
        visibleCount = order.size();
        qint64 bytes = 0;
        bool full = false;
        for (size_t d = 1; !full && (lastVisible + d <= lastKept || firstVisible >= firstKept + d); ++d) {
            for (const bool below : {true, false}) {
                if (below ? lastVisible + d > lastKept : firstVisible < firstKept + d) {
                    continue;
                }
                const size_t pageNum = below ? lastVisible + d : firstVisible - d;
                const QInkDoc::Page &page = pages.at(pageNum);
                bytes += qint64(page.pixelWidth(settings.zoom, settings.devicePixelRatio)) * page.pixelHeight(settings.zoom, settings.devicePixelRatio) * 4;
                if (bytes > m_keptBudget) {
                    full = true;
                    break;
                }
                order.push_back(pageNum);
            }
        }
    }
    std::vector<bool> wantedPage(count, false);
    for (const size_t pageNum : order) {
        wantedPage[pageNum] = true;
    }
    for (size_t pageNum = 0; pageNum < count; ++pageNum) {
        if (!wantedPage[pageNum]) {
            m_buffers[pageNum] = QPixmap();
            m_pictures[pageNum] = Picture();
            m_held.erase(pageNum);
        }
    }
    std::vector<PageDrawRequest> wanted;
    for (size_t k = 0; k < order.size(); ++k) {
        const size_t pageNum = order[k];
        if (k < visibleCount && m_buffers[pageNum].isNull()) {
            placeholder(pageNum);
        }
        const QImage pdf = pdfPicture(pages.at(pageNum), settings);
        if (sharp(pageNum, pdf)) {
            continue;
        }
        if (const auto held = m_held.find(pageNum); held != m_held.end()) {
            const PageDrawRequest &asked = held->second->request;
            if (asked.generation == m_generation && asked.settings == settings && asked.page->revision() == pages.at(pageNum).revision()
                && asked.pdf.cacheKey() == pdf.cacheKey()) {
                continue; // drawn already, and laid in once the gesture is over
            }
        }
        if (!m_queue) {
            render(pageNum, settings);
            continue;
        }
        PageDrawRequest request;
        request.pageNum = pageNum;
        request.generation = m_generation;
        request.page = pages.share(pageNum);
        request.settings = settings;
        request.pdf = pdf;
        wanted.push_back(std::move(request));
    }
    if (m_queue) {
        m_queue->request(std::move(wanted));
    }
}

bool PageRenderer::take(PageDrawResult result)
{
    const PageDrawRequest &asked = result.request;
    const size_t pageNum = asked.pageNum;
    if (asked.generation != m_generation || !asked.region.isEmpty() || !(asked.settings == m_settings) || pageNum >= m_buffers.size() || !asked.page
        || asked.page->revision() != m_document.pages.at(pageNum).revision() || result.image.isNull()) {
        return false;
    }
    if (sharp(pageNum, asked.pdf)) {
        return false; // there already
    }
    if (m_hold && m_hold()) {
        m_held[pageNum] = std::make_shared<PageDrawResult>(std::move(result));
        return false;
    }
    lay(pageNum, result);
    return true;
}

void PageRenderer::lay(size_t pageNum, PageDrawResult &result)
{
    const PageDrawRequest &asked = result.request;
    m_buffers[pageNum] = QPixmap::fromImage(std::move(result.image)); // its pixels, not a copy
    m_pictures[pageNum] = Picture{asked.settings.zoom, asked.settings.devicePixelRatio, asked.page->revision(), true, false, asked.pdf.cacheKey()};
    m_held.erase(pageNum);
}

void PageRenderer::setHold(std::function<bool()> hold)
{
    m_hold = std::move(hold);
}

std::vector<size_t> PageRenderer::releaseHeld()
{
    std::vector<size_t> laid;
    const auto held = std::move(m_held);
    m_held.clear();
    for (const auto &[pageNum, result] : held) {
        if (take(std::move(*result))) {
            laid.push_back(pageNum);
        }
    }
    return laid;
}

qreal PageRenderer::pictureZoom(size_t pageNum) const
{
    return pageNum < m_pictures.size() && m_pictures[pageNum].ink ? m_pictures[pageNum].zoom : 0.0;
}

quint64 PageRenderer::pictureRevision(size_t pageNum) const
{
    return pageNum < m_pictures.size() && m_pictures[pageNum].ink && !m_pictures[pageNum].stale ? m_pictures[pageNum].revision : 0;
}

bool PageRenderer::current(size_t pageNum, const Settings &settings) const
{
    if (pageNum >= m_pictures.size()) {
        return false;
    }
    const Picture &picture = m_pictures[pageNum];
    return picture.ink && !picture.stale && picture.zoom == settings.zoom && picture.devicePixelRatio == settings.devicePixelRatio
        && picture.revision == m_document.pages.at(pageNum).revision();
}

void PageRenderer::pageChangedWhole(size_t pageNum)
{
    if (pageNum < m_pictures.size()) {
        m_pictures[pageNum].stale = true;
    }
}

void PageRenderer::forgetPictures()
{
    for (Picture &picture : m_pictures) {
        picture.stale = true;
    }
}

void PageRenderer::setKeptBudget(qint64 bytes)
{
    m_keptBudget = bytes;
}

void PageRenderer::render(size_t pageNum, const Settings &settings)
{
    const size_t count = m_document.pages.size();
    m_buffers.resize(count);
    m_pictures.resize(count);
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    const QImage pdf = pdfPicture(page, settings);
    m_buffers.at(pageNum) = QPixmap::fromImage(draw(page, settings, QRectF(), pdf));
    m_pictures.at(pageNum) = Picture{settings.zoom, settings.devicePixelRatio, page.revision(), true, false, pdf.cacheKey()};
    m_held.erase(pageNum);
}

void PageRenderer::setPdfPictures(const PdfRenderQueue *pictures)
{
    m_pdfPictures = pictures;
}

QImage PageRenderer::pdfPicture(const QInkDoc::Page &page, const Settings &settings) const
{
    if (!m_pdfPictures || !page.hasPdf()) {
        return QImage();
    }
    const QSize size(page.pixelWidth(settings.zoom, settings.devicePixelRatio), page.pixelHeight(settings.zoom, settings.devicePixelRatio));
    return m_pdfPictures->picture(page.pdf(), page.pdfPage(), size);
}

QRectF PageRenderer::alignedRegion(QRectF region, qreal devicePixelRatio)
{
    // Whole device pixels: a region ending partway through a pixel would fill it with the paper
    // and draw only part of a line over it again, a lighter notch in the line.
    const QRectF pixels = QRectF(QRectF(region.topLeft() * devicePixelRatio, region.bottomRight() * devicePixelRatio).toAlignedRect());
    return QRectF(pixels.topLeft() / devicePixelRatio, pixels.bottomRight() / devicePixelRatio);
}

QImage PageRenderer::draw(const QInkDoc::Page &page, const Settings &settings, QRectF region, const QImage &pdf, const std::atomic_bool *stop)
{
    const qreal dpr = settings.devicePixelRatio;
    const QSize pageSize(page.pixelWidth(settings.zoom, dpr), page.pixelHeight(settings.zoom, dpr));
    const bool whole = region.isEmpty();
    if (!whole) {
        region = alignedRegion(region, dpr);
    }
    const QSize size = whole ? pageSize : QRectF(region.topLeft() * dpr, region.bottomRight() * dpr).toAlignedRect().size();
    // Opaque paper, opaque picture: one that may have alpha is read pixel by pixel when it becomes
    // a QPixmap, to find whether it has (5 ms for a page at 260% on a 200% display, slow core).
    const bool opaque = page.backgroundColor().alpha() == 255;
    QImage image(size, opaque ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return image;
    }
    image.setDevicePixelRatio(dpr);
    image.fill(page.backgroundColor()); // past the page's edge too, in its last pixels

    QPainter painter(&image);
    painter.setRenderHints(RenderHints);
    QRectF pageRegion;
    if (!whole) {
        painter.translate(-region.topLeft());
        pageRegion = QRectF(region.topLeft() / settings.zoom, region.bottomRight() / settings.zoom);
    }
    page.paintBackground(painter, settings.zoom, pageRegion);
    if (!pdf.isNull()) {
        // Pixel for pixel when drawn at this size; otherwise stretched until it is.
        painter.drawImage(QRectF(QPointF(0, 0), QSizeF(pageSize) / dpr), pdf);
    }
    page.paint(painter, settings.zoom, pageRegion, stop);
    painter.end();
    return image;
}

void PageRenderer::renderRegion(size_t pageNum, QRectF region, const Settings &settings)
{
    const QInkDoc::Page &page = m_document.pages.at(pageNum);
    QPixmap &buffer = m_buffers.at(pageNum);
    if (buffer.isNull() || buffer.width() != page.pixelWidth(settings.zoom, settings.devicePixelRatio)
        || buffer.height() != page.pixelHeight(settings.zoom, settings.devicePixelRatio) || buffer.devicePixelRatio() != settings.devicePixelRatio) {
        return; // out of view, or of another zoom: drawn whole when wanted
    }
    region = alignedRegion(region, settings.devicePixelRatio);
    const QImage drawn = draw(page, settings, region, pdfPicture(page, settings));
    QPainter painter(&buffer);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(region.topLeft(), drawn);
    painter.end();
    // Every change to a page's elements marks its region dirty and is drawn so: with it drawn, a
    // picture of the page as it was is one of the page as it is.
    Picture &picture = m_pictures.at(pageNum);
    if (picture.ink && !picture.stale && picture.zoom == settings.zoom && picture.devicePixelRatio == settings.devicePixelRatio) {
        picture.revision = page.revision();
    }
}

void PageRenderer::renderDirty(const Settings &settings)
{
    for (size_t pageNum = 0; pageNum < m_document.pages.size(); ++pageNum) {
        const QRectF &dirtyRect = m_document.pages.at(pageNum).dirtyRect();
        if (!dirtyRect.isNull()) {
            renderRegion(pageNum, QRectF(dirtyRect.topLeft() * settings.zoom, dirtyRect.bottomRight() * settings.zoom), settings);
            m_document.pages[pageNum].clearDirtyRect();
        }
    }
}

void PageRenderer::paintStroke(size_t pageNum, const QInkDoc::Stroke &stroke, qreal zoom, bool last)
{
    if (m_buffers.at(pageNum).isNull()) {
        return; // out of view: rendered whole, with the stroke, when it comes into view
    }
    QPainter painter;
    painter.begin(&m_buffers[pageNum]);
    painter.setRenderHints(RenderHints);
    stroke.paint(painter, zoom, last);
}

QPixmap PageRenderer::emptyOverlay(size_t pageNum) const
{
    // Like the page's buffer, so that shapes are painted in page coordinates at any display scale.
    const QPixmap &buffer = m_buffers.at(pageNum);
    // Its pixels are memory the system gives zeroed, which is transparent: filling a pixmap of a
    // page at 400% on a 200% display takes 23 ms, a pause before the gesture shows. A large block
    // (32 MB or more with glibc) comes zeroed at once and takes memory only as it is drawn on; a
    // smaller one is cleared as it is given, up to about 2 ms. The pixmap uses the memory without
    // copying it.
    const QSize size = buffer.size();
    const qsizetype bytesPerLine = static_cast<qsizetype>(size.width()) * 4;
    void *pixels = size.isEmpty() ? nullptr : std::calloc(static_cast<size_t>(bytesPerLine * size.height()), 1);
    QPixmap overlay;
    if (pixels) {
        QImage image(
            static_cast<uchar *>(pixels),
            size.width(),
            size.height(),
            bytesPerLine,
            QImage::Format_ARGB32_Premultiplied,
            [](void *data) {
                std::free(data);
            },
            pixels);
        if (image.isNull()) {
            std::free(pixels); // an image not made does not free them
        } else {
            overlay = QPixmap::fromImage(std::move(image));
        }
    }
    if (overlay.isNull()) {
        overlay = QPixmap(size);
        overlay.fill(Qt::transparent);
    }
    overlay.setDevicePixelRatio(buffer.devicePixelRatio());
    return overlay;
}
