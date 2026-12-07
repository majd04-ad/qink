// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PANELLIST_H
#define PANELLIST_H

#include "app/panels/listgesture.h"

#include <QWidget>

#include <functional>
#include <optional>

class QAbstractScrollArea;
class QTouchEvent;

// A list in the side panel, drawn and read by QInk as the canvas is: the pen's tip, the mouse's
// left button and one finger go to its gesture(); a side button of the pen or the mouse's right
// button asks for the menu at once; the pen's eraser end does nothing; fingers do nothing while the
// pen is near, and the pen coming near or a second finger ends what a finger was doing. A finger's
// scroll moves the scroll area the list is in. Positions are on the screen.
class PanelList : public QWidget
{
    Q_OBJECT
public:
    explicit PanelList(QWidget *parent = nullptr);

    ListGesture &gesture();
    // While this says so, the list draws nothing it can draw later: the canvas is busy.
    void setCanvasBusy(std::function<bool()> busy);
    // The canvas may no longer be busy: what waited is drawn.
    virtual void canvasSettled();

protected:
    // The menu of what is at the position, on the screen.
    virtual void menuAt(QPointF globalPos) = 0;
    // The scroll area the list is the widget of, if any.
    QAbstractScrollArea *scrollArea() const;
    bool canvasBusy() const;
    // Where a finger is held long enough to drag, in the list: what it holds is shown framed.
    std::optional<QPointF> heldAt() const;

    bool event(QEvent *event) override;
    void tabletEvent(QTabletEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void touch(QTouchEvent *event);
    // The finger no longer counts until all fingers lift; a gesture it made ends.
    void endFinger();
    void scrollBy(QPointF delta);

    ListGesture m_gesture;
    bool m_penDown = false; // the tip, from its press
    bool m_mouseDown = false; // the left button, from its press
    bool m_fingerDown = false; // one finger, from its touch until it lifts or the touch is ended
    QPointF m_scrollRest; // what a finger moved that the list did not scroll yet
    std::function<bool()> m_canvasBusy;
};

#endif // PANELLIST_H
