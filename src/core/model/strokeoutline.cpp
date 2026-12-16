// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/strokeoutline.h"

#include <QLineF>

#include <algorithm>
#include <cmath>
#include <vector>

namespace QInkDoc
{

namespace
{

// A turn of more than 30 degrees.
constexpr qreal SharpTurnCosine = 0.8660254;

struct Segment {
    QPointF from;
    QPointF to;
    QPointF direction; // of unit length
    QPointF normal; // the direction turned a quarter, of unit length
    qreal fromRadius;
    qreal toRadius;
};

qreal cross(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}

qreal dot(QPointF a, QPointF b)
{
    return a.x() * b.x() + a.y() * b.y();
}

// Points of an arc around centre, from the angle start through sweep (radians, signed), its radius
// going from r0 to r1, no farther than tolerance from the true arc. The first point is left out
// (the outline is there already), the last one is in.
void addArc(QPolygonF &outline, QPointF centre, qreal start, qreal sweep, qreal r0, qreal r1, qreal tolerance)
{
    const qreal radius = std::max(r0, r1);
    // The angle a chord may span to stay within tolerance of the circle.
    const qreal step = radius > tolerance ? 2 * std::acos(1 - tolerance / radius) : M_PI / 2;
    const int count = std::clamp(static_cast<int>(std::ceil(std::abs(sweep) / step)), 1, 256);
    for (int i = 1; i <= count; ++i) {
        const qreal t = static_cast<qreal>(i) / count;
        const qreal angle = start + sweep * t;
        const qreal r = r0 + (r1 - r0) * t;
        outline.append(centre + QPointF(std::cos(angle), std::sin(angle)) * r);
    }
}

qreal angleOf(QPointF v)
{
    return std::atan2(v.y(), v.x());
}

// One stretch of segments, each of some length and width: its outline as one polygon. Along the
// side a stroke turns away from, the joint is round; along the side it turns towards, the outline
// goes in through the point itself and out again, so that where the two sides cross near the
// point the winding rule fills it, never leaves it out.
QPolygonF outlineOf(const std::vector<Segment> &run, qreal tolerance)
{
    QPolygonF outline;
    const auto join = [&](QPointF at, QPointF inNormal, qreal inRadius, QPointF outNormal, qreal outRadius, QPointF outDirection) {
        // The side of inNormal is the outer one when the stroke turns away from it.
        if (dot(outDirection, inNormal) < 0) {
            const qreal turn = std::atan2(cross(inNormal, outNormal), dot(inNormal, outNormal));
            addArc(outline, at, angleOf(inNormal), turn, inRadius, outRadius, tolerance);
        } else {
            outline.append(at);
            outline.append(at + outNormal * outRadius);
        }
    };
    const auto cap = [&](QPointF at, QPointF fromNormal, QPointF through, qreal radius) {
        // Half a turn from fromNormal to its opposite, through the direction given.
        const qreal sweep = cross(fromNormal, through) >= 0 ? M_PI : -M_PI;
        addArc(outline, at, angleOf(fromNormal), sweep, radius, radius, tolerance);
    };

    // A turn so gentle that the two sides' lines meet within tolerance of where a round joint
    // would be: one corner there, where they meet. Most of handwriting turns so.
    const auto gentle = [&](QPointF inNormal, QPointF outNormal, qreal radius, QPointF &corner) {
        const qreal c = dot(inNormal, outNormal);
        if (c <= 0) {
            return false;
        }
        const qreal halfCos = std::sqrt((1 + c) / 2); // cosine of half the turn
        if (radius / halfCos - radius > tolerance) {
            return false;
        }
        const QPointF middle = inNormal + outNormal;
        corner = middle / std::hypot(middle.x(), middle.y()) * (radius / halfCos);
        return true;
    };

    const Segment &first = run.front();
    outline.append(first.from + first.normal * first.fromRadius);
    // Along one side, forward.
    for (size_t k = 0; k < run.size(); ++k) {
        const Segment &s = run[k];
        if (k + 1 < run.size()) {
            const Segment &next = run[k + 1];
            QPointF corner;
            if (s.toRadius == next.fromRadius && gentle(s.normal, next.normal, s.toRadius, corner)) {
                outline.append(s.to + corner);
                continue;
            }
            outline.append(s.to + s.normal * s.toRadius);
            join(s.to, s.normal, s.toRadius, next.normal, next.fromRadius, next.direction);
        } else {
            outline.append(s.to + s.normal * s.toRadius);
        }
    }
    const Segment &last = run.back();
    cap(last.to, last.normal, last.direction, last.toRadius);
    // Along the other side, back.
    for (size_t k = run.size(); k-- > 0;) {
        const Segment &s = run[k];
        if (k > 0) {
            const Segment &previous = run[k - 1];
            QPointF corner;
            if (s.fromRadius == previous.toRadius && gentle(-s.normal, -previous.normal, s.fromRadius, corner)) {
                outline.append(s.from + corner);
                continue;
            }
            outline.append(s.from - s.normal * s.fromRadius);
            join(s.from, -s.normal, s.fromRadius, -previous.normal, previous.toRadius, -previous.direction);
        } else {
            outline.append(s.from - s.normal * s.fromRadius);
        }
    }
    cap(first.from, -first.normal, -first.direction, first.fromRadius);
    return outline;
}

}

QPainterPath strokeOutline(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    tolerance = std::max(tolerance, 1e-4);
    const auto addDisc = [&](QPointF centre, qreal radius) {
        // Round the same way as the outlines' round ends (the normal is always the direction
        // turned the same way, so their half turns always sweep the same way): where a disc
        // overlaps an outline, the winding rule adds them up.
        QPolygonF disc;
        disc.append(centre + QPointF(radius, 0));
        addArc(disc, centre, 0, cross(QPointF(0, 1), QPointF(1, 0)) >= 0 ? 2 * M_PI : -2 * M_PI, radius, radius, tolerance);
        path.addPolygon(disc);
        path.closeSubpath();
    };
    // The stroke as one outline per stretch of ink: few edges, so it fills quickly.
    std::vector<Segment> run;
    const auto finish = [&]() {
        if (run.empty()) {
            return;
        }
        // Where two segments meet: widths as good as equal (as pressure changes from point to
        // point) meet halfway, within tolerance of either; widths that differ more each keep their
        // own, and the wider one's round end, which reaches beyond the joint, is a disc there.
        // A sharp turn between segments shorter than the stroke is wide gets a disc too: the round
        // ends there stick out of the outline.
        for (size_t k = 0; k + 1 < run.size(); ++k) {
            Segment &s = run[k];
            Segment &next = run[k + 1];
            const qreal wider = std::max(s.toRadius, next.fromRadius);
            if (std::abs(s.toRadius - next.fromRadius) <= 2 * tolerance) {
                s.toRadius = next.fromRadius = (s.toRadius + next.fromRadius) / 2;
            } else {
                addDisc(s.to, wider);
                continue;
            }
            if (dot(s.direction, next.direction) < SharpTurnCosine && std::min(QLineF(s.from, s.to).length(), QLineF(next.from, next.to).length()) < wider) {
                addDisc(s.to, wider);
            }
        }
        path.addPolygon(outlineOf(run, tolerance));
        path.closeSubpath();
        run.clear();
    };
    for (qsizetype j = 0; j + 1 < points.size() && j < segmentWidths.size(); ++j) {
        const qreal radius = segmentWidths.at(j) / 2;
        if (!(radius > 0)) {
            finish(); // no ink here: the stroke goes on as another piece
            continue;
        }
        const QPointF a = points.at(j);
        const QPointF b = points.at(j + 1);
        const qreal length = QLineF(a, b).length();
        if (!(length > 0)) {
            addDisc(a, radius); // the round ends of a segment of no length
            continue;
        }
        const QPointF direction = (b - a) / length;
        run.push_back(Segment{a, b, direction, QPointF(-direction.y(), direction.x()), radius, radius});
    }
    finish();
    return path;
}

qreal outlineTolerance(const QPainter &painter)
{
    const qreal deviceScale = std::sqrt(std::abs(painter.deviceTransform().determinant()));
    return 0.1 / std::max(deviceScale, 1e-6);
}

}
