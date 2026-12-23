// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STROKEPOINTS_H
#define STROKEPOINTS_H

#include <QList>
#include <QPolygonF>
#include <QStringView>

#include <optional>

// A stroke's points, width and pressures as the files hold them, put right where they cannot be
// used: one bad number costs a point, never the document.
namespace QInkDoc::StrokePoints
{

inline constexpr qreal UsualWidth = 1.41; // Xournal's medium pen; for a width that cannot be used
inline constexpr qreal UsualPressure = 1.0;
inline constexpr qreal MostPressure = 1000.0;

struct Points {
    QPolygonF points;
    QList<qsizetype> leftOut; // the places in the list of those with a coordinate that is no number
    qsizetype listed = 0; // points and leftOut together
    bool sound = true; // every number belongs to a point that is in points
};

// "x y x y …"
Points readPoints(QStringView text);

// Width, if a pen can have it.
std::optional<qreal> usableWidth(std::optional<double> width);

// Makes pressures one a point: as many as were listed, too few made up with UsualPressure, and
// without those of the points left out. False if anything but pressures not given at all was wrong
// with them.
bool fitPressures(QList<qreal> &pressures, const Points &points);

} // namespace QInkDoc::StrokePoints

#endif // STROKEPOINTS_H
