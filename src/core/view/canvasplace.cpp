// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/view/canvasplace.h"

#include <algorithm>

namespace QInkDoc
{

QSize CanvasPlace::viewFor(QSize canvas, QSize now, QSize withoutBars)
{
    const bool fits = canvas.width() <= withoutBars.width() && canvas.height() <= withoutBars.height();
    return fits ? withoutBars : now;
}

QPoint CanvasPlace::scrollMaximum() const
{
    return QPoint(std::max(0, canvas.width() - view.width()), std::max(0, canvas.height() - view.height()));
}

QPoint CanvasPlace::origin(QPoint scroll) const
{
    // Halves rounded down each, as QScrollArea centres a widget.
    const int x = canvas.width() > view.width() ? -scroll.x() : view.width() / 2 - canvas.width() / 2;
    return QPoint(x, canvas.height() > view.height() ? -scroll.y() : 0);
}

}
