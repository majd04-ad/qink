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

std::optional<QPoint> PointerInput::touchScroll(const QTouchEvent &event)
{
    const auto &points = event.points();
    if (points.size() != 1) {
        return std::nullopt;
    }
    const QPointF pos = points.at(0).position();
    const QPointF lastPos = points.at(0).lastPosition();
    return QPoint(static_cast<int>(pos.x() - lastPos.x()), static_cast<int>(pos.y() - lastPos.y()));
}

std::optional<TouchPinch> PointerInput::touchPinch(const QTouchEvent &event)
{
    const auto &points = event.points();
    if (points.size() != 2 || !(event.touchPointStates() & QEventPoint::State::Updated) || (event.touchPointStates() & QEventPoint::State::Released)) {
        return std::nullopt;
    }
    const QEventPoint &first = points.at(0);
    const QEventPoint &second = points.at(1);
    const qreal lastDistance = QLineF(first.lastPosition(), second.lastPosition()).length();
    const qreal distance = QLineF(first.position(), second.position()).length();
    return TouchPinch{(first.lastPosition() + second.lastPosition()) / 2.0,
                      (first.position() + second.position()) / 2.0,
                      lastDistance > 0.0 ? distance / lastDistance : 1.0};
}

bool PointerInput::penDown() const
{
    return m_penDown;
}
