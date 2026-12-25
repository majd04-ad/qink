// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PAGELAYOUT_H
#define PAGELAYOUT_H

#include "core/model/document.h"

#include <QPointF>
#include <QSize>

namespace QInkDoc
{

// Where a document's pages lie on the canvas at a zoom: one below the other, a gap apart, each in
// the middle of the canvas's width. Canvas positions are in logical pixels; page positions in page
// units (points). Pages lie on whole pixels, and their sizes on the canvas are whole pixels,
// rounded up as for the page buffers.
class PageLayout
{
public:
    // The gap between two pages on the canvas, in logical pixels.
    static constexpr qreal PageGap = 10.0;

    // Keeps a reference to the document: the layout follows its pages.
    PageLayout(const Document &document, qreal zoom);

    // The top of a page on the canvas.
    qreal pageTop(size_t pageNum) const;
    // The left of a page on the canvas: half the room beside it, rounded down.
    qreal pageLeft(size_t pageNum) const;
    // The page at a height on the canvas. The gap below a page belongs to it; heights above the
    // first page give the first page, and heights below the last page the last.
    size_t pageAt(qreal canvasY) const;

    QPointF toPage(QPointF canvasPos, size_t pageNum) const;
    QPointF toCanvas(QPointF pagePos, size_t pageNum) const;

    // The canvas that holds every page: as wide as the widest, as high as all of them and the gaps
    // between them, but no higher than a canvas can be.
    QSize canvasSize() const;
    // The largest zoom at which that canvas is no higher than height.
    qreal largestZoom(int height) const;

private:
    // The width of the widest page on the canvas.
    int widestPage() const;

    const Document &m_document;
    qreal m_zoom;
};

}

#endif // PAGELAYOUT_H
