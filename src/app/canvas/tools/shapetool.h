// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SHAPETOOL_H
#define SHAPETOOL_H

#include "app/canvas/tools/canvastool.h"
#include "app/canvas/tools/shapegeometry.h"
#include "core/model/stroke.h"

#include <optional>

// The shape a tool of the Shapes menu draws; none for the other tools.
std::optional<Shape> shapeOf(Tool tool);

// Draws one of the Shapes menu's shapes, dragged out from where the pen goes down; or a polygon,
// whose corners are tapped one by one and which closes on a tap at its first corner. A dragged
// shape shows on the canvas's overlay while it is dragged, where each move clears the outline it
// had and draws the one it has, and repaints only along the two, and it becomes a stroke when the
// pen is lifted. A shape stays whole on the page it starts on.
class ShapeTool : public CanvasTool
{
public:
    ShapeTool(ToolHost &host, Shape shape);

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;
    void cancel(const ToolEvent &event) override;
    bool hasActed() const override;
    void paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const override;
    bool usesOverlay() const override;
    void leave() override;

private:
    // The stroke of the shape from where the pen went down to this pen position; keepProportions is
    // Shift.
    void updateStroke(QPointF mousePos, bool keepProportions);
    // Whether the pen was only tapped, or the shape has no size: it would be a speck.
    bool isTap(QPointF mousePos) const;
    // Shows the shape as it is now in place of the outline it had.
    void paintOverlay();
    // Rectangles that cover the shape's outline, in the overlay's coordinates: thin ones, around
    // segments in a row or pieces of a long slanted one, so that the inside of a shape and the box
    // around a slanted line are left out, and few, so that repainting them stays quick.
    QList<QRectF> outlineCover(qreal zoom) const;

    // A polygon's corner where the pen goes down, or its end at the first corner.
    void pressCorner(const ToolEvent &event);
    // The polygon tapped so far becomes a stroke, closed or open, if it has two corners or more.
    void endPolygon(bool closed);
    // Repaints where the polygon was and where it is.
    void showPolygon();

    QRectF pageRect() const;
    // A position off the page moves to the nearest point on it.
    QPointF limitToPage(QPointF pagePos) const;
    // Where a line from start towards pagePos ends: there, or where it meets the page edge.
    QPointF rulerEnd(QPointF start, QPointF pagePos) const;
    QPointF snapped(QPointF pagePos) const;

    ToolHost &m_host;
    Shape m_shape;
    bool m_drawing = false;
    size_t m_pageNum = 0;
    QPointF m_start; // where the shape starts, on its page: a zoom meanwhile leaves it there
    QPointF m_end; // and where it ends, as far as the page lets it
    QPointF m_pressed; // where the pen went down on the page, not snapped
    QInkDoc::Stroke m_stroke;
    // Where on the canvas the outline shown lies: repainted when it changes.
    QList<QRect> m_shown;
    // A polygon's corners on its page, kept between gestures, and where on the canvas it shows.
    QPolygonF m_corners;
    QRect m_polygonShown;
    bool m_cornerAdded = false; // by the gesture going on
    bool m_polygonClosed = false; // likewise
};

#endif // SHAPETOOL_H
