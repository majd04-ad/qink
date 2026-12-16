// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STROKEOUTLINE_H
#define STROKEOUTLINE_H

#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QVector>

namespace QInkDoc
{

// The outline of a stroke through points (already zoomed), as one path to fill with the winding
// rule: each segment, from point j to point j + 1, as wide as segmentWidths[j], round at the ends
// and where it turns. That is the shape the segments drawn one by one with round caps cover,
// within tolerance (in the points' units): round parts are made of straight pieces no farther than
// that from true circles; neighbouring widths that differ by no more than twice that meet halfway,
// and a segment too short to meet a slightly wider neighbour's round end widens to it; a round end
// reaching beyond the outline, as over points close together where the pen goes down or up, is a
// disc. A segment of no width, or with a point that is no number, adds nothing; an empty path for
// fewer than two points.
QPainterPath strokeOutline(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance);

// The same outline as its pieces, for an opaque stroke, each a closed polygon wound the same way
// and filled one by one: one per stretch of ink, a long stretch cut every 64 segments (pieces near
// themselves fill quicker), and a disc where a round end reaches beyond what the outline covers.
// Not for a see-through stroke: where pieces overlap, or meet along the edge, it would show darker.
QList<QPolygonF> strokeOutlinePolygons(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance);

// The tolerance outlines are drawn with on this painter: a tenth of a device pixel, in the
// painter's units. Whatever draws a stroke's outline in parts uses it too, so that the parts are
// the pixels of the whole.
qreal outlineTolerance(const QPainter &painter);

}

#endif // STROKEOUTLINE_H
