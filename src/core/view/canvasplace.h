// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CANVASPLACE_H
#define CANVASPLACE_H

#include <QPoint>
#include <QSize>

namespace QInkDoc
{

// Where a canvas (a document's pages, laid out at a zoom) lies in a view of it, in logical pixels:
// scrolled if it is larger than the view, else in the middle of its width and at its top.
struct CanvasPlace {
    // The largest height and width of a canvas. Positions are ints in Qt's rectangles and scroll
    // bars: at half their range, a position and a view more or less still is one.
    static constexpr int MaxSide = 1 << 30;

    QSize canvas;
    QSize view;

    // The view to lay a canvas out for, one of now with the scroll bars that show, and of
    // withoutBars: without, if the canvas fits there and no bar is needed.
    static QSize viewFor(QSize canvas, QSize now, QSize withoutBars);

    // How far the canvas scrolls: not at all on an axis on which it fits.
    QPoint scrollMaximum() const;
    // The canvas's top left in the view, scrolled so far.
    QPoint origin(QPoint scroll) const;
};

}

#endif // CANVASPLACE_H
