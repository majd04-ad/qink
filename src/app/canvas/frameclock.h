// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FRAMECLOCK_H
#define FRAMECLOCK_H

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QWidget;
class QWindow;

// Ticks once a frame while running, when the screen can take the next frame: it asks the
// widget's window for its frames with QWindow::requestUpdate() and takes them for itself, as Qt
// would repaint the whole window for each (widgets repaint on frames of their own). Ticks come
// no faster than the screen's refresh rate, also where the system's frames are a quicker timer.
// Whatever moves on the ticks works out where it is from the time, so a late or missed frame
// costs smoothness, never speed.
class FrameClock : public QObject
{
    Q_OBJECT

public:
    explicit FrameClock(QWidget *widget); // a child of widget; ticks for the window it is in

    void start(); // ticking from the next frame
    void stop();
    bool isRunning() const;

Q_SIGNALS:
    void tick();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void requestFrame();
    void tickNow(); // and asks for the next frame
    qreal framePeriodMs() const; // the screen's, from its refresh rate

    QWidget *m_widget;
    QPointer<QWindow> m_window; // the window listened to
    bool m_running = false;
    bool m_requested = false; // a frame asked for from m_window, not yet come
    QTimer m_wait; // until the screen's next frame is due, after one that came early
    QElapsedTimer m_sinceTick;
};

#endif // FRAMECLOCK_H
