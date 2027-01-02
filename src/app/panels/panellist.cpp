// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/panellist.h"
#include "app/input/penproximity.h"

#include <QAbstractScrollArea>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QScrollBar>
#include <QTabletEvent>
#include <QTouchEvent>

PanelList::PanelList(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_AcceptTouchEvents);
    PenProximity *proximity = PenProximity::watch();
    connect(&m_gesture, &ListGesture::scrolled, this, &PanelList::scrollBy);
    connect(&m_gesture, &ListGesture::heldChanged, this, qOverload<>(&QWidget::update));
    // The pen coming near ends what a finger was doing; the pen leaving ends what it was doing,
    // as no release can come after that.
    connect(proximity, &PenProximity::entered, this, [this] {
        if (m_fingerDown) {
            endFinger();
        }
    });
    connect(proximity, &PenProximity::left, this, [this] {
        if (m_penDown) {
            m_penDown = false;
            m_gesture.cancel();
        }
    });
}

ListGesture &PanelList::gesture()
{
    return m_gesture;
}

void PanelList::setCanvasBusy(std::function<bool()> busy)
{
    m_canvasBusy = std::move(busy);
}

bool PanelList::canvasBusy() const
{
    return m_canvasBusy && m_canvasBusy();
}

void PanelList::canvasSettled()
{
}

QAbstractScrollArea *PanelList::scrollArea() const
{
    for (QWidget *parent = parentWidget(); parent; parent = parent->parentWidget()) {
        if (auto *area = qobject_cast<QAbstractScrollArea *>(parent)) {
            return area;
        }
    }
    return nullptr;
}

bool PanelList::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        touch(static_cast<QTouchEvent *>(event));
        event->accept();
        return true;
    default:
        return QWidget::event(event);
    }
}

void PanelList::touch(QTouchEvent *event)
{
    if (event->type() == QEvent::TouchBegin) {
        m_fingerDown = true;
    }
    if (!m_fingerDown) {
        return; // ended: nothing until all fingers lift
    }
    if (event->type() == QEvent::TouchCancel || PenProximity::isNear() || event->points().size() != 1 || m_penDown || m_mouseDown) {
        endFinger(); // what the pen or the mouse does goes on
        return;
    }
    const QPointF pos = event->points().first().globalPosition();
    switch (event->type()) {
    case QEvent::TouchBegin:
        m_gesture.press(ListGesture::Source::Finger, pos);
        break;
    case QEvent::TouchUpdate:
        m_gesture.move(pos);
        break;
    default:
        m_fingerDown = false;
        m_gesture.release(pos);
        break;
    }
}

void PanelList::tabletEvent(QTabletEvent *event)
{
    event->accept(); // no mouse events made from it
    if (event->pointerType() == QPointingDevice::PointerType::Eraser) {
        return;
    }
    const QPointF pos = event->globalPosition();
    switch (event->type()) {
    case QEvent::TabletPress:
        if (event->button() != Qt::LeftButton) {
            if (!m_penDown) {
                menuAt(pos);
            }
            return;
        }
        if (m_fingerDown) {
            endFinger();
        }
        m_penDown = true;
        m_gesture.press(ListGesture::Source::Pen, pos);
        break;
    case QEvent::TabletMove:
        if (m_penDown) {
            m_gesture.move(pos);
        }
        break;
    case QEvent::TabletRelease:
        // The tip lifted; or no button is down any more, whatever the driver says was released.
        if (m_penDown && (event->button() == Qt::LeftButton || event->buttons() == Qt::NoButton)) {
            m_penDown = false;
            m_gesture.release(pos);
        }
        break;
    default:
        break;
    }
}

namespace
{

// A mouse or a touchpad: not the pen or a finger, which can make mouse events too. Not asked for by
// its own type: on Wayland, Qt gives a mouse's events a touchpad as their device.
bool fromMouse(const QMouseEvent *event)
{
    return event->pointingDevice()->type() != QInputDevice::DeviceType::TouchScreen && !PenProximity::isNear();
}

}

void PanelList::mousePressEvent(QMouseEvent *event)
{
    if (!fromMouse(event) || m_penDown || m_fingerDown) {
        return;
    }
    if (event->button() == Qt::LeftButton) {
        m_mouseDown = true;
        m_gesture.press(ListGesture::Source::Mouse, event->globalPosition());
    } else if (!m_mouseDown) {
        menuAt(event->globalPosition());
    }
}

void PanelList::mouseMoveEvent(QMouseEvent *event)
{
    if (m_mouseDown && fromMouse(event)) {
        m_gesture.move(event->globalPosition());
    }
}

void PanelList::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_mouseDown && event->button() == Qt::LeftButton) {
        m_mouseDown = false;
        m_gesture.release(event->globalPosition());
    }
}

void PanelList::hideEvent(QHideEvent *event)
{
    m_gesture.cancel();
    m_penDown = false;
    m_mouseDown = false;
    m_fingerDown = false;
    QWidget::hideEvent(event);
}

void PanelList::endFinger()
{
    if (m_gesture.active() && m_gesture.source() == ListGesture::Source::Finger) {
        m_gesture.cancel();
    }
    m_fingerDown = false;
}

std::optional<QPointF> PanelList::heldAt() const
{
    if (!m_gesture.held()) {
        return std::nullopt;
    }
    return mapFromGlobal(m_gesture.start());
}

void PanelList::scrollBy(QPointF delta)
{
    // Whole pixels, keeping the rest for the next move, so that a slow finger scrolls all the way.
    m_scrollRest += delta;
    const QPoint whole(static_cast<int>(m_scrollRest.x()), static_cast<int>(m_scrollRest.y()));
    m_scrollRest -= whole;
    if (QAbstractScrollArea *area = scrollArea()) {
        area->verticalScrollBar()->setValue(area->verticalScrollBar()->value() - whole.y());
        area->horizontalScrollBar()->setValue(area->horizontalScrollBar()->value() - whole.x());
    }
}
