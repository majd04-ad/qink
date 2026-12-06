// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGERENDERER_H
#define PAGERENDERER_H

#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QPainter>
#include <QPixmap>
#include <QRectF>

#include <vector>

// The canvas's page buffers: each page of the document rendered into a pixmap, with its background
// and grid, at the canvas's zoom and display scale. The canvas copies them to the screen and draws
// strokes being made straight onto them. Pages out of view keep an empty buffer.
class PageRenderer
{
public:
    // How the buffers are rendered; the canvas owns these settings.
    struct Settings {
        qreal zoom = 1.0;
        qreal devicePixelRatio = 1.0;
        bool showGrid = false;
        qreal gridWidth = 0.0; // in page units
    };

    static constexpr QPainter::RenderHints RenderHints = QPainter::Antialiasing | QPainter::SmoothPixmapTransform;

    // Renders the pages of this document, which marks the regions to render again in each page's
    // dirty rect.
    explicit PageRenderer(QInkDoc::Document &document);

    const std::vector<QPixmap> &buffers() const;
    // Takes the buffers of another renderer, for a canvas that shows the same document.
    void copyBuffersFrom(const PageRenderer &other);

    // Forgets every buffer, as for another document.
    void clear();
    // A page was inserted or removed: its buffer too, without rendering.
    void insertPage(size_t pageNum);
    void removePage(size_t pageNum);

    // Renders the pages from first to last that have no buffer of the right size (or all of them,
    // forced), and empties the buffers of the other pages.
    void renderVisible(const Settings &settings, size_t first, size_t last, bool force = false);
    // Renders a page again.
    void render(size_t pageNum, const Settings &settings);
    // Renders a region of a page's buffer (in logical pixels) again, if the page has a buffer.
    void renderRegion(size_t pageNum, QRectF region, const Settings &settings);
    // Renders the dirty rect of every page again and clears it.
    void renderDirty(const Settings &settings);

    // Paints a stroke being drawn straight onto a page's buffer.
    void paintStroke(size_t pageNum, QInkDoc::Stroke &stroke, qreal zoom, bool last);
    // A transparent overlay the size of a page's buffer, at its display scale, for gestures being
    // shown on it. Quick to make even when the page is large, and it takes memory only where it is
    // drawn on.
    QPixmap emptyOverlay(size_t pageNum) const;

private:
    void paintGrid(QPainter &painter, size_t pageNum, const Settings &settings) const;

    QInkDoc::Document &m_document;
    std::vector<QPixmap> m_buffers;
};

#endif // PAGERENDERER_H
