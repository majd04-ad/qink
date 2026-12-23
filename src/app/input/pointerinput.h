// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef POINTERINPUT_H
#define POINTERINPUT_H

#include <QHash>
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
    bool fromTouch = false; // a finger's tap, fed to the canvas as a pen's
};

// Two fingers moving on the screen: where the point between them was at the last touch event and is
// now, on the screen, and how far apart they were and are.
struct TouchPinch {
    QPointF lastCentre;
    QPointF centre;
    qreal lastDistance;
    qreal distance;
};

// Turns the canvas's tablet, mouse and touch events into what the canvas acts on. Mouse events are
// left out while a tablet pen is near the screen or touches it: a hand on a touch screen, or the
// pen itself, can cause them too. Mouse events a finger made are always left out.
class PointerInput
{
public:
    // Starts watching the pen's proximity to the screen.
    PointerInput();

    // A press, move or release; other tablet events give nothing.
    std::optional<PointerEvent> fromTablet(const QTabletEvent &event);
    // A press, move or release, unless the pen is near or down or a finger made it.
    std::optional<PointerEvent> fromMouse(const QMouseEvent &event);
    // How far one finger moved on the screen since the last touch event, to scroll the view by;
    // nothing for more fingers.
    std::optional<QPointF> touchScroll(const QTouchEvent &event) const;
    // Exactly two touch points, at least one of them moved, none lifted: their pinch. Nothing for
    // other counts.
    std::optional<TouchPinch> touchPinch(const QTouchEvent &event) const;
    // Notes where the event's fingers are, for the next touch event to be measured from: after the
    // canvas has acted on it, every touch event.
    void touchSeen(const QTouchEvent &event);
    // Whether fingers are on the screen, as the touch events so far tell. A finger that lands beside
    // others can come in a touch begin of its own.
    bool touching() const;
    // Follows a one-finger touch; at its end, where it was a tap (on the screen): down and up within
    // TapMilliseconds, moving less than TapDistance logical pixels. Nothing for any other touch, or
    // one with more fingers at any time. Called before touchSeen() with each touch event. now: the
    // time it came, in milliseconds, where that is not the event's own (the tests' clock).
    std::optional<QPointF> touchTap(const QTouchEvent &event, std::optional<quint64> now = std::nullopt);
    static constexpr int TapMilliseconds = 500;
    static constexpr qreal TapDistance = 8.0;

    // Whether the pen touches the screen, from its press to its release.
    bool penDown() const;
    // The pen is out of reach: it no longer touches the screen, though its release may never come.
    void penLeft();

private:
    // Where a touch point was at the last touch event.
    QPointF lastPosition(const QEventPoint &point) const;

    bool m_penDown = false;
    // Where each finger was at the last touch event, on the screen, by its id. Not Qt's last
    // positions: a release's can be an event behind, which scrolled the view as the finger lifted.
    QHash<int, QPointF> m_lastTouch;
    // The touch under way may still be a tap: where and when its finger went down.
    bool m_tapPossible = false;
    QPointF m_tapStart;
    quint64 m_tapTime = 0;
};

#endif // POINTERINPUT_H
