// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GEOMETRY_H
#define GEOMETRY_H

#include <QPolygonF>
#include <QRectF>
#include <QTransform>

#include <optional>
#include <utility>

namespace QInk
{

double polygonSignedArea(const QPolygonF &polygon);
bool polygonIsClockwise(const QPolygonF &polygon);

// True if a segment of the open line crosses an edge of the closed polygon, including
// the edge from the polygon's last point back to its first.
bool polygonLinesIntersect(const QPolygonF &line, const QPolygonF &polygon);

// The part of the line from `from` to `to` that lies in `rect`, given as the fractions t0 <= t1 of
// the way from `from` to `to` where it enters and leaves the rectangle (Liang-Barsky clipping),
// or nothing if the line misses the rectangle.
std::optional<std::pair<qreal, qreal>> clipLine(QPointF from, QPointF to, const QRectF &rect);

// True if the boxes share a point, edges included: unlike QRectF::intersects, a box with no width
// or no height (a straight stroke without width) still meets what it touches.
bool boxesMeet(const QRectF &a, const QRectF &b);

QTransform reallyScaleTransform(QTransform transform, qreal factor);

QString transformToString(const QTransform &transform);
// The matrix of a file: nine numbers by rows. Nothing if they are fewer, one cannot be used, the
// matrix is not of a plane (its third column not 0 0 1), or it leaves nothing to see.
std::optional<QTransform> stringToTransform(QStringView string);
// Whether a rectangle on a page is no farther out than a number of a file may be.
bool isWithinReach(const QRectF &rect);

}

#endif // GEOMETRY_H
