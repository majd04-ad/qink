// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LISTGESTURE_H
#define LISTGESTURE_H

#include <QObject>
#include <QPointF>
#include <QTimer>

// What a press on one of the side panel's lists means, from the pen's tip, the mouse's left button
// or one finger, at positions on the screen (so that a list scrolled under a finger does not change
// how far it moved):
// - the pen or the mouse: a drag as soon as it moves more than SlopDistance, otherwise a tap;
// - a finger: moving more than SlopDistance before HoldMilliseconds scrolls; held that long, then
//   moving drags, and lifting without moving asks for the menu; lifted sooner, a tap.
class ListGesture : public QObject
{
    Q_OBJECT
public:
    enum class Source {
        Pen,
        Mouse,
        Finger
    };
    // As the canvas tells a finger's tap from a touch that goes on (PointerInput).
    static constexpr int HoldMilliseconds = 500;
    static constexpr qreal SlopDistance = 8.0;

    explicit ListGesture(QObject *parent = nullptr);

    void press(Source source, QPointF pos);
    void move(QPointF pos);
    void release(QPointF pos);
    // Ends the gesture without a word: a second finger, the pen near, the list hidden.
    void cancel();
    // Whether a drag is under way.
    bool dragging() const;
    // Whether a gesture is under way, and from what.
    bool active() const;
    Source source() const;
    // Whether a finger is held still long enough to drag, and where it went down.
    bool held() const;
    QPointF start() const;

Q_SIGNALS:
    void tapped(QPointF pos);
    void menuRequested(QPointF pos);
    void dragStarted(QPointF pos); // where the press was
    void dragMoved(QPointF pos);
    void dropped(QPointF pos);
    void dragCancelled(); // a drag under way ended by cancel()
    void scrolled(QPointF delta); // a finger's move, to scroll the list by
    void heldChanged(bool held);

private:
    enum class State {
        Idle,
        Pressed, // not yet moved beyond the slop
        Held, // a finger held still for HoldMilliseconds
        Scrolling,
        Dragging
    };
    bool beyondSlop(QPointF pos) const;
    void setState(State state);

    State m_state = State::Idle;
    Source m_source = Source::Pen;
    QPointF m_start;
    QPointF m_last;
    QTimer m_holdTimer;

    friend struct TestAccess; // tests wait for the hold's timer
};

#endif // LISTGESTURE_H
