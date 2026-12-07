// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/shapegeometry.h"

#include <QLineF>
#include <qmath.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{

// How many steps a curve is drawn in; it has one point more, the last on the first.
constexpr int CurveSteps = 100;

// The end of a drag turned to the nearest 15° about its start, as long as it was.
QPointF turnedTo15Degrees(QPointF start, QPointF end)
{
    QLineF line(start, end);
    line.setAngle(std::round(line.angle() / 15.0) * 15.0);
    return line.p2();
}

// The end of a drag moved so that the box of the two is a square as large as its longer side, in
// the drag's direction.
QPointF squareEnd(QPointF start, QPointF end)
{
    const QPointF d = end - start;
    const qreal side = std::max(std::abs(d.x()), std::abs(d.y()));
    return start + QPointF(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
}

// The two sides of the arrowhead at tip, on a shaft from tail: each from the tip, at 150° to
// either side of the shaft's direction.
std::pair<QPointF, QPointF> arrowHead(QPointF tail, QPointF tip, qreal penWidth)
{
    const QLineF shaft(tail, tip);
    const qreal length = arrowHeadLength(penWidth, shaft.length());
    const QPointF one = QLineF::fromPolar(length, shaft.angle() + 150.0).p2();
    const QPointF other = QLineF::fromPolar(length, shaft.angle() - 150.0).p2();
    return {tip + one, tip + other};
}

QPolygonF rectangle(QPointF start, QPointF end)
{
    return {start, QPointF(start.x(), end.y()), end, QPointF(end.x(), start.y()), start};
}

QPolygonF ellipse(QPointF start, QPointF end)
{
    const QPointF centre = (start + end) / 2.0;
    const qreal rx = std::abs(end.x() - start.x()) / 2.0;
    const qreal ry = std::abs(end.y() - start.y()) / 2.0;
    QPolygonF points;
    for (int i = 0; i < CurveSteps; ++i) {
        const qreal t = i * (2.0 * M_PI / CurveSteps);
        points.append(centre + QPointF(rx * std::cos(t), ry * std::sin(t)));
    }
    points.append(points.first());
    return points;
}

}

bool hasInside(Shape shape)
{
    switch (shape) {
    case Shape::Rectangle:
    case Shape::Square:
    case Shape::Ellipse:
    case Shape::Circle:
    case Shape::Triangle:
    case Shape::RightTriangle:
    case Shape::Polygon:
        return true;
    case Shape::Line:
    case Shape::Arrow:
    case Shape::DoubleArrow:
    case Shape::Axes:
        return false;
    }
    return false;
}

qreal arrowHeadLength(qreal penWidth, qreal shaftLength)
{
    return std::min(4.0 * penWidth + 6.0, shaftLength / 2.0);
}

QPolygonF shapePoints(Shape shape, QPointF start, QPointF end, qreal penWidth, bool keepProportions)
{
    switch (shape) {
    case Shape::Line:
    case Shape::Arrow:
    case Shape::DoubleArrow: {
        if (keepProportions) {
            end = turnedTo15Degrees(start, end);
        }
        if (shape == Shape::Line) {
            return {start, end};
        }
        const auto [endOne, endOther] = arrowHead(start, end, penWidth);
        if (shape == Shape::Arrow) {
            return {start, end, endOne, end, endOther};
        }
        const auto [startOne, startOther] = arrowHead(end, start, penWidth);
        return {startOne, start, startOther, start, end, endOne, end, endOther};
    }
    case Shape::Rectangle:
        return rectangle(start, keepProportions ? squareEnd(start, end) : end);
    case Shape::Square:
        return rectangle(start, squareEnd(start, end));
    case Shape::Ellipse:
        return ellipse(start, keepProportions ? squareEnd(start, end) : end);
    case Shape::Circle: {
        // Around the start, through the end.
        const QLineF radius(start, end);
        const qreal phi0 = qDegreesToRadians(radius.angle());
        QPolygonF points;
        for (int i = 0; i <= CurveSteps; ++i) {
            const qreal phi = phi0 + i * (2.0 * M_PI / CurveSteps);
            points.append(QPointF(start.x() + radius.length() * std::cos(phi), start.y() - radius.length() * std::sin(phi)));
        }
        return points;
    }
    case Shape::Triangle:
        // The apex on the start's side, in the middle.
        return {QPointF(start.x(), end.y()), QPointF((start.x() + end.x()) / 2.0, start.y()), end, QPointF(start.x(), end.y())};
    case Shape::RightTriangle:
        // The right angle under the start.
        return {start, QPointF(start.x(), end.y()), end, start};
    case Shape::Polygon:
        return {};
    case Shape::Axes: {
        const QPointF xTip(end.x(), start.y());
        const QPointF yTip(start.x(), end.y());
        const auto [xOne, xOther] = arrowHead(start, xTip, penWidth);
        const auto [yOne, yOther] = arrowHead(start, yTip, penWidth);
        return {yOne, yTip, yOther, yTip, start, xTip, xOne, xTip, xOther};
    }
    }
    return {};
}
