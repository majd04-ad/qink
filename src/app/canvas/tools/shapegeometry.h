// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SHAPEGEOMETRY_H
#define SHAPEGEOMETRY_H

#include <QPointF>
#include <QPolygonF>

// The shapes of the Shapes menu, in its order.
enum class Shape {
    Line,
    Arrow,
    DoubleArrow,
    Rectangle,
    Square,
    Ellipse,
    Circle,
    Triangle,
    RightTriangle,
    Polygon,
    Axes
};

// The points of a shape dragged from start to end, in page units. keepProportions is Shift.
// Polygon is not dragged: it has no points here (an empty polygon).
QPolygonF shapePoints(Shape shape, QPointF start, QPointF end, qreal penWidth, bool keepProportions);
// How long an arrowhead is: 4 pen widths and 6 points, at most half the shaft.
qreal arrowHeadLength(qreal penWidth, qreal shaftLength);
// Whether the shape has an inside to fill. A polygon has one only once it is closed: the shape
// tool fills it then.
bool hasInside(Shape shape);

#endif // SHAPEGEOMETRY_H
