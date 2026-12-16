// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STROKEOUTLINE_H
#define STROKEOUTLINE_H

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QVector>

namespace QInkDoc
{

// The outline of a stroke through points (already zoomed), as one path to fill with the winding
// rule: each segment, from point j to point j + 1, as wide as segmentWidths[j], round at the ends
// and where it turns, painted in one go. That is the shape the segments drawn one by one with
// round caps cover, within tolerance (in the points' units): round parts are made of straight
// pieces no farther than that from true circles, and where neighbouring widths differ by no more
// than twice that, they meet halfway. A segment of no width adds nothing; an empty path for fewer
// than two points.
QPainterPath strokeOutline(const QPolygonF &points, const QVector<qreal> &segmentWidths, qreal tolerance);

// The tolerance outlines are drawn with on this painter: a tenth of a device pixel, in the
// painter's units. Whatever draws a stroke's outline in parts uses it too, so that the parts are
// the pixels of the whole.
qreal outlineTolerance(const QPainter &painter);

}

#endif // STROKEOUTLINE_H
