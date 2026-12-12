// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/frameclock.h"

#include <QEvent>
#include <QWidget>
#include <QWindow>

FrameClock::FrameClock(QWidget *widget)
    : QObject(widget)
    , m_widget(widget)
{
}

void FrameClock::start()
{
    if (m_running) {
        return;
    }
    m_running = true;
    requestFrame();
}

void FrameClock::stop()
{
    m_running = false;
}

bool FrameClock::isRunning() const
{
    return m_running;
}

void FrameClock::requestFrame()
{
    // The window the widget is in now: it can change, when the widget is moved to another
    // window or its window is shown again with a new handle.
    QWindow *window = m_widget->window()->windowHandle();
    if (window != m_window) {
        if (m_window) {
            m_window->removeEventFilter(this);
        }
        m_window = window;
        if (window) {
            window->installEventFilter(this);
        }
    }
    if (window) {
        window->requestUpdate();
    }
}

bool FrameClock::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && event->type() == QEvent::UpdateRequest && m_running) {
        emit tick();
        if (m_running) { // a tick that stops the clock asks for no further frame
            requestFrame();
        }
    }
    return QObject::eventFilter(watched, event); // the widgets paint on this frame too
}
