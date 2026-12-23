// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SELECTTOOL_H
#define SELECTTOOL_H

#include "app/canvas/tools/canvastool.h"
#include "core/model/selection.h"

// Selects the elements of a page inside a lasso or a rectangle. Drawn clockwise, the selection
// takes every element it touches; counterclockwise, only those wholly inside.
class SelectTool : public CanvasTool
{
public:
    enum class Shape {
        Lasso,
        Rectangle
    };

    SelectTool(ToolHost &host, Shape shape);

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;
    void cancel(const ToolEvent &event) override;

private:
    ToolHost &m_host;
    Shape m_shape;
    bool m_selecting = false;
    size_t m_pageNum = 0;
    QPointF m_start; // on its page: a zoom meanwhile leaves it there
};

// Moves, rotates or resizes the selection shown, by the part of it the pen goes down on: its
// middle, its rotate handle, or an edge or corner.
class SelectionTransformTool : public CanvasTool
{
public:
    explicit SelectionTransformTool(ToolHost &host);

    // The part of the selection at a canvas position.
    QInkDoc::Selection::GrabZone grabZoneAt(QPointF mousePos) const;

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;
    void cancel(const ToolEvent &event) override;

private:
    enum class Transform {
        None,
        Move,
        Rotate,
        Resize
    };

    void moveTo(QPointF mousePos);
    // Puts the selection back where the move started, as if it had not moved.
    void putBack();
    // What the gesture showed becomes a transform of the elements; whether it is any.
    bool commitShown();
    void drawSelection(); // its picture, at the canvas's zoom
    void rotateTo(QPointF mousePos);
    void resizeTo(QPointF mousePos);
    // Where the selection is seen with the pen at mousePos, on the canvas.
    QRectF seenAt(QPointF mousePos) const;
    QPointF snapped(QPointF pagePos) const;

    ToolHost &m_host;
    Transform m_transform = Transform::None;
    QInkDoc::Selection::GrabZone m_grabZone = QInkDoc::Selection::GrabZone::None;
    QPointF m_previousPagePos;
    qreal m_angle = 0.0;
    // The selection as it was when the pen went down: what is done to it until the pen is lifted
    // is only shown, and becomes one undo step then.
    QInkDoc::Selection m_before;
    // A move: where it started, and whether the pen is out of the view, dragging the selection over the window (the selection is back where it started).
    QPointF m_pressPagePos;
    QRectF m_startBox; // the selection's on its page when the move started
    bool m_startedAtDropArea = false; // it reached the drop area already: only the pen counts
    size_t m_startPageNum = 0;
    bool m_out = false;
};

#endif // SELECTTOOL_H
