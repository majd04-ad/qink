// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SHAPETOOL_H
#define SHAPETOOL_H

#include "app/canvas/tools/canvastool.h"
#include "core/model/stroke.h"

// Draws a straight line (the ruler), a circle or a rectangle, dragged out from where the pen goes
// down. The shape shows on the canvas's overlay while it is dragged, where each move clears the
// outline it had and draws the one it has, and becomes a stroke when the pen is lifted. It stays
// whole on the page it starts on.
class ShapeTool : public CanvasTool
{
public:
    enum class Shape {
        Line,
        Circle,
        Rectangle
    };

    ShapeTool(ToolHost &host, Shape shape);

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;
    void paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const override;
    bool usesOverlay() const override;

private:
    // The stroke of the shape from where the pen went down to this pen position.
    void updateStroke(QPointF mousePos);
    // Shows the shape as it is now in place of the outline it had.
    void paintOverlay();

    QRectF pageRect() const;
    // A position off the page moves to the nearest point on it.
    QPointF limitToPage(QPointF pagePos) const;
    // Where a ruler line from start towards pagePos ends: there, or where it meets the page edge.
    QPointF rulerEnd(QPointF start, QPointF pagePos) const;
    QPointF snapped(QPointF pagePos) const;

    ToolHost &m_host;
    Shape m_shape;
    bool m_drawing = false;
    size_t m_pageNum = 0;
    QPointF m_firstMousePos;
    QInkDoc::Stroke m_stroke;
};

#endif // SHAPETOOL_H
