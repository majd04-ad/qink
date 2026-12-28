// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef VIEWSCROLLER_H
#define VIEWSCROLLER_H

#include "app/input/glide.h"
#include "app/input/wheelacceleration.h"

#include <QHash>
#include <QObject>
#include <QPoint>
#include <QPointF>

#include <functional>
#include <optional>

class FrameClock;
class QPointingDevice;
class QScrollBar;
class QWheelEvent;
class QWidget;

// Scrolls the canvas's view by its scroll bars: after a finger, the Hand tool, a touchpad or the
// mouse wheel. After a quick flick the view glides on, and a wheel notch eases to where it goes.
// Who gets a touch or a wheel event is the canvas's to say.
class ViewScroller : public QObject
{
    Q_OBJECT

public:
    // Moves on with the frames of canvas's window; clock tells the time, in milliseconds.
    ViewScroller(QWidget *canvas, QScrollBar *horizontalBar, QScrollBar *verticalBar, std::function<qint64()> clock);

    // Whether the view glides on after a flick.
    bool isGliding() const;
    // Stops a glide, or the move of a wheel notch, where it is.
    void stop();

    // One finger drags the view. Landing during a glide catches it: the glide stops, and the touch
    // drags on; true then.
    bool fingerLanded();
    // The finger moved by delta: the view follows by whole pixels, and keeps the rest for its next move.
    void fingerMoved(QPointF delta);
    // Lifted after a quick flick: the view glides on.
    void fingerLifted();

    // The Hand tool drags the view, from handDragStarted() to handDragEnded(), which lets it glide on.
    void handDragStarted();
    void handDragEnded();
    bool isHandDragging() const;
    // Moves the view by delta, as its scroll bars would; part of the drag while the hand drags.
    void scrollBy(QPoint delta);

    // A wheel event without Ctrl: a touchpad's scroll (it has phases) and whole notches of a mouse
    // wheel scroll the view, whether or not they come with pixels (on Wayland they do). False for the
    // rest, the scroll area's: a wheel turning in parts of a notch, and other modifiers.
    bool wheel(const QWheelEvent &wheel);

private:
    // Moves the view by whole pixels; how far it went before the document's end.
    QPoint moveBars(QPoint delta);
    // The drag ended: the view glides on if it was a flick.
    void release();
    // A touchpad's scroll, told by its phases: the view follows the fingers and glides on after
    // a quick lift, unless the system glides it itself (ScrollMomentum).
    void touchpadScroll(const QWheelEvent &wheel);
    // Moves the view by a wheel event's pixels, or else its turn as the scroll area would; how far
    // it moved.
    QPoint scrollByWheel(const QWheelEvent &wheel);
    // A whole notch of the mouse wheel: the view eases a step further, more for quick notches.
    void wheelNotch(const QWheelEvent &wheel);
    // Moves the view on by the time now, at each frame while it glides or eases to a notch.
    void frameTick();

    QScrollBar *m_horizontalBar;
    QScrollBar *m_verticalBar;
    std::function<qint64()> m_clock;
    FrameClock *m_frameClock; // the canvas's child
    // After a quick flick the view glides on, slowing down, a frame at a time: where it is comes
    // from the time since the lift, so that it covers the same distance at any frame rate.
    Glide m_glide;
    QPoint m_glideApplied; // how far the glide has moved the view so far, in whole pixels
    QPointF m_fingerRemainder; // what one finger moved that the view could not follow yet, being less than a pixel
    bool m_handDragging = false; // the Hand tool drags the view
    bool m_touchpadMomentum = false; // the system glides the touchpad's scroll under way itself
    // The view easing to where wheel notches take it: from where it was at the last notch, at ms.
    struct WheelMove {
        QPointF from;
        QPointF to;
        qint64 ms;
    };
    std::optional<WheelMove> m_wheelMove;
    WheelAcceleration m_wheelAcceleration;
    QPointF m_wheelRemainder; // what a touchpad moved that the view could not follow yet
    // When each wheel last turned by part of a notch: such a wheel's whole notches are only quick
    // turns, the scroll area's as its parts are.
    QHash<const QPointingDevice *, qint64> m_fineWheels;
};

#endif // VIEWSCROLLER_H
