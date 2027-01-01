// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/geometry.h"
#include "core/formats/numbertext.h"
#include <QLineF>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>

/*
 * The coordinate system:
 *
 * ------->
 * |      x
 * |
 * V  y
 *
 */
double QInk::polygonSignedArea(const QPolygonF &polygon)
{
    if (polygon.length() < 2) {
        return 0.0;
    }

    double area = 0.0;

    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;

    for (int i = 0; i < polygon.length() - 1; i++) {
        x0 = polygon.at(i).x();
        y0 = polygon.at(i).y();
        x1 = polygon.at(i + 1).x();
        y1 = polygon.at(i + 1).y();
        area += x0 * y1 - x1 * y0;
    }

    x0 = polygon.last().x();
    y0 = polygon.last().y();
    x1 = polygon.first().x();
    y1 = polygon.first().y();

    area += x0 * y1 - x1 * y0;

    return area;
}

bool QInk::polygonIsClockwise(const QPolygonF &polygon)
{
    double area = polygonSignedArea(polygon);

    if (area > 0.0) {
        return true;
    } else {
        return false;
    }
}

bool QInk::boxesMeet(const QRectF &a, const QRectF &b)
{
    const QRectF x = a.normalized();
    const QRectF y = b.normalized();
    return x.left() <= y.right() && y.left() <= x.right() && x.top() <= y.bottom() && y.top() <= x.bottom();
}

bool QInk::polygonLinesIntersect(const QPolygonF &line, const QPolygonF &polygon)
{
    QPolygonF closedPolygon = polygon;
    if (!closedPolygon.isEmpty() && !closedPolygon.isClosed()) {
        closedPolygon.append(closedPolygon.first());
    }
    QLineF lineA;
    QLineF lineB;
    for (int i = 0; i < line.length() - 1; i++) {
        lineA.setP1(line.at(i));
        lineA.setP2(line.at(i + 1));
        for (int j = 0; j < closedPolygon.length() - 1; j++) {
            lineB.setP1(closedPolygon.at(j));
            lineB.setP2(closedPolygon.at(j + 1));
            if (lineA.intersects(lineB, nullptr) == QLineF::BoundedIntersection) {
                return true;
            }
        }
    }
    return false;
}

QInk::Lasso::Lasso(const QPolygonF &polygon)
    : m_polygon(polygon)
    , m_box(polygon.boundingRect())
    , m_clockwise(polygonIsClockwise(polygon))
{
    const qsizetype count = polygon.size();
    m_edges.reserve(static_cast<size_t>(count));
    for (qsizetype i = 0; i < count; ++i) {
        const Edge edge{polygon.at(i), polygon.at(i + 1 < count ? i + 1 : 0)};
        if (edge.from == edge.to) {
            continue; // a point again, as a closed polygon's first
        }
        const size_t last = bandAt(std::max(edge.from.y(), edge.to.y()));
        for (size_t band = bandAt(std::min(edge.from.y(), edge.to.y())); band <= last; ++band) {
            m_bands[band].push_back(m_edges.size());
        }
        m_edges.push_back(edge);
    }
}

const QPolygonF &QInk::Lasso::polygon() const
{
    return m_polygon;
}

bool QInk::Lasso::isClockwise() const
{
    return m_clockwise;
}

size_t QInk::Lasso::bandAt(qreal y) const
{
    if (m_box.height() <= 0.0) {
        return 0;
    }
    const qreal band = (y - m_box.top()) / m_box.height() * static_cast<qreal>(Bands);
    return static_cast<size_t>(std::clamp(band, 0.0, static_cast<qreal>(Bands - 1)));
}

bool QInk::Lasso::containsPoint(QPointF point) const
{
    if (point.y() < m_box.top() || point.y() > m_box.bottom()) {
        return false;
    }
    bool inside = false;
    for (const size_t i : m_bands[bandAt(point.y())]) {
        // As Qt counts: an edge has its upper end but not its lower one, and a level one counts
        // for nothing.
        QPointF upper = m_edges[i].from;
        QPointF lower = m_edges[i].to;
        if (lower.y() < upper.y()) {
            std::swap(upper, lower);
        }
        if (point.y() >= upper.y() && point.y() < lower.y()
            && upper.x() + (lower.x() - upper.x()) / (lower.y() - upper.y()) * (point.y() - upper.y()) <= point.x()) {
            inside = !inside;
        }
    }
    return inside;
}

