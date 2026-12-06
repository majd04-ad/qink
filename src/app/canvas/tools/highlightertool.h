// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HIGHLIGHTERTOOL_H
#define HIGHLIGHTERTOOL_H

#include "app/canvas/tools/canvastool.h"
#include "core/model/stroke.h"

#include <QPixmap>

#include <optional>

// How much wider than the pen a highlighter stroke is: Medium (1.41) gives 8.46, about Xournal++'s
// default highlighter width.
constexpr qreal HighlighterWidthFactor = 6.0;
// How opaque a highlighter stroke is: Xournal++'s highlighter alpha.
constexpr int HighlighterAlpha = 0x7f;

// Draws wide, see-through strokes in the pen's colour, of one width, without pressure. A stroke
// stays on the page it starts on: positions off it move to its nearest edge. Put down off the pages,
// as between two, it draws nothing until it moves onto one, as the pen does. While it is drawn the
// stroke shows on an overlay, drawn whole as one line so that it is not darker where it crosses
// itself; each move redraws and shows only the part around the newest segment. The overlay is kept
// for the next stroke, cleared where this one drew: making a page-sized one at every press took up
// to 23 ms at 400% on a 200% display, a pause before the stroke shows.
class HighlighterTool : public CanvasTool
{
public:
    explicit HighlighterTool(ToolHost &host);

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;
    void paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const override;
    // Keeps the stroke drawn so far, and goes on with a new stroke from the pen's next position.
    void aboutToZoom() override;

private:
    void startAt(const ToolEvent &event);
    // The page a canvas position lies on, if it lies on one.
    std::optional<size_t> pageUnder(QPointF canvasPos) const;
    // Makes pageNum the stroke's page, with an empty overlay: the last one when it is of the page's
    // size and display scale, otherwise a new one.
    void choosePage(size_t pageNum);
    // Clears the part of the overlay the stroke drew on.
    void clearDrawn();
    // The page position of a canvas position, moved onto the stroke's page.
    QPointF onPage(QPointF canvasPos) const;
    // Adds a point and shows the part of the stroke around the segment that ends there.
    void addPoint(QPointF pagePos);
    // Paints the segments of the stroke that reach into region (in the overlay's coordinates), as
    // one path: stroking the whole stroke at every move would take longer the longer it gets.
    void paintNear(QPainter &painter, const QRectF &region) const;
    // Adds the stroke to the document as one undo step.
    void commitStroke();
    // The canvas region around the segment between two page positions, wide enough for the stroke.
    QRect canvasRect(QPointF from, QPointF to) const;

    ToolHost &m_host;
    bool m_drawing = false;
    // After a zoom, the pen's next position starts a new stroke.
    bool m_startAtNextMove = false;
    size_t m_pageNum = 0;
    // Whether the stroke has a page: not while the pen, put down off the pages, has not reached one.
    bool m_pageChosen = false;
    QPointF m_previousPos;
    QInkDoc::Stroke m_stroke;
    QPixmap m_overlay;
    // The part of the overlay the stroke drew on, in its coordinates and whole pixels of it.
    QRectF m_drawn;
};

#endif // HIGHLIGHTERTOOL_H
