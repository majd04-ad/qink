// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/pagerenderer.h"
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

void PageRenderer::copyBuffersFrom(const PageRenderer &other)
{
    m_buffers = other.m_buffers;
}

void PageRenderer::clear()
{
    m_buffers.clear();
}

void PageRenderer::insertPage(size_t pageNum)
{
    m_buffers.insert(m_buffers.begin() + static_cast<long>(pageNum), QPixmap());
}

void PageRenderer::removePage(size_t pageNum)
{
    m_buffers.erase(m_buffers.begin() + static_cast<long>(pageNum));
}

void PageRenderer::movePage(size_t from, size_t to)
{
    if (from >= m_buffers.size() || to >= m_buffers.size() || from == to) {
        return;
    }
    const auto begin = m_buffers.begin();
    if (from < to) {
        std::rotate(begin + static_cast<long>(from), begin + static_cast<long>(from) + 1, begin + static_cast<long>(to) + 1);
    } else {
        std::rotate(begin + static_cast<long>(to), begin + static_cast<long>(from), begin + static_cast<long>(from) + 1);
    }
}

void PageRenderer::renderVisible(const Settings &settings, size_t first, size_t last, bool force)
{
    if (m_buffers.empty()) {
        m_buffers.resize(m_document.pages.size(), QPixmap(0, 0));
    }
    for (size_t pageNum = 0; pageNum < m_document.pages.size(); ++pageNum) {
        if (pageNum >= first && pageNum <= last) {
            const QInkDoc::Page &page = m_document.pages.at(pageNum);
            const QPixmap &buffer = m_buffers.at(pageNum);
            if (force || buffer.width() != page.pixelWidth(settings.zoom, settings.devicePixelRatio)
                || buffer.height() != page.pixelHeight(settings.zoom, settings.devicePixelRatio)) {
                render(pageNum, settings);
            }
        } else {
            m_buffers.at(pageNum) = QPixmap(0, 0);
        }
    }
}

void PageRenderer::render(size_t pageNum, const Settings &settings)
{
    QInkDoc::Page &page = m_document.pages.at(pageNum);
    QPixmap pixmap(page.pixelWidth(settings.zoom, settings.devicePixelRatio), page.pixelHeight(settings.zoom, settings.devicePixelRatio));
    pixmap.setDevicePixelRatio(settings.devicePixelRatio);
    pixmap.fill(page.backgroundColor());

    QPainter painter;
    painter.begin(&pixmap);
    painter.setRenderHints(RenderHints);
    page.paintBackground(painter, settings.zoom);
    paintPdf(painter, page, settings);
    page.paint(painter, settings.zoom);
    painter.end();

    m_buffers.at(pageNum) = pixmap;
}

void PageRenderer::setPdfPictures(const PdfRenderQueue *pictures)
{
    m_pdfPictures = pictures;
}

void PageRenderer::paintPdf(QPainter &painter, const QInkDoc::Page &page, const Settings &settings) const
{
    if (!m_pdfPictures || !page.hasPdf()) {
        return;
    }
    const QSize size(page.pixelWidth(settings.zoom, settings.devicePixelRatio), page.pixelHeight(settings.zoom, settings.devicePixelRatio));
    const QImage picture = m_pdfPictures->picture(page.pdf(), page.pdfPage(), size);
    if (!picture.isNull()) {
        // Pixel for pixel when drawn at this size; otherwise stretched until it is.
        painter.drawImage(QRectF(QPointF(0, 0), QSizeF(size) / settings.devicePixelRatio), picture);
    }
}

void PageRenderer::renderRegion(size_t pageNum, QRectF region, const Settings &settings)
{
    if (m_buffers.at(pageNum).isNull()) {
        return; // out of view: rendered whole when it comes into view
    }
    // Whole device pixels: a region ending partway through a pixel would fill it with the paper
    // and draw only part of a line over it again, a lighter notch in the line.
    const qreal dpr = settings.devicePixelRatio;
    const QRectF pixels = QRectF(QRectF(region.topLeft() * dpr, region.bottomRight() * dpr).toAlignedRect());
    region = QRectF(pixels.topLeft() / dpr, pixels.bottomRight() / dpr);
    QPainter painter;
    painter.begin(&m_buffers[pageNum]);
    painter.setRenderHints(RenderHints);
    painter.setClipRect(region);
    painter.setClipping(true);

    QInkDoc::Page &page = m_document.pages.at(pageNum);
    painter.fillRect(region, page.backgroundColor()); // past the page's edge too, in its last pixels
    const QRectF pageRegion(region.topLeft() / settings.zoom, region.bottomRight() / settings.zoom);
    page.paintBackground(painter, settings.zoom, pageRegion);
    paintPdf(painter, page, settings);
    page.paint(painter, settings.zoom, pageRegion);
    painter.end();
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

void PageRenderer::paintStroke(size_t pageNum, QInkDoc::Stroke &stroke, qreal zoom, bool last)
{
    if (m_buffers.at(pageNum).isNull()) {
        return; // out of view: rendered whole, with the stroke, when it comes into view
    }
    QPainter painter;
    painter.begin(&m_buffers[pageNum]);
#if !(defined(_WIN32) || defined(_WIN64)) // turn off antialiasing on windows to speed up drawing
    painter.setRenderHints(RenderHints);
#endif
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
