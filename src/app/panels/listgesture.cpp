// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/listgesture.h"

#include <QLineF>

ListGesture::ListGesture(QObject *parent)
    : QObject(parent)
{
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(HoldMilliseconds);
    connect(&m_holdTimer, &QTimer::timeout, this, [this] {
        if (m_state == State::Pressed) {
            m_state = State::Held;
        }
    });
}

void ListGesture::press(Source source, QPointF pos)
{
    m_holdTimer.stop();
    m_state = State::Pressed;
    m_source = source;
    m_start = pos;
    m_last = pos;
    if (source == Source::Finger) {
        m_holdTimer.start();
    }
}

void ListGesture::move(QPointF pos)
{
    if (pos == m_last) {
        return;
    }
    switch (m_state) {
    case State::Idle:
        return;
    case State::Pressed:
        if (!beyondSlop(pos)) {
            return;
        }
        m_holdTimer.stop();
        if (m_source == Source::Finger) {
            m_state = State::Scrolling;
            Q_EMIT scrolled(pos - m_last);
        } else {
            m_state = State::Dragging;
            Q_EMIT dragStarted(m_start);
            Q_EMIT dragMoved(pos);
        }
        break;
    case State::Held:
        if (!beyondSlop(pos)) {
            return;
        }
        m_state = State::Dragging;
        Q_EMIT dragStarted(m_start);
        Q_EMIT dragMoved(pos);
        break;
    case State::Scrolling:
        Q_EMIT scrolled(pos - m_last);
        break;
    case State::Dragging:
        Q_EMIT dragMoved(pos);
        break;
    }
    m_last = pos;
}

void ListGesture::release(QPointF pos)
{
    move(pos); // a release away from the last move moves there first
    const State state = m_state;
    m_state = State::Idle;
    m_holdTimer.stop();
    switch (state) {
    case State::Pressed:
        Q_EMIT tapped(pos);
        break;
    case State::Held:
        Q_EMIT menuRequested(pos);
        break;
    case State::Dragging:
        Q_EMIT dropped(pos);
        break;
    case State::Idle:
    case State::Scrolling:
        break;
    }
}

void ListGesture::cancel()
{
    m_holdTimer.stop();
    const bool wasDragging = m_state == State::Dragging;
    m_state = State::Idle;
    if (wasDragging) {
        Q_EMIT dragCancelled();
    }
}

bool ListGesture::dragging() const
{
    return m_state == State::Dragging;
}

bool ListGesture::beyondSlop(QPointF pos) const
{
    return QLineF(m_start, pos).length() > SlopDistance;
}
