// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/viewscroller.h"
#include "app/canvas/frameclock.h"
#include "app/input/penproximity.h"

#include <QApplication>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

ViewScroller::ViewScroller(QWidget *canvas, QScrollBar *horizontalBar, QScrollBar *verticalBar, std::function<qint64()> clock)
    : m_horizontalBar(horizontalBar)
    , m_verticalBar(verticalBar)
    , m_clock(std::move(clock))
    , m_frameClock(new FrameClock(canvas))
{
    connect(m_frameClock, &FrameClock::tick, this, &ViewScroller::frameTick);
    // Any other input stops a glide: the pen coming near, about to write, and the scroll bars taken.
    connect(PenProximity::watch(), &PenProximity::entered, this, &ViewScroller::stop);
    // The scroll area scrolling meanwhile, by the keys, the wheel or the scroll bars, also stops one.
    for (QScrollBar *bar : {m_horizontalBar, m_verticalBar}) {
        connect(bar, &QScrollBar::sliderPressed, this, &ViewScroller::stop);
        connect(bar, &QScrollBar::actionTriggered, this, &ViewScroller::stop);
    }
}

bool ViewScroller::isGliding() const
{
    return m_glide.isRunning();
}

void ViewScroller::stop()
{
    m_glide.stop();
    m_wheelMove.reset();
    m_frameClock->stop();
}

bool ViewScroller::fingerLanded()
{
    m_fingerRemainder = QPointF();
    const bool caught = m_glide.isRunning();
    m_glide.begin(m_clock());
    m_wheelMove.reset();
    m_frameClock->stop();
    return caught;
}

void ViewScroller::fingerMoved(QPointF delta)
{
    const QPointF move = delta + m_fingerRemainder;
    const QPoint whole = move.toPoint();
    m_fingerRemainder = move - QPointF(whole);
    const QPoint moved = moveBars(-whole);
    if (!moved.isNull()) {
        m_glide.moved(m_clock(), moved);
    }
}

void ViewScroller::fingerLifted()
{
    release();
}

void ViewScroller::handDragStarted()
{
    m_handDragging = true;
    m_glide.begin(m_clock());
    m_wheelMove.reset();
    m_frameClock->stop();
}

void ViewScroller::handDragEnded()
{
    if (std::exchange(m_handDragging, false)) {
        release();
    }
}

bool ViewScroller::isHandDragging() const
{
    return m_handDragging;
}

void ViewScroller::scrollBy(QPoint delta)
{
    const QPoint moved = moveBars(delta);
    if (m_handDragging && !moved.isNull()) {
        m_glide.moved(m_clock(), moved);
    }
}

bool ViewScroller::wheel(const QWheelEvent &wheel)
{
    const QPoint angle = wheel.angleDelta();
    const bool whole = !angle.isNull() && angle.x() % 120 == 0 && angle.y() % 120 == 0;
    const qint64 ms = m_clock();
    if (wheel.phase() == Qt::NoScrollPhase && !whole) {
        m_fineWheels.insert(wheel.pointingDevice(), ms);
    }
    const auto fine = m_fineWheels.constFind(wheel.pointingDevice());
    const bool fineWheel = fine != m_fineWheels.cend() && ms - *fine < 2000;
    if (wheel.phase() != Qt::NoScrollPhase) {
        touchpadScroll(wheel);
    } else if (whole && !fineWheel && wheel.modifiers() == Qt::NoModifier) {
        wheelNotch(wheel);
    } else {
        return false;
    }
    return true;
}

QPoint ViewScroller::moveBars(QPoint delta)
{
    const QPoint from(m_horizontalBar->value(), m_verticalBar->value());
    m_horizontalBar->setValue(from.x() + delta.x());
    m_verticalBar->setValue(from.y() + delta.y());
    return QPoint(m_horizontalBar->value(), m_verticalBar->value()) - from;
}

void ViewScroller::release()
{
    if (m_glide.release(m_clock())) {
        m_glideApplied = QPoint();
        m_frameClock->start();
    }
}

