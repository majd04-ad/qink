// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/viewzoom.h"
#include "app/canvas/pengestures.h"
#include "app/canvas/rulercontroller.h"
#include "app/canvas/widget.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{

// What one step of zooming in or out, or one notch of the wheel, zooms by.
constexpr qreal ZoomStep = 1.2;

}

ViewZoom::ViewZoom(Widget &canvas, PenGestures &gestures, RulerController &ruler, std::function<qint64()> clock)
    : m_canvas(canvas)
    , m_gestures(gestures)
    , m_ruler(ruler)
    , m_clock(std::move(clock))
{
    // Long enough for the next of a quick run of zoom steps, such as a held Ctrl and +, to come in.
    m_settleTimer.setSingleShot(true);
    m_settleTimer.setInterval(SettleMilliseconds);
    connect(&m_settleTimer, &QTimer::timeout, this, [this] {
        if (m_canvas.hasClockForTests() && m_clock() - m_stepAt < SettleMilliseconds) {
            m_settleTimer.start(); // not yet by the tests' clock
            return;
        }
        settle();
    });
}

void ViewZoom::setLargest(qreal largest)
{
    m_largest = largest;
}

void ViewZoom::take(qreal zoom)
{
    m_zoom = zoom;
}

void ViewZoom::forget()
{
    m_zoom = 0.0;
}

void ViewZoom::in()
{
    set(m_zoom * ZoomStep, m_canvas.middleOfView(), true);
}

void ViewZoom::out()
{
    set(m_zoom / ZoomStep, m_canvas.middleOfView(), true);
}

void ViewZoom::byNotches(qreal notches, QPointF viewPos)
{
    set(m_zoom * std::pow(ZoomStep, notches), viewPos, true);
}

void ViewZoom::around(qreal zoom, QPointF viewPos)
{
    set(zoom, viewPos, true);
}

void ViewZoom::to(qreal zoom)
{
    set(zoom, m_canvas.middleOfView(), false);
}

void ViewZoom::fitWidth(size_t pageNum)
{
    to(m_canvas.parentWidget()->width() / m_canvas.editor().document().pages[pageNum].width());
}

void ViewZoom::fitHeight(size_t pageNum)
{
    to(m_canvas.parentWidget()->height() / m_canvas.editor().document().pages[pageNum].height());
}

void ViewZoom::keepWithinRoom()
{
    // Pages were added or grew: a canvas higher than positions reach would hide the last ones.
    if (m_canvas.pageLayout().largestZoom(QInkDoc::CanvasPlace::MaxSide) < m_zoom && m_zoom > Min) {
        to(m_zoom); // as large as there is room for
    }
}

void ViewZoom::set(qreal newZoom, QPointF anchor, bool preview)
{
    m_canvas.stopGlide();
    const qreal largest = std::max(Min, m_canvas.pageLayout().largestZoom(QInkDoc::CanvasPlace::MaxSide));
    const bool tooLong = newZoom > largest && m_zoom > 0 && largest < m_largest;
    newZoom = std::clamp(newZoom, Min, std::min(m_largest, largest));
    if (tooLong != m_bounded) {
        m_bounded = tooLong;
        emit statusText(tooLong ? tr("The document is too long to zoom in further") : QString());
    }
    if (newZoom == m_zoom) {
        if (!preview && m_settleTimer.isActive()) {
            settle();
        }
        return;
    }
    // A tool at work goes on on the pictures it has (paintZoom()): the zoom is not previewed.
    if (m_gestures.isUnderway()) {
        m_gestures.aboutToZoom();
        preview = false;
    }

    // The page position under the anchor, to put back under it. A new document has no zoom yet,
    // and nothing in view to keep in place.
    const bool anchored = m_zoom > 0;
    size_t pageNum = 0;
    QPointF pagePos;
    if (anchored) {
        const QPointF canvasAnchor = m_canvas.fromView(anchor);
        const QInkDoc::PageLayout before = m_canvas.pageLayout();
        pageNum = before.pageAt(canvasAnchor.y());
        pagePos = before.toPage(canvasAnchor, pageNum);
    }

    // Started first, so that scrolling below does not draw the pages at every step.
    if (preview) {
        m_stepAt = m_clock();
        m_settleTimer.start();
    } else {
        m_settleTimer.stop();
    }
    m_zoom = newZoom;
    {
        // The canvas resizes and the view scrolls: the ruler is placed once, after both, at the
        // new zoom even when the canvas keeps its size.
        const auto holdRuler = m_ruler.holdLayer();
        m_canvas.layOut();
        emit changed();

        if (anchored) {
            const QPointF moved = m_canvas.pageLayout().toCanvas(pagePos, pageNum);
            m_canvas.scrollTo(moved, anchor);
        }
    }
    m_ruler.placeLayer();

    if (preview) {
        m_canvas.updateCanvas();
    } else {
        settle();
    }
}

void ViewZoom::settleSteps()
{
    if (m_settleTimer.isActive()) {
        settle();
    }
}

void ViewZoom::settle()
{
    m_settleTimer.stop();
    emit settled();
}
