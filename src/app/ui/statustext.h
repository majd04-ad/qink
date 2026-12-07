// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef STATUSTEXT_H
#define STATUSTEXT_H

#include "app/canvas/tools/canvastool.h"

#include <QSizeF>
#include <QString>

// What the status bar says, made from what it shows.
namespace StatusText
{
// A page's paper: A0 to A6 or Letter, either way round, as the page settings offer them; any other
// size in millimetres.
QString paperName(QSizeF points);
// A pen width as Tools › Pen Width names it; a width it has no name for in points.
QString widthName(qreal width);
// What changes how the tool draws, as "Medium · dash line · Pressure"; nothing for a tool whose
// name says it all.
QString toolDetails(Tool tool, const PenStyle &pen, bool pressure);
// Whether the tool draws in the pen's colour.
bool usesColor(Tool tool);
}

#endif // STATUSTEXT_H
