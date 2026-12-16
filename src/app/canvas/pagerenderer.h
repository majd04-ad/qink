// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGERENDERER_H
#define PAGERENDERER_H

#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QRectF>

#include <atomic>
#include <vector>

class PdfRenderQueue;

// The canvas's page buffers: each page of the document rendered into a pixmap, on its paper, at the canvas's zoom and display scale. The canvas copies them to
// the screen and draws strokes being made straight onto them. Pages out of view keep an empty buffer.
class PageRenderer
{
public:
    // How the buffers are rendered; the canvas owns these settings.
    struct Settings {
        qreal zoom = 1.0;
        qreal devicePixelRatio = 1.0;
        friend bool operator==(const Settings &, const Settings &) = default;
    };

    static constexpr QPainter::RenderHints RenderHints = QPainter::Antialiasing | QPainter::SmoothPixmapTransform;

    // Renders the pages of this document, which marks the regions to render again in each page's
    // dirty rect.
    explicit PageRenderer(QInkDoc::Document &document);

    // Where the pictures of PDF pages come from, drawn between the page's colour and its elements;
    // a PDF page shows its colour alone until its picture is drawn.
    void setPdfPictures(const PdfRenderQueue *pictures);

    const std::vector<QPixmap> &buffers() const;
    // Takes the buffers of another renderer, for a canvas that shows the same document.
    void copyBuffersFrom(const PageRenderer &other);

    // Forgets every buffer, as for another document.
    void clear();
    // A page was inserted or removed: its buffer too, without rendering.
    void insertPage(size_t pageNum);
    void removePage(size_t pageNum);
    // The page at from is now at to: its buffer moves with it.
    void movePage(size_t from, size_t to);

    // Renders the pages from first to last that have no buffer of the right size (or all of them,
    // forced), and empties the buffers of the other pages.
    void renderVisible(const Settings &settings, size_t first, size_t last, bool force = false);
    // Renders a page again.
    void render(size_t pageNum, const Settings &settings);
    // Renders a region of a page's buffer (in logical pixels) again, if the page has a buffer.
    void renderRegion(size_t pageNum, QRectF region, const Settings &settings);
    // Renders the dirty rect of every page again and clears it.
    void renderDirty(const Settings &settings);

    // A page drawn as its buffer is: its paper, its lines, the picture of its PDF page (pdf, if not
    // null, stretched to the page) and its elements. region (in logical pixels of the buffer) is
    // drawn alone, on whole device pixels: the image is of the region's device pixels, its top
    // left there; an empty region is the whole page. Any thread may draw; once *stop is true
    // (stop may be null), the elements left are not drawn.
    static QImage draw(const QInkDoc::Page &page, const Settings &settings, QRectF region, const QImage &pdf, const std::atomic_bool *stop = nullptr);
    // The region, out to whole device pixels: what draw() draws of it.
    static QRectF alignedRegion(QRectF region, qreal devicePixelRatio);

    // Paints a stroke being drawn straight onto a page's buffer.
    void paintStroke(size_t pageNum, const QInkDoc::Stroke &stroke, qreal zoom, bool last);
    // A transparent overlay the size of a page's buffer, at its display scale, for gestures being
    // shown on it. Quicker to make than a pixmap filled transparent, by far when the page is large.
    QPixmap emptyOverlay(size_t pageNum) const;

private:
    // The picture of the page's PDF page, if it has one and it is drawn (at another size if not at
    // this one), else a null image.
    QImage pdfPicture(const QInkDoc::Page &page, const Settings &settings) const;

    QInkDoc::Document &m_document;
    const PdfRenderQueue *m_pdfPictures = nullptr;
    std::vector<QPixmap> m_buffers;
};

#endif // PAGERENDERER_H
