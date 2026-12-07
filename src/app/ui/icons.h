// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ICONS_H
#define ICONS_H

#include <QColor>
#include <QIcon>
#include <QString>
#include <QVector>

// The icons of the toolbars, menus and quick menu (ADR 0015). Each is drawn when it is shown,
// in the colours of the palette then, so the icons follow a change between light and dark.
namespace Icons
{
// The desktop theme's icon of this freedesktop name or, where the theme has none, QInk's own.
QIcon themed(const QString &name);
// QInk's own icon of this name (artwork/toolbar), in the palette's text and accent colours.
QIcon bundled(const QString &name);

// A round swatch of a pen colour.
QIcon colorSwatch(const QColor &color);
// A dot as wide, compared with the others, as a pen of this width in points.
QIcon penWidth(qreal width);
// A line with this dash pattern, as a stroke draws it.
QIcon linePattern(const QVector<qreal> &pattern);
// A square filled as a shape with this fill is (as QInkDoc::Stroke::fill; -1: empty).
QIcon shapeFill(int fill);
}

#endif // ICONS_H
