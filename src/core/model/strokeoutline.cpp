// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/strokeoutline.h"

#include <QLineF>
#include <qmath.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace QInkDoc
{

namespace
{

// The most segments a stretch of an opaque stroke's outline has: a long stroke over the page, as
// one polygon, is far slower to fill than in pieces of nearby segments.
constexpr size_t MaxStretch = 64;

// The largest step in width, in tolerances, that a segment too short to meet the wider round end
// widens to it rather than being covered by a disc: half a device pixel.
constexpr qreal TaperSteps = 5.0;

struct Segment {
    QPointF from;
    QPointF to;
    QPointF direction; // of unit length
    QPointF normal; // the direction turned a quarter, of unit length
    qreal length;
    qreal fromRadius;
    qreal toRadius;
    bool discAtEnd = false; // the joint after it is covered by a disc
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
    // In range before it is made an int: a step of 0, of a very wide stroke, asks for endless points.
    const int count = static_cast<int>(std::max(1.0, std::min(256.0, std::ceil(std::abs(sweep) / step))));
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
// point the winding rule fills it, never leaves it out. Where the widths of two segments differ,
// the joint is the wider one's round end: the narrower one's edge runs until it meets that circle,
// and the outline follows the circle from there, so it covers what the two segments drawn with
// round ends cover. Every arc turns the same way as the round ends do.
QPolygonF outlineOf(const std::vector<Segment> &run, qreal tolerance)
{
    QPolygonF outline;
    // From the edge of the segment coming in (direction inDirection, normal inNormal, radius
    // inRadius at the joint, length inLength) to the edge of the one going out, along the side of
    // the normals. The outline has reached the incoming edge already, not its end.
    const auto join =
        [&](QPointF at, QPointF inDirection, QPointF inNormal, qreal inRadius, QPointF outDirection, QPointF outNormal, qreal outRadius, bool covered) {
            // The side the stroke turns away from is the outer one. Where it turns exactly back on
            // itself (an arrow's barb), neither side is: both go round the half turn, the way the
            // round ends do, so that its round end is there.
            const bool reversal = cross(inDirection, outDirection) == 0 && dot(inDirection, outDirection) < 0;
            const bool outer = reversal || dot(outDirection, inNormal) < 0;
            const qreal turn = reversal ? -M_PI : std::atan2(cross(inNormal, outNormal), dot(inNormal, outNormal));
            if (covered) {
                // A disc covers the joint: any path between the edges will do.
                outline.append(at + inNormal * inRadius);
                if (outer) {
                    addArc(outline, at, angleOf(inNormal), turn, inRadius, outRadius, tolerance);
                } else {
                    outline.append(at);
                    outline.append(at + outNormal * outRadius);
                }
                return;
            }
            const qreal radius = std::max(inRadius, outRadius);
            if (inRadius < radius) {
                // Where the incoming edge meets the circle, then along it to the normal.
                const qreal along = std::sqrt(radius * radius - inRadius * inRadius);
                outline.append(at + inNormal * inRadius - inDirection * along);
                const qreal start = angleOf(inNormal * inRadius - inDirection * along);
                addArc(outline, at, start, -std::acos(inRadius / radius), radius, radius, tolerance);
            } else {
                outline.append(at + inNormal * inRadius);
            }
            if (outer) {
                addArc(outline, at, angleOf(inNormal), turn, radius, radius, tolerance);
            } else {
                outline.append(at);
                outline.append(at + outNormal * radius);
            }
            if (outRadius < radius) {
                // Along the circle from the normal to where the outgoing edge leaves it.
                addArc(outline, at, angleOf(outNormal), -std::acos(outRadius / radius), radius, radius, tolerance);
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
            join(s.to, s.direction, s.normal, s.toRadius, next.direction, next.normal, next.fromRadius, s.discAtEnd);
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
            join(s.from, -s.direction, -s.normal, s.fromRadius, -previous.direction, -previous.normal, previous.toRadius, previous.discAtEnd);
        } else {
            outline.append(s.from - s.normal * s.fromRadius);
        }
    }
    cap(first.from, -first.normal, -first.direction, first.fromRadius);
    return outline;
}

}

namespace
{

QList<QPolygonF> outlinePieces(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance, size_t maxStretch)
{
    QList<QPolygonF> pieces;
    tolerance = std::max(tolerance, 1e-4);
    const auto addDisc = [&](QPointF centre, qreal radius) {
        // Round the same way as the outlines' round ends (the normal is always the direction
        // turned the same way, so their half turns always sweep the same way): where a disc
        // overlaps an outline, the winding rule adds them up.
        QPolygonF disc;
        disc.append(centre + QPointF(radius, 0));
        addArc(disc, centre, 0, cross(QPointF(0, 1), QPointF(1, 0)) >= 0 ? 2 * M_PI : -2 * M_PI, radius, radius, tolerance);
        pieces.append(disc);
    };
    // The stroke as one outline per stretch of ink: few edges, so it fills quickly.
    std::vector<Segment> run;
    const auto finish = [&]() {
        if (run.empty()) {
            return;
        }
        const size_t n = run.size();
        // Each point's round end as drawn segment by segment: the wider of its segments'.
        std::vector<qreal> pointRadius(n + 1);
        pointRadius[0] = run.front().fromRadius;
        pointRadius[n] = run.back().toRadius;
        for (size_t k = 1; k < n; ++k) {
            pointRadius[k] = std::max(run[k - 1].toRadius, run[k].fromRadius);
        }
        for (size_t k = 0; k + 1 < run.size(); ++k) {
            Segment &s = run[k];
            Segment &next = run[k + 1];
            // Widths as good as equal (as pressure changes from point to point) meet halfway,
            // within tolerance of either, so that a gentle turn is one corner.
            if (std::abs(s.toRadius - next.fromRadius) <= 2 * tolerance) {
                s.toRadius = next.fromRadius = (s.toRadius + next.fromRadius) / 2;
                continue;
            }
            // Widths that differ more each keep their own: the joint follows the wider one's round
            // end, where the narrower one's edge meets it. Where the narrower segment is too short
            // to reach it, a small step widens it to the wider one along its length instead (inside
            // what the round ends cover, short of it by no more than the step); a large one is
            // covered by the wider round end as a disc.
            const qreal wider = std::max(s.toRadius, next.fromRadius);
            const qreal narrower = std::min(s.toRadius, next.fromRadius);
            const qreal reach = std::sqrt(wider * wider - narrower * narrower);
            if (reach > (s.toRadius < next.fromRadius ? s.length : next.length)) {
                if (wider - narrower <= TaperSteps * tolerance) {
                    s.toRadius = next.fromRadius = wider;
                } else {
                    addDisc(s.to, wider);
                    s.discAtEnd = true;
                }
            }
        }
        // Over points close together whose widths rise or fall, as where the pen goes down or up,
        // a wider point's round end reaches back or on over narrower ones farther than each
        // joint, deciding alone, keeps: where the outline falls short of it, it is a disc.
        const auto pointAt = [&](size_t k) {
            return k < n ? run[k].from : run[n - 1].to;
        };
        const auto halfWidthAt = [&](size_t k) {
            return k == 0 ? run.front().fromRadius : k == n ? run.back().toRadius : std::max(run[k - 1].toRadius, run[k].fromRadius);
        };
        for (size_t k = 0; k <= n; ++k) {
            if (k > 0 && k < n && run[k - 1].discAtEnd) {
                continue;
            }
            const qreal radius = pointRadius[k];
            const QPointF at = pointAt(k);
            bool short_ = false;
            for (const int step : {-1, 1}) {
                qreal along = 0;
                for (size_t j = k, steps = 0; !short_ && steps < MaxStretch; ++steps) {
                    if ((step < 0 && j == 0) || (step > 0 && j == n)) {
                        break;
                    }
                    along += run[step < 0 ? j - 1 : j].length;
                    j = step < 0 ? j - 1 : j + 1;
                    if (along >= radius) {
                        break;
                    }
                    const QPointF d = pointAt(j) - at;
                    const qreal reach = radius * radius - dot(d, d);
                    short_ = reach > 0 && std::sqrt(reach) > halfWidthAt(j) + 2 * tolerance;
                }
            }
            if (short_) {
                addDisc(at, radius);
            }
        }
        pieces.append(outlineOf(run, tolerance));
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
        if (!std::isfinite(a.x()) || !std::isfinite(a.y()) || !std::isfinite(b.x()) || !std::isfinite(b.y())) {
            finish(); // a point that is no number: left out, the stroke goes on as another piece
            continue;
        }
        const qreal length = QLineF(a, b).length();
        if (!(length > 0)) {
            addDisc(a, radius); // the round ends of a segment of no length
            continue;
        }
        const QPointF direction = (b - a) / length;
        run.push_back(Segment{a, b, direction, QPointF(-direction.y(), direction.x()), length, radius, radius});
        if (run.size() >= maxStretch) {
            finish(); // the next stretch starts here, round ends meeting as a round joint does
        }
    }
    finish();
    return pieces;
}

}

QList<QPolygonF> strokeOutlinePolygons(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance)
{
    return outlinePieces(points, segmentWidths, tolerance, MaxStretch);
}

QPainterPath strokeOutline(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    // Not cut into stretches: where two pieces meet along the edge, antialiasing would add up their
    // coverage, a darker dot on a see-through stroke.
    for (const QPolygonF &piece : outlinePieces(points, segmentWidths, tolerance, std::numeric_limits<size_t>::max())) {
        path.addPolygon(piece);
        path.closeSubpath();
    }
    return path;
}

qreal outlineTolerance(const QPainter &painter)
{
    const qreal deviceScale = std::sqrt(std::abs(painter.deviceTransform().determinant()));
    return 0.1 / std::max(deviceScale, 1e-6);
}

}
