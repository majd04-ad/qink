// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef POINTERINPUT_H
#define POINTERINPUT_H

#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QPointingDevice>
#include <QTabletEvent>
#include <QTouchEvent>

#include <optional>

// A press, move or release of the pen, its eraser end or the mouse on the canvas, whichever device
// it came from.
struct PointerEvent {
    enum class Phase {
        Press,
        Move,
        Release
    };

    Phase phase;
    QPointF pos; // on the canvas
    qreal pressure; // 0 to 1; the mouse presses fully
    Qt::MouseButton button; // the button that changed, on a press or release
    Qt::MouseButtons buttons; // the buttons held after the event
    QPointingDevice::PointerType pointerType; // the mouse counts as a pen
    bool fromTablet;
};

// Two fingers moving on the screen: where the point between them was and is, and how much farther
// apart they are (above 1) or closer together (below 1) than at the last touch event.
struct TouchPinch {
    QPointF lastCentre; // in the event's widget
    QPointF centre;
    qreal scale;
};

// Turns the canvas's tablet, mouse and touch events into what the canvas acts on. Mouse events are
// left out while a tablet pen is near the screen or touches it: a hand on a touch screen, or the
// pen itself, can cause them too.
class PointerInput
{
public:
    // Starts watching the pen's proximity to the screen.
    PointerInput();

    // A press, move or release; other tablet events give nothing.
    std::optional<PointerEvent> fromTablet(const QTabletEvent &event);
    // A press, move or release, unless the pen is near or down.
    std::optional<PointerEvent> fromMouse(const QMouseEvent &event);
    // How far one finger moved, to scroll the view by; nothing for more fingers.
    static std::optional<QPoint> touchScroll(const QTouchEvent &event);
    // Exactly two touch points, at least one of them moved, none lifted: their pinch. Nothing for
    // other counts.
    static std::optional<TouchPinch> touchPinch(const QTouchEvent &event);

    // Whether the pen touches the screen, from its press to its release.
    bool penDown() const;

private:
    bool m_penDown = false;
};

#endif // POINTERINPUT_H
