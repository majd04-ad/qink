// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FRAMECLOCK_H
#define FRAMECLOCK_H

#include <QObject>
#include <QPointer>

class QWidget;
class QWindow;

// Ticks once a frame while running, when the screen can take the next frame: it asks the
// widget's window for its frames with QWindow::requestUpdate() and listens for them, never
// taking them from the widgets, which paint on them too. Whatever moves on the ticks works out
// where it is from the time, so a late or missed frame costs smoothness, never speed.
class FrameClock : public QObject
{
    Q_OBJECT

public:
    explicit FrameClock(QWidget *widget); // a child of widget; ticks for the window it is in

    void start(); // ticking from the next frame; nothing if it runs already
    void stop();
    bool isRunning() const;

Q_SIGNALS:
    void tick();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void requestFrame();

    QWidget *m_widget;
    QPointer<QWindow> m_window; // the window listened to
    bool m_running = false;
};

#endif // FRAMECLOCK_H
