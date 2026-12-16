// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STROKEOUTLINE_H
#define STROKEOUTLINE_H

#include <QPainterPath>
#include <QPolygonF>
#include <QVector>

namespace QInkDoc
{

// The outline of a stroke through points (already zoomed), as one path to fill with the winding
// rule: as wide as widths[i] at point i, the width changing evenly between points, round at both
// ends and round where it turns, painted in one go. Round parts are made of straight pieces no
// farther than tolerance from the true circle (in the points' units). Where two points in a row
// have no width there is no ink; an empty path for fewer than two points.
QPainterPath strokeOutline(const QPolygonF &points, const QVector<qreal> &widths, qreal tolerance);

}

#endif // STROKEOUTLINE_H
