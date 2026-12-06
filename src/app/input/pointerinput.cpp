// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/pointerinput.h"
#include "app/input/penproximity.h"

#include <QLineF>

PointerInput::PointerInput()
{
    PenProximity::watch();
}

std::optional<PointerEvent> PointerInput::fromTablet(const QTabletEvent &event)
{
    PointerEvent::Phase phase;
    switch (event.type()) {
    case QEvent::TabletPress:
        phase = PointerEvent::Phase::Press;
        m_penDown = true;
        break;
    case QEvent::TabletMove:
        phase = PointerEvent::Phase::Move;
        break;
    case QEvent::TabletRelease:
        phase = PointerEvent::Phase::Release;
        m_penDown = false;
        break;
    default:
        return std::nullopt;
    }
    return PointerEvent{phase, event.position(), event.pressure(), event.button(), event.buttons(), event.pointerType(), true};
}

std::optional<PointerEvent> PointerInput::fromMouse(const QMouseEvent &event)
{
    PointerEvent::Phase phase;
    switch (event.type()) {
    case QEvent::MouseButtonPress:
        phase = PointerEvent::Phase::Press;
        break;
    case QEvent::MouseMove:
        phase = PointerEvent::Phase::Move;
        break;
    case QEvent::MouseButtonRelease:
        phase = PointerEvent::Phase::Release;
        break;
    default:
        return std::nullopt;
    }
    const bool ignored = PenProximity::isNear() || m_penDown;
    if (phase == PointerEvent::Phase::Release) {
        m_penDown = false; // in case the pen's release never came
    }
    if (ignored) {
        return std::nullopt;
    }
    return PointerEvent{phase, event.position(), 1.0, event.button(), event.buttons(), QPointingDevice::PointerType::Pen, false};
}

QPointF PointerInput::lastPosition(const QEventPoint &point) const
{
    // A finger new since the last event has not moved.
    return m_lastTouch.value(point.id(), point.globalPosition());
}

std::optional<QPointF> PointerInput::touchScroll(const QTouchEvent &event) const
{
    const auto &points = event.points();
    if (points.size() != 1) {
        return std::nullopt;
    }
    return points.at(0).globalPosition() - lastPosition(points.at(0));
}

std::optional<TouchPinch> PointerInput::touchPinch(const QTouchEvent &event) const
{
    const auto &points = event.points();
    if (points.size() != 2 || !(event.touchPointStates() & QEventPoint::State::Updated) || (event.touchPointStates() & QEventPoint::State::Released)) {
        return std::nullopt;
    }
    const QPointF lastFirst = lastPosition(points.at(0));
    const QPointF lastSecond = lastPosition(points.at(1));
    const QPointF first = points.at(0).globalPosition();
    const QPointF second = points.at(1).globalPosition();
    const qreal lastDistance = QLineF(lastFirst, lastSecond).length();
    return TouchPinch{(lastFirst + lastSecond) / 2.0, (first + second) / 2.0, lastDistance > 0.0 ? QLineF(first, second).length() / lastDistance : 1.0};
}

void PointerInput::touchSeen(const QTouchEvent &event)
{
    if (event.type() == QEvent::TouchBegin) {
        m_lastTouch.clear();
    }
    for (const QEventPoint &point : event.points()) {
        if (point.state() == QEventPoint::State::Released) {
            m_lastTouch.remove(point.id());
        } else {
            m_lastTouch.insert(point.id(), point.globalPosition());
        }
    }
    if (event.type() == QEvent::TouchEnd || event.type() == QEvent::TouchCancel) {
        m_lastTouch.clear();
    }
}

bool PointerInput::penDown() const
{
    return m_penDown;
}
