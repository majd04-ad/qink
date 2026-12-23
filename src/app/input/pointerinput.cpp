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
    case QEvent::MouseButtonDblClick: // the second press of two quick ones: Qt sends no other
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
    // A finger's mouse events come with the touch screen as their device: from Windows, and from Qt
    // for touches no one took. The finger is read from the touch events instead.
    const bool fromFinger = event.pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen;
    const bool ignored = PenProximity::isNear() || m_penDown || fromFinger;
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
    return TouchPinch{(lastFirst + lastSecond) / 2.0, (first + second) / 2.0, QLineF(lastFirst, lastSecond).length(), QLineF(first, second).length()};
}

void PointerInput::touchSeen(const QTouchEvent &event)
{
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

std::optional<QPointF> PointerInput::touchTap(const QTouchEvent &event, std::optional<quint64> now)
{
    const quint64 time = now.value_or(event.timestamp());
    const auto &points = event.points();
    if (event.type() == QEvent::TouchBegin && !touching()) {
        m_tapPossible = points.size() == 1;
        if (m_tapPossible) {
            m_tapStart = points.at(0).globalPosition();
            m_tapTime = time;
        }
        return std::nullopt;
    }
    // A second finger, a move too far, or a touch taken away ends the chance of a tap.
    if (points.size() != 1 || event.type() == QEvent::TouchCancel || event.type() == QEvent::TouchBegin
        || QLineF(points.at(0).globalPosition(), m_tapStart).length() >= TapDistance) {
        m_tapPossible = false;
    }
    if (event.type() != QEvent::TouchEnd || !m_tapPossible) {
        return std::nullopt;
    }
    m_tapPossible = false;
    if (time - m_tapTime > TapMilliseconds) {
        return std::nullopt;
    }
    return points.at(0).globalPosition();
}

bool PointerInput::touching() const
{
    return !m_lastTouch.isEmpty();
}

void PointerInput::penLeft()
{
    m_penDown = false;
}

bool PointerInput::penDown() const
{
    return m_penDown;
}
