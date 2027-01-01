// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GEOMETRY_H
#define GEOMETRY_H

#include <QPolygonF>
#include <QRectF>
#include <QTransform>

#include <array>
#include <optional>
#include <utility>
#include <vector>

namespace QInk
{

double polygonSignedArea(const QPolygonF &polygon);
bool polygonIsClockwise(const QPolygonF &polygon);

// True if a segment of the open line crosses an edge of the closed polygon, including
// the edge from the polygon's last point back to its first.
bool polygonLinesIntersect(const QPolygonF &line, const QPolygonF &polygon);

// A lasso (closed, from its last point back to its first), ready to be asked about many points: a
// lasso drawn by hand has hundreds of edges and a page hundreds of thousands of points, and only
// the edges at a point's height matter to it. Its answers are those of QPolygonF::containsPoint()
// with Qt::OddEvenFill, polygonIsClockwise() and polygonLinesIntersect().
class Lasso
{
public:
    Lasso(const QPolygonF &polygon); // implicit: any polygon will do as one

    const QPolygonF &polygon() const;
    bool isClockwise() const;
    bool containsPoint(QPointF point) const;
    // Whether a segment of the open line crosses or touches an edge.
    bool crossedBy(const QPolygonF &line) const;

private:
    struct Edge {
        QPointF from;
        QPointF to;
    };
    static constexpr size_t Bands = 256;
    // The band of a height within the lasso's.
    size_t bandAt(qreal y) const;

    QPolygonF m_polygon;
    QRectF m_box;
    bool m_clockwise = false;
    std::vector<Edge> m_edges;
    std::array<std::vector<size_t>, Bands> m_bands; // the edges in each band of its height
};

// The part of the line from `from` to `to` that lies in `rect`, given as the fractions t0 <= t1 of
// the way from `from` to `to` where it enters and leaves the rectangle (Liang-Barsky clipping),
// or nothing if the line misses the rectangle.
std::optional<std::pair<qreal, qreal>> clipLine(QPointF from, QPointF to, const QRectF &rect);

// True if the boxes share a point, edges included: unlike QRectF::intersects, a box with no width
// or no height (a straight stroke without width) still meets what it touches.
bool boxesMeet(const QRectF &a, const QRectF &b);

QTransform reallyScaleTransform(QTransform transform, qreal factor);

// How far apart, in degrees, two angles may be and count as the same: less than what shows, and more
// than what turns, and the digits of a file, leave behind.
inline constexpr qreal SameAngle = 0.01;

// The angle, in degrees as QTransform::rotate() takes them, that a direction at the given angle has
// after the transform: from -180 to 180, or as it is where the transform only moves.
qreal turnedAngle(qreal angle, const QTransform &transform);

QString transformToString(const QTransform &transform);
// The matrix of a file: nine numbers by rows. Nothing if they are fewer, one cannot be used, the
// matrix is not of a plane (its third column not 0 0 1), or it leaves nothing to see.
std::optional<QTransform> stringToTransform(QStringView string);
// Whether a rectangle on a page is no farther out than a number of a file may be.
bool isWithinReach(const QRectF &rect);

}

#endif // GEOMETRY_H
