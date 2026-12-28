// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TOUCHGESTURES_H
#define TOUCHGESTURES_H

#include <QObject>
#include <QPointF>

#include <optional>

class CanvasTools;
class PenGestures;
class PointerInput;
class QTouchEvent;
class RulerController;
class ViewScroller;
class Widget;

// What fingers do on the canvas: one finger moves the view, two zoom and move it, none does while the
// pen is near or down. A touch that begins on the ruler moves the ruler.
class TouchGestures : public QObject
{
    Q_OBJECT

public:
    TouchGestures(Widget &canvas, CanvasTools &tools, RulerController &ruler, ViewScroller &scroller, PointerInput &input, PenGestures &pen);

    // Whether the canvas took the touch: not one that begins on the text being written.
    // now: the time it came, in milliseconds, where that is not the event's own (the tests' clock).
    bool handle(const QTouchEvent &touch, std::optional<quint64> now);
    // The touch under way does nothing more until its fingers lift.
    void ignore();

signals:
    // The fingers lifted.
    void settled();

private:
    // A finger tap, at a position on the screen, with the Text tool: as a pen's press and lift there.
    void tapText(QPointF globalPos);

    Widget &m_canvas;
    CanvasTools &m_tools;
    RulerController &m_ruler;
    ViewScroller &m_scroller;
    PointerInput &m_input;
    PenGestures &m_gestures;

    // Whether the touch under way is left alone: it began, or went on, while the pen was near or down.
    // Set afresh when a touch begins.
    bool m_touchIgnored = false;
    // A two-finger pinch under way: the page point that stays under the point between the fingers,
    // and the zoom and the distance between the fingers it started with.
    struct PinchStart {
        size_t pageNum;
        QPointF pagePos;
        qreal zoom;
        qreal distance;
    };
    std::optional<PinchStart> m_pinch;
    bool m_touchCaughtGlide = false; // the touch under way caught a glide: it taps nothing
    bool m_touchWasMulti = false; // the touch under way has had two fingers down: it glides nowhere
};

#endif // TOUCHGESTURES_H
