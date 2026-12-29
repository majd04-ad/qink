// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Fingers on the view of an input test's window, and a touchpad's scrolling.

#ifndef FINGERS_H
#define FINGERS_H

#include "app/canvas/widget.h"
#include "canvasview.h"
#include "inputwindow.h"

#include <QApplication>
#include <QPointingDevice>
#include <QScrollBar>
#include <QTest>
#include <QWheelEvent>

// Two fingers go down and move, at positions in the viewport (all on the test screen at 125% too),
// and stay down.
inline void pinch(Window &w, QPointingDevice *screen, QPoint from0, QPoint from1, QPoint to0, QPoint to1)
{
    QWidget *viewport = w.scrollArea()->viewport();
    QTest::touchEvent(viewport, screen).press(0, from0, viewport).press(1, from1, viewport);
    QTest::touchEvent(viewport, screen).move(0, to0, viewport).move(1, to1, viewport);
}

inline void lift(Window &w, QPointingDevice *screen, QPoint at0, QPoint at1)
{
    QWidget *viewport = w.scrollArea()->viewport();
    QTest::touchEvent(viewport, screen).release(0, at0, viewport).release(1, at1, viewport);
}

// A finger tap at a canvas position, sent as the system sends touch: to the viewport.
inline void tap(Window &w, QPointingDevice *screen, QPointF canvasPos)
{
    w.useTestClock(); // down and up at one time, however slow the machine: a tap
    QWidget *viewport = w.scrollArea()->viewport();
    const QPoint at = w.canvas->toView(canvasPos).toPoint();
    QTest::touchEvent(viewport, screen).press(0, at, viewport);
    QTest::touchEvent(viewport, screen).release(0, at, viewport);
}

// A touchpad's scroll event over the canvas, of a phase, moving the pages by pixels: its turn, in
// eighths of a degree, is what moves them that far (a notch's worth, 120, is the system's step).
inline void touchpad(Window &w, Qt::ScrollPhase phase, QPoint pixels = QPoint())
{
    const QPointF pos(300, 200);
    const int step = w.verticalScrollBar()->singleStep() * QApplication::wheelScrollLines();
    QVERIFY(120 % step == 0 || step % 120 == 0);
    const QPoint angle = pixels * 120 / step;
    QVERIFY(angle * step / 120 == pixels);
    QWheelEvent event(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), pixels, angle, Qt::NoButton, Qt::NoModifier, phase, false);
    QApplication::sendEvent(w.canvas, &event);
    QVERIFY(event.isAccepted());
}

#endif // FINGERS_H
