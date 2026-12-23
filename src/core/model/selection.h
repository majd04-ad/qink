// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SELECTION_H
#define SELECTION_H

#include "core/model/page.h"

namespace QInkDoc
{

class Selection : public Page
{
public:
    enum class GrabZone {
        None,
        Move,
        Top,
        Bottom,
        Left,
        Right,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight,
        Rotate
    };

    Selection();

    void setPageNum(size_t pageNum);
    size_t pageNum() const;

    void setSelectionPolygon(QPolygonF selectionPolygon);
    QPolygonF selectionPolygon() const;

    GrabZone grabZone(QPointF pagePos, qreal zoom);

    // The turn shown while the rotate handle is dragged, before it is applied to the elements.
    void setAngle(qreal angle);

    // The angle the selection's box is turned by, in degrees as QTransform::rotate() takes them:
    // 0 for a new selection, and each turn of the selection turns its box with it.
    qreal boxAngle() const;
    // The box in its own frame: the page turned back by boxAngle() about the page's origin. Its
    // sides are where the selection is stretched from, and its top has the rotate handle.
    QRectF boxRect() const;
    // Turns the box to the angle all the elements share, or upright when they share none, as with
    // strokes, which have no angle of their own. Done once, for a new selection.
    void turnBoxToElements();

    void appendToSelectionPolygon(QPointF pagePos);

    // The upright rectangle around the box.
    QRectF boundingRect() const;

    virtual void paint(QPainter &painter, qreal zoom, QRectF region = QRect(0, 0, 0, 0)) const override;

    void transform(QTransform transform, size_t pageNum);

    void finalize();

    // How far to move the elements so that each of them meets a page of this size, and a part of it
    // can be seen there; none if they all do. Where the page is too small for all of them at once,
    // so far that the selection as a whole does.
    QPointF offsetOntoPage(QSizeF pageSize) const;

    void updateBuffer(qreal zoom);

    const QImage &buffer() const;

    bool empty() const;

private:
    QImage m_buffer;

    qreal m_ad = 10;

    qreal static constexpr m_padding = 10.0;
    qreal m_y_padding = m_padding;
    qreal m_x_padding = m_padding;

    qreal m_angle = 0.0;
    qreal m_boxAngle = 0.0;

    QPolygonF m_selectionPolygon;

    bool m_finalized = false;

    size_t m_pageNum;

    // From the page to the box's frame, and back.
    QTransform toBox() const;
    QTransform fromBox() const;

    qreal constexpr static m_rotateRectRadius = 8.0;
    qreal constexpr static m_rotateRectCenter = 20;
};
}
#endif // SELECTION_H
