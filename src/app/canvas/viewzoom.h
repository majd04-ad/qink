// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef VIEWZOOM_H
#define VIEWZOOM_H

#include <QObject>
#include <QPointF>
#include <QString>
#include <QTimer>

#include <cstddef>
#include <functional>

class PenGestures;
class RulerController;
class Widget;

// The canvas's zoom: how large it is, how far it goes, and zooming so that a place in the view stays
// where it is. A run of zoom steps shows the pages already drawn, stretched; once the steps stop,
// the canvas is told to draw them sharp. Drawing them, laying out the canvas and scrolling are the
// canvas's.
class ViewZoom : public QObject
{
    Q_OBJECT

public:
    // How far the canvas zooms out and in; setLargest() may raise the largest.
    static constexpr qreal Min = 0.1;
    static constexpr qreal Max = 10.0;

    // clock tells the time, in milliseconds.
    ViewZoom(Widget &canvas, PenGestures &gestures, RulerController &ruler, std::function<qint64()> clock);

    // 0 while a new document has none yet.
    qreal value() const
    {
        return m_zoom;
    }
    // Whether zoom steps show stretched pages, which are still to be drawn sharp.
    bool isStepping() const
    {
        return m_settleTimer.isActive();
    }

    // The largest zoom: Max, or real size where that lies above it.
    void setLargest(qreal largest);
    // Takes over another canvas's zoom; the canvas is laid out for it by the caller.
    void take(qreal zoom);
    // A new document has no zoom yet: the next one is shown even if it is the same as before.
    void forget();

    // A zoom step around the middle of the view.
    void in();
    void out();
    // Zoom steps by notches of the wheel, or part of one, around a position in the view.
    void byNotches(qreal notches, QPointF viewPos);
    // A zoom step around a position in the view.
    void around(qreal zoom, QPointF viewPos);
    // Zooms around the middle of the view, and has the pages drawn sharp at once.
    void to(qreal zoom);
    // Zooms, sharp at once, so that the page is as wide or as high as the view.
    void fitWidth(size_t pageNum);
    void fitHeight(size_t pageNum);
    // Zooms out as far as a document that grew needs to fit the canvas.
    void keepWithinRoom();
    // Has the pages drawn sharp now if zoom steps are still to be.
    void settleSteps();

signals:
    // Every zoom step, settled or not: the canvas is laid out for it, the view not scrolled yet.
    void changed();
    // Zooming has stopped: the pages are to be drawn sharp.
    void settled();
    // A line for the status bar, or none, when the document starts or stops being too long to zoom
    // in further.
    void statusText(const QString &text);

private:
    // Zooms so that the page position under anchor, a position in the scroll area's view, stays
    // under it. A preview shows the pages already drawn, stretched, until settle() has them drawn
    // sharp; zooming while a gesture is under way has them drawn sharp at once.
    void set(qreal newZoom, QPointF anchor, bool preview);
    void settle();

    Widget &m_canvas;
    PenGestures &m_gestures;
    RulerController &m_ruler;
    std::function<qint64()> m_clock;

    qreal m_zoom = 1.0;
    qreal m_largest = Max;
    bool m_bounded = false; // the last zoom asked for was larger than a document this long can have

    // Running while zoom steps show stretched pages: when it fires, they are drawn sharp.
    QTimer m_settleTimer;
    static constexpr int SettleMilliseconds = 150;
    qint64 m_stepAt = 0; // when the last zoom step came, by the clock
};

#endif // VIEWZOOM_H
