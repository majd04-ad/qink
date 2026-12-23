// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/frameclock.h"

#include <QEvent>
#include <QScreen>
#include <QWidget>
#include <QWindow>

#include <algorithm>
#include <cmath>

FrameClock::FrameClock(QWidget *widget)
    : QObject(widget)
    , m_widget(widget)
{
    m_wait.setSingleShot(true);
    m_wait.setTimerType(Qt::PreciseTimer);
    connect(&m_wait, &QTimer::timeout, this, &FrameClock::tickNow);
}

void FrameClock::start()
{
    m_running = true;
    // Asked again even when running: a request the window will not answer, as when the widget
    // moved to another window, would stop the ticks for good. Requests already made are one.
    if (!m_wait.isActive()) {
        requestFrame();
    }
}

void FrameClock::stop()
{
    m_running = false;
    m_wait.stop();
}

bool FrameClock::isRunning() const
{
    return m_running;
}

qreal FrameClock::framePeriodMs() const
{
    const QScreen *screen = m_widget->screen();
    const qreal rate = screen ? std::clamp<qreal>(screen->refreshRate(), 30, 480) : 60;
    return 1000 / rate;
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
        m_requested = false;
        if (window) {
            window->installEventFilter(this);
        }
    }
    if (window) {
        window->requestUpdate();
        m_requested = true;
    }
}

bool FrameClock::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window || event->type() != QEvent::UpdateRequest || !m_requested) {
        return QObject::eventFilter(watched, event);
    }
    m_requested = false;
    if (m_running) {
        // A frame sooner than the screen's next, as from the timer Qt uses where the system has
        // no frame clock, or from a compositor with nothing new shown: the tick waits until the
        // screen's is due. Asking for another frame then would come late by that timer.
        const qreal period = framePeriodMs();
        const qint64 since = m_sinceTick.isValid() ? m_sinceTick.elapsed() : qint64(period);
        if (since < period * 0.75) {
            m_wait.start(qMax(1, qRound(period - since)));
            return true;
        }
        tickNow();
    }
    return true; // the clock's own frame: the widgets paint on theirs
}

void FrameClock::tickNow()
{
    m_sinceTick.start();
    emit tick();
    if (m_running && !m_wait.isActive()) { // a tick that stops the clock asks for no further frame
        requestFrame();
    }
}
