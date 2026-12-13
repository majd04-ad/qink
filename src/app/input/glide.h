// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GLIDE_H
#define GLIDE_H

#include <QPointF>
#include <QtGlobal>

#include <deque>

// How a flick is measured and how its glide slows down, in logical pixels and milliseconds.
struct GlideTuning {
    qreal sampleMs = 100; // the moves this long before the lift give the speed
    qreal restMs = 50; // no glide when the last move was this long before the lift
    qreal minimumSpeed = 150; // pixels a second; slower lifts do not glide
    // Pixels a second, however many flicks add up. A flick this quick glides 9000 pixels.
    qreal maximumSpeed = 6000;
    // Pixels a second each second, evenly till it stops: a glide goes speed^2 / (2 * this), so
    // twice as quick goes four times as far, as Okular's does.
    qreal deceleration = 2000;
    qreal catchMs = 300; // a flick this soon after catching a glide adds what was left of its speed
};

// The glide after a flick: fed with how far the view moved while dragged and when, it tells
// whether the lift starts a glide and, for any time after the lift, how far the glide has moved
// the view. Time is given, never read, so the glide covers the same distance at any frame rate.
class Glide
{
public:
    explicit Glide(GlideTuning tuning = {});

    // A drag starts at ms. A glide still running is caught: it stops, and its speed is kept for
    // a flick the same way at the end of this drag.
    void begin(qint64 ms);
    // The drag moved the view by scrolled (view pixels) at ms.
    void moved(qint64 ms, QPointF scrolled);
    // The drag ends at ms: whether a glide starts from there.
    bool release(qint64 ms);
    // No glide, nothing caught, and the drag under way lifts without one.
    void stop();
    // That axis reached the document's end at ms: it moves no further.
    void stopAxis(Qt::Orientation axis, qint64 ms);

    bool isRunning() const;
    // How far the glide has moved the view by ms, since the lift.
    QPointF offsetAt(qint64 ms) const;
    // Whether the glide has stopped by ms, or no axis still moves.
    bool finishedAt(qint64 ms) const;
    // Its speed at the lift, in pixels a second.
    QPointF velocity() const;

private:
    struct Sample {
        qint64 ms;
        QPointF position; // how far the drag has moved the view since it began
    };

    void reset(); // no glide, nothing caught; the drag's moves kept
    qreal durationS() const; // from the lift till it stops, in seconds
    qreal elapsedAt(qint64 ms) const; // seconds since the lift, at most the duration
    QPointF velocityAt(qint64 ms) const;

    GlideTuning m_tuning;
    std::deque<Sample> m_samples;
    QPointF m_dragged;
    QPointF m_caught; // the speed of the glide this drag caught
    qint64 m_beginMs = 0;
    bool m_running = false;
    qint64 m_releaseMs = 0;
    QPointF m_velocity;
    bool m_stoppedX = false;
    bool m_stoppedY = false;
    QPointF m_frozen; // the offset a stopped axis stays at
};

#endif // GLIDE_H
