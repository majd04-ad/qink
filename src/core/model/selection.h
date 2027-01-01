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
    // for a new selection the one its elements share (turnBoxToElements()), and each turn of the
    // selection turns its box with it.
    qreal boxAngle() const;
    // The box in its own frame: the page turned back by boxAngle() about the page's origin. Its
    // sides are where the selection is stretched from, and its top has the rotate handle.
    QRectF boxRect() const;
    // Turns the box to the angle all the elements share, or upright when they share none. Done
    // once, for a new selection.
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

    // Moves, turns or stretches the selection as transform() does, but leaves its elements where
    // they are: a gesture under way costs the same whatever is selected. elements() are behind by
    // pendingTransform() until the gesture's end, when all of it is one transform().
    void transformShown(const QTransform &transform, size_t pageNum);
    const QTransform &pendingTransform() const;

    // The most pixels the selection's picture has: 96 MB. A page at the width of a 4K screen has
    // fewer; one of more is drawn coarser and shown stretched.
    static constexpr qint64 MaxBufferPixels = 24LL * 1024 * 1024;
    // Draws the elements into the picture paint() shows, pixel for pixel at this zoom and display
    // scale.
    void updateBuffer(qreal zoom, qreal devicePixelRatio);
    // The picture, null if there is none: paint() then draws the elements themselves.
    const QImage &buffer() const;
    void dropBuffer();
    // The elements on their own, as large as the selection's box, at this many pixels a point (or
    // fewer, for MaxBufferPixels).
    QImage picture(qreal pixelsPerPoint, const QColor &background) const;

    bool empty() const;

private:
    // Draws the elements in an area of the page, given in pixels at this scale.
    QImage drawn(const QRect &pixels, qreal scale, const QColor &background) const;
    // The scale at which an area of the page has MaxBufferPixels at most.
    static qreal boundedScale(QSizeF area, qreal scale);
    // The part of transform() that is the box's, not the elements'.
    void transformBox(const QTransform &transform);
    // The elements as shown, from the picture if there is one.
    void paintElements(QPainter &painter, qreal zoom) const;

    QImage m_buffer;
    qreal m_bufferScale = 0.0; // its pixels a point
    QPoint m_bufferTopLeft; // on the page, in its pixels
    QTransform m_sinceBuffer; // what happened to the selection since it was drawn
    QTransform m_pending; // what is shown and not yet done to the elements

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
