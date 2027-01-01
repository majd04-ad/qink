// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STROKE_H
#define STROKE_H

#include <QPainter>
#include <QVector2D>
#include <QVector>
#include <memory>

#include "core/model/element.h"

#include "core/formats/qinkdoc.h"

namespace QInkDoc
{

/**
 * @brief The Stroke struct
 * @todo turn this into a class. make sure, points and pressures are of the same length using a setter
 */
struct Stroke : public Element {
public:
    Stroke();
    void paint(QPainter &painter, qreal zoom) const override;
    // The newest segment alone, for a stroke being drawn: at the same cost however long the stroke
    // is. dashOffset: where the line pattern is at the segment's start, the sum of newestDashes()
    // over the segments before it.
    void paintNewestSegment(QPainter &painter, qreal zoom, qreal dashOffset) const;
    // How far the newest segment takes the line pattern: its length in widths of itself.
    qreal newestDashes() const;
    void toXml(QXmlStreamWriter &writer) const override;
    bool fromXml(QXmlStreamReader &reader) override;
    std::unique_ptr<Element> clone() const override;
    bool containedInPolygon(const QInk::Lasso &lasso) const override;
    void transform(QTransform _transform) override;
    qreal angle() const override;
    // A stroke that reaches less far than this, in points, becomes a dot: its first point.
    void finalize(qreal dotSize = 1.0);

    QRectF boundingRect() const override;
    QRectF boundingRectSansPenWidth() const;

    QPolygonF points;
    QVector<qreal> pressures;
    QVector<qreal> pattern;
    qreal penWidth = 0.0;
    QColor color;
    // How the stroke's two ends look: round for every stroke drawn in QInk, flat or square for some
    // from Xournal++.
    Qt::PenCapStyle capStyle = Qt::RoundCap;
    // How opaque the inside of the stroke is, from 0 to 255, filled in its color; -1 for no fill.
    // A see-through stroke and its fill are one shape: the fill does not darken the line.
    int fill = -1;

private:
    // How the stroke was turned since it was drawn: its points are where the turns left them, so that
    // nothing else tells.
    qreal m_angle = 0.0;

    void paintFill(QPainter &painter, const QPolygonF &zoomed) const;
    void paintSegmentsWithEnds(QPainter &painter, QPen pen, qreal zoom) const;
    void paintSeeThroughFilled(QPainter &painter, qreal zoom) const;
};
}

#endif // STROKE_H
