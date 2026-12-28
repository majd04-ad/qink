// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/touchgestures.h"
#include "app/canvas/pengestures.h"
#include "app/canvas/rulercontroller.h"
#include "app/canvas/tools/canvastools.h"
#include "app/canvas/viewscroller.h"
#include "app/canvas/widget.h"
#include "app/input/penproximity.h"
#include "app/input/pointerinput.h"
#include "core/logging.h"

#include <QInputDevice>
#include <QTouchEvent>

TouchGestures::TouchGestures(Widget &canvas, CanvasTools &tools, RulerController &ruler, ViewScroller &scroller, PointerInput &input, PenGestures &pen)
    : m_canvas(canvas)
    , m_tools(tools)
    , m_ruler(ruler)
    , m_scroller(scroller)
    , m_input(input)
    , m_gestures(pen)
{
}

// Logs a touch event's points: where each is, and how large and how hard, for telling a palm from a
// finger. Only while qink.input's debug messages are on.
static void logTouch(const QTouchEvent &event)
{
    if (!lcInput().isDebugEnabled()) {
        return;
    }
    const bool hasArea = event.device() && event.device()->capabilities().testFlag(QInputDevice::Capability::Area);
    qCDebug(lcInput) << "Touch" << event.type() << "from" << (event.device() ? event.device()->name() : QString()) << "reports sizes" << hasArea;
    for (const QEventPoint &point : event.points()) {
        qCDebug(lcInput) << "Touch point" << point.id() << point.state() << "at" << point.position() << "from" << point.lastPosition() << "size"
                         << point.ellipseDiameters() << "pressure" << point.pressure();
    }
}

bool TouchGestures::handle(const QTouchEvent &touch, std::optional<quint64> now)
{
    // A finger landing on the text being written is the editor's, as the pen is: the system clicks
    // it there. Qt sends the rest of that touch to no one else.
    if (touch.type() == QEvent::TouchBegin && !m_input.touching() && m_canvas.currentState() == CanvasState::TEXTING && touch.points().size() == 1
        && m_tools.text().editorContains(m_canvas.fromGlobal(touch.points().at(0).globalPosition()))) {
        return false;
    }
    logTouch(touch);
    // While the pen is near the screen or on it, touch is the hand that holds it: a touch begun then,
    // or going on when the pen comes, does nothing until its fingers lift.
    const bool penBusy = PenProximity::isNear() || m_input.penDown();
    const std::optional<QPointF> tap = m_input.touchTap(touch, now);
    if (touch.type() == QEvent::TouchBegin) {
        // A finger landing beside others, which Qt can send as a begin of its own, joins their touch.
        if (!m_input.touching()) {
            m_pinch.reset();
            // A finger landing during a glide catches it: the glide stops, and the touch drags on.
            m_touchCaughtGlide = m_scroller.fingerLanded();
            m_touchWasMulti = false;
        }
        if (touch.points().size() > 1) {
            m_touchWasMulti = true;
        }
        m_touchIgnored = (m_input.touching() && m_touchIgnored) || penBusy;
        // A touch whose first finger lands on the ruler moves and turns it, and does nothing else.
        if (!m_input.touching()) {
            m_ruler.letGo();
            if (!m_touchIgnored) {
                m_ruler.grab(touch);
            }
        }
        m_input.touchSeen(touch);
        return true;
    }
    if (penBusy) {
        m_touchIgnored = true;
    }
    if (touch.points().size() > 1) {
        m_touchWasMulti = true;
    }
    if (m_ruler.isGrabbed()) {
        if (!m_touchIgnored) {
            m_ruler.touch(touch);
        }
        m_input.touchSeen(touch);
        if (touch.type() != QEvent::TouchUpdate) {
            m_ruler.letGo();
        }
        return true;
    }
    const auto pinch = m_touchIgnored ? std::nullopt : m_input.touchPinch(touch);
    if (pinch) {
        // Two fingers zoom around the point between them, which moves the page with them. In the
        // viewport, which stays where it is while the canvas zooms.
        const QWidget *viewport = m_canvas.parentWidget();
        if (!m_pinch) {
            // The page point under the fingers as they start to pinch, and the zoom and finger
            // distance then: each move puts that point back under them, so that nothing a move
            // rounds off adds up over a pinch.
            const QPointF canvasPos = m_canvas.fromGlobal(pinch->lastCentre);
            const QInkDoc::PageLayout layout = m_canvas.pageLayout();
            const size_t pageNum = layout.pageAt(canvasPos.y());
            m_pinch = PinchStart{pageNum, layout.toPage(canvasPos, pageNum), m_canvas.zoom(), pinch->lastDistance};
        }
        const QPointF centre = viewport->mapFromGlobal(pinch->centre);
        if (m_pinch->distance > 0.0) {
            m_canvas.zoomAround(m_pinch->zoom * pinch->distance / m_pinch->distance, centre);
        }
        m_canvas.scrollTo(m_canvas.pageLayout().toCanvas(m_pinch->pagePos, m_pinch->pageNum), centre);
        if (m_pinch->distance <= 0.0) {
            m_pinch.reset(); // fingers that started as one: the pinch starts at their next move
        }
    } else {
        // Not two fingers, or not now: a pinch that comes next starts afresh from where it is.
        m_pinch.reset();
        if (const auto delta = m_touchIgnored ? std::nullopt : m_input.touchScroll(touch)) {
            m_scroller.fingerMoved(*delta);
        }
    }
    m_input.touchSeen(touch);
    // One finger lifting after a quick flick: the view glides on.
    if (touch.type() == QEvent::TouchEnd && !m_input.touching() && !m_touchIgnored && !m_touchWasMulti) {
        m_scroller.fingerLifted();
    }
    // The fingers lifted: the pages are drawn sharp at once.
    if (touch.type() != QEvent::TouchUpdate) {
        m_canvas.settleZoomSteps();
    }
    // A tap writes text with the Text tool; with the others a finger never draws.
    if (tap && !m_touchIgnored && !m_touchCaughtGlide && m_gestures.chosenTool() == Tool::TEXT) {
        tapText(*tap);
    }
    if (!m_input.touching()) {
        emit settled();
    }
    return true;
}

void TouchGestures::tapText(QPointF globalPos)
{
    const QPointF pos = m_canvas.fromGlobal(globalPos);
    const auto pen = QPointingDevice::PointerType::Pen;
    m_gestures.handle(PointerEvent{PointerEvent::Phase::Press, pos, 1.0, Qt::LeftButton, Qt::LeftButton, pen, false, true});
    m_gestures.handle(PointerEvent{PointerEvent::Phase::Release, pos, 0.0, Qt::LeftButton, Qt::NoButton, pen, false, true});
}

void TouchGestures::ignore()
{
    m_touchIgnored = true;
}
