// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/geometry.h"
#include "core/formats/numbertext.h"
#include <QLineF>

#include <algorithm>
#include <array>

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
