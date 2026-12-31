// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// What the tests need of the canvas and of the lists' gestures that these tell no one else. They
// name TestAccess as their friend, so that no test class need be one.

#ifndef TESTACCESS_H
#define TESTACCESS_H

#include "app/canvas/pengestures.h"
#include "app/canvas/widget.h"
#include "app/panels/dragpicture.h"
#include "app/panels/listgesture.h"
#include "app/panels/panellist.h"

#include <QTest>
#include <QTimer>

struct TestAccess {
    static PenGestures &gestures(Widget *canvas)
    {
        return canvas->m_gestures;
    }

    static ToolOverlay &overlay(Widget *canvas)
    {
        return canvas->m_overlay;
    }

    static PageRenderer &renderer(Widget *canvas)
    {
        return canvas->m_renderer;
    }

    // Where the tool was last, on the canvas.
    static QPointF lastToolPos(Widget *canvas)
    {
        return canvas->m_gestures.m_lastToolEvent.pos;
    }

    static QPointF pagePosToGrid(const Widget *canvas, QPointF pagePos)
    {
        return canvas->pagePosToGrid(pagePos);
    }

    static void setStatusText(Widget *canvas, const QString &text)
    {
        canvas->setStatusText(text);
    }

    static const QPixmap &picture(const DragPicture *drag)
    {
        return drag->m_picture;
    }

    static const QTimer &holdTimer(const Widget *canvas)
    {
        return canvas->m_gestures.m_holdTimer;
    }

    static const QTimer &holdTimer(const ListGesture &gesture)
    {
        return gesture.m_holdTimer;
    }
};

// Whether a press's hold time is over: its timer fired, or the press stopped it. The tests wait
// for the timer rather than for a time of their own, as on macOS a test process, with no window
// on screen, has its timers fire late: CI saw them more than 100 ms behind.
inline bool holdTimeOver(const QTimer &timer)
{
    return QTest::qWaitFor(
        [&timer] {
            return !timer.isActive();
        },
        10000);
}

inline bool holdTimeOver(const Widget *canvas)
{
    return holdTimeOver(TestAccess::holdTimer(canvas));
}

inline bool holdTimeOver(const ListGesture &gesture)
{
    return holdTimeOver(TestAccess::holdTimer(gesture));
}

inline bool holdTimeOver(PanelList *list)
{
    return holdTimeOver(list->gesture());
}

#endif // TESTACCESS_H