void ViewScroller::touchpadScroll(const QWheelEvent &wheel)
{
    switch (wheel.phase()) {
    case Qt::ScrollBegin: {
        stop();
        m_glide.begin(m_clock());
        m_touchpadMomentum = false;
        m_wheelRemainder = QPointF();
        const QPoint moved = scrollByWheel(wheel); // the system's glide can start with a move
        if (!moved.isNull()) {
            m_glide.moved(m_clock(), moved);
        }
        break;
    }
    case Qt::ScrollUpdate: {
        if (m_glide.isRunning()) { // no Begin came: this is a new scroll
            stop();
            m_glide.begin(m_clock());
        }
        const QPoint moved = scrollByWheel(wheel);
        if (!moved.isNull()) {
            m_glide.moved(m_clock(), moved);
        }
        break;
    }
    case Qt::ScrollMomentum:
        // The system's own glide, after the fingers lifted: it moves the view, not QInk's.
        if (!m_touchpadMomentum) {
            stop();
            m_touchpadMomentum = true;
        }
        scrollByWheel(wheel);
        break;
    case Qt::ScrollEnd:
        if (!m_touchpadMomentum) {
            release();
        }
        break;
    case Qt::NoScrollPhase:
        break;
    }
}

QPoint ViewScroller::scrollByWheel(const QWheelEvent &wheel)
{
    // As far as the scroll area moved the view: a turn in eighths of a degree, a notch's worth (120)
    // the system's wheel lines; the pixels only where a system sends no turn.
    QPointF delta = wheel.pixelDelta();
    const QPoint angle = wheel.angleDelta();
    if (!angle.isNull()) {
        const int lines = QApplication::wheelScrollLines();
        delta = QPointF(angle.x() / 120.0 * lines * m_horizontalBar->singleStep(), angle.y() / 120.0 * lines * m_verticalBar->singleStep());
    }
    // By whole pixels, the rest kept for the next event.
    delta += m_wheelRemainder;
    const QPoint whole = delta.toPoint();
    m_wheelRemainder = delta - QPointF(whole);
    return moveBars(-whole);
}

void ViewScroller::wheelNotch(const QWheelEvent &wheel)
{
    const qint64 ms = m_clock();
    m_glide.stop();
    // Each notch a step of the system's wheel lines, as the scroll area moves, times how quick it is.
    const qreal lines = m_wheelAcceleration.notch(ms) * QApplication::wheelScrollLines();
    const QPointF notches = QPointF(wheel.angleDelta()) / 120.0;
    const QPointF at(m_horizontalBar->value(), m_verticalBar->value());
    // Notches during a move add to where it goes.
    QPointF to =
        (m_wheelMove ? m_wheelMove->to : at) - QPointF(notches.x() * lines * m_horizontalBar->singleStep(), notches.y() * lines * m_verticalBar->singleStep());
    to = QPointF(std::clamp<qreal>(to.x(), m_horizontalBar->minimum(), m_horizontalBar->maximum()),
                 std::clamp<qreal>(to.y(), m_verticalBar->minimum(), m_verticalBar->maximum()));
    m_wheelMove = WheelMove{at, to, ms};
    m_frameClock->start();
}

void ViewScroller::frameTick()
{
    const qint64 ms = m_clock();
    if (m_glide.isRunning()) {
        // By whole pixels, as the scroll bars move; the rest goes with the next frame.
        const QPoint move = m_glide.offsetAt(ms).toPoint() - m_glideApplied;
        m_glideApplied += move;
        const QPoint moved = moveBars(move);
        // An axis that could not move as far has reached the document's end.
        if (moved.x() != move.x()) {
            m_glide.stopAxis(Qt::Horizontal, ms);
        }
        if (moved.y() != move.y()) {
            m_glide.stopAxis(Qt::Vertical, ms);
        }
        if (m_glide.finishedAt(ms)) {
            m_glide.stop();
        }
    }
    if (m_wheelMove) {
        // Easing out: quick at first, slowing down as it arrives.
        const qreal done = std::clamp((ms - m_wheelMove->ms) / m_wheelAcceleration.tuning().animationMs, 0.0, 1.0);
        const QPointF at = m_wheelMove->from + (m_wheelMove->to - m_wheelMove->from) * (1 - std::pow(1 - done, 3));
        m_horizontalBar->setValue(qRound(at.x()));
        m_verticalBar->setValue(qRound(at.y()));
        if (done >= 1) {
            m_wheelMove.reset();
        }
    }
    if (!m_glide.isRunning() && !m_wheelMove) {
        m_frameClock->stop();
    }
}
