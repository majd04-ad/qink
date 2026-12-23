// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/qinkdoc.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace QInkDoc
{

QVector<qreal> linePatternOf(QVector<qreal> lengths)
{
    constexpr qsizetype MostLengths = 64;
    constexpr qreal ShortestPattern = 0.05;
    const bool usable = std::all_of(lengths.cbegin(), lengths.cend(), [](qreal length) {
        return std::isfinite(length) && length >= 0.0;
    });
    if (!usable || lengths.size() > MostLengths || std::accumulate(lengths.cbegin(), lengths.cend(), 0.0) < ShortestPattern) {
        return solidLinePattern;
    }
    if (lengths.size() % 2 != 0) {
        lengths += QVector<qreal>(lengths);
    }
    return lengths;
}

QString toARGB(QString rgba)
{
    // #RRGGBBAA
    // 012345678
    QString argb;
    if (rgba.length() == 9) {
        argb.append('#');
        argb.append(rgba.mid(7, 2));
        argb.append(rgba.mid(1, 6));
    } else {
        argb = QString("");
    }

    return argb;
}

QString toRGBA(QString argb)
{
    // #AARRGGBB
    // 012345678
    QString rgba;
    if (argb.length() == 9) {
        rgba.append('#');
        rgba.append(argb.mid(3, 6));
        rgba.append(argb.mid(1, 2));
    } else {
        rgba = QString("");
    }

    return rgba;
}

QColor stringToColor(QString colorString)
{
    QColor color;
    if (colorString.startsWith(u'#')) {
        color = colorString.size() == 7 ? QColor(colorString) : QColor(QInkDoc::toARGB(colorString));
    } else {
        for (int i = 0; i < standardColors.size(); ++i) {
            if (standardColorNames[i].compare(colorString) == 0) {
                color = standardColors.at(i);
            }
        }
    }
    return color;
}

}
