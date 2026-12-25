// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/strokepoints.h"
#include "core/formats/numbertext.h"
#include "core/model/page.h"

#include <cmath>

namespace QInkDoc::StrokePoints
{

Points readPoints(QStringView text)
{
    constexpr qsizetype CharactersAPoint = 14; // about, as QInk writes them
    Points read;
    read.points.reserve(text.size() / CharactersAPoint + 1);
    std::optional<double> x;
    bool haveX = false;
    NumberText::forEach(text, [&](std::optional<double> number) {
        if (!haveX) {
            x = number;
            haveX = true;
            return;
        }
        haveX = false;
        if (x && number) {
            read.points.append(QPointF(*x, *number));
        } else {
            read.leftOut.append(read.listed);
        }
        ++read.listed;
    });
    read.points.squeeze(); // kept as long as the document: a long one has many millions
    read.sound = read.leftOut.isEmpty() && !haveX;
    return read;
}

std::optional<qreal> usableWidth(std::optional<double> width)
{
    return width && *width >= 0.0 && *width <= Page::MaxSide ? width : std::nullopt;
}

bool fitPressures(QList<qreal> &pressures, const Points &points)
{
    bool sound = pressures.isEmpty() || pressures.size() == points.listed;
    for (qreal &pressure : pressures) {
        if (!(std::abs(pressure) <= MostPressure)) { // nor what is no number
            pressure = UsualPressure;
            sound = false;
        }
    }
    pressures.resize(points.listed, UsualPressure);
    for (auto it = points.leftOut.crbegin(); it != points.leftOut.crend(); ++it) {
        pressures.removeAt(*it);
    }
    return sound;
}

} // namespace QInkDoc::StrokePoints