bool QInk::Lasso::crossedBy(const QPolygonF &line) const
{
    for (qsizetype i = 0; i + 1 < line.size(); ++i) {
        const QLineF segment(line.at(i), line.at(i + 1));
        const qreal left = std::min(segment.x1(), segment.x2());
        const qreal right = std::max(segment.x1(), segment.x2());
        const qreal top = std::min(segment.y1(), segment.y2());
        const qreal bottom = std::max(segment.y1(), segment.y2());
        if (bottom < m_box.top() || top > m_box.bottom() || right < m_box.left() || left > m_box.right()) {
            continue;
        }
        const size_t last = bandAt(bottom);
        for (size_t band = bandAt(top); band <= last; ++band) {
            for (const size_t e : m_bands[band]) {
                const Edge &edge = m_edges[e];
                if (std::max(edge.from.x(), edge.to.x()) < left || std::min(edge.from.x(), edge.to.x()) > right) {
                    continue;
                }
                if (segment.intersects(QLineF(edge.from, edge.to), nullptr) == QLineF::BoundedIntersection) {
                    return true;
                }
            }
        }
    }
    return false;
}

QTransform QInk::reallyScaleTransform(QTransform transform, qreal factor)
{
    qreal m11 = transform.m11() * factor;
    qreal m12 = transform.m12() * factor;
    qreal m13 = transform.m13();

    qreal m21 = transform.m21() * factor;
    qreal m22 = transform.m22() * factor;
    qreal m23 = transform.m23();

    qreal m31 = transform.m31() * factor;
    qreal m32 = transform.m32() * factor;
    qreal m33 = transform.m33();

    QTransform scaledTransform;
    scaledTransform.setMatrix(m11, m12, m13, m21, m22, m23, m31, m32, m33);
    return scaledTransform;
}

qreal QInk::turnedAngle(qreal angle, const QTransform &transform)
{
    if (transform.type() <= QTransform::TxTranslate) {
        return angle;
    }
    const qreal radians = qDegreesToRadians(angle);
    const qreal x = std::cos(radians);
    const qreal y = std::sin(radians);
    return qRadiansToDegrees(std::atan2(transform.m12() * x + transform.m22() * y, transform.m11() * x + transform.m21() * y));
}

QString QInk::transformToString(const QTransform &transform)
{
    QString string;
    string.append(QString::number(transform.m11()))
        .append(" ")
        .append(QString::number(transform.m12()))
        .append(" ")
        .append(QString::number(transform.m13()))
        .append(" ")
        .append(QString::number(transform.m21()))
        .append(" ")
        .append(QString::number(transform.m22()))
        .append(" ")
        .append(QString::number(transform.m23()))
        .append(" ")
        .append(QString::number(transform.m31()))
        .append(" ")
        .append(QString::number(transform.m32()))
        .append(" ")
        .append(QString::number(transform.m33()));
    return string;
}

std::optional<QTransform> QInk::stringToTransform(QStringView string)
{
    std::array<qreal, 9> m{};
    size_t count = 0;
    bool usable = true;
    QInkDoc::NumberText::forEach(string, [&](std::optional<double> number) {
        if (count < m.size()) {
            usable &= number.has_value();
            m[count] = number.value_or(0.0);
        }
        ++count;
    });
    if (count < m.size() || !usable) {
        return std::nullopt;
    }
    const QTransform transform(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8]);
    return transform.isAffine() && transform.determinant() != 0.0 ? std::optional(transform) : std::nullopt;
}

bool QInk::isWithinReach(const QRectF &rect)
{
    constexpr qreal Reach = QInkDoc::NumberText::Largest;
    return rect.left() >= -Reach && rect.top() >= -Reach && rect.right() <= Reach && rect.bottom() <= Reach;
}

std::optional<std::pair<qreal, qreal>> QInk::clipLine(QPointF from, QPointF to, const QRectF &rect)
{
    const qreal dx = to.x() - from.x();
    const qreal dy = to.y() - from.y();
    const std::array<qreal, 4> p = {-dx, dx, -dy, dy};
    const std::array<qreal, 4> q = {from.x() - rect.left(), rect.right() - from.x(), from.y() - rect.top(), rect.bottom() - from.y()};
    qreal t0 = 0.0;
    qreal t1 = 1.0;
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i] == 0.0) {
            if (q[i] < 0.0) {
                return std::nullopt; // parallel to this edge and outside it
            }
        } else if (p[i] < 0.0) {
            t0 = std::max(t0, q[i] / p[i]);
        } else {
            t1 = std::min(t1, q[i] / p[i]);
        }
    }
    if (t0 > t1) {
        return std::nullopt;
    }
    return std::pair{t0, t1};
}
