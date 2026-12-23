// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/pentool.h"
#include "core/editing/commands.h"
#include "core/geometry.h"

#include <QCoreApplication>

#include <algorithm>
#include <optional>
#include <utility>

PenTool::PenTool(ToolHost &host)
    : m_host(host)
{
}

QRectF PenTool::pageRect(size_t pageNum) const
{
    const auto &page = m_host.editor().document().pages.at(pageNum);
    return QRectF(0.0, 0.0, page.width(), page.height());
}

void PenTool::press(const ToolEvent &event)
{
    m_host.setCurrentState(CanvasState::DRAWING);
    m_drawing = true;
    startAt(event);
}

void PenTool::startAt(const ToolEvent &event)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(event.pos.y());
    const QPointF pagePos = layout.toPage(event.pos, pageNum);

    m_startAtNextMove = false;
    m_pageNum = pageNum;
    m_host.paintingOn(m_pageNum);
    m_finishedStrokes.clear();
    m_penOnPage = pageRect(m_pageNum).contains(pagePos);
    m_pageChosen = m_penOnPage;
    if (m_penOnPage) {
        startStrokePart(pagePos, event.pressure);
    }

    m_previousMousePos = event.pos;
    m_previousPressure = event.pressure;
}

bool PenTool::choosePage(QPointF fromMousePos, QPointF toMousePos)
{
    // The pages this pen move can reach: those under its ends, the ones between them, and the one
    // below, since a position in the gap below a page counts as on that page.
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t fromPage = layout.pageAt(fromMousePos.y());
    const size_t toPage = layout.pageAt(toMousePos.y());
    const size_t first = std::min(fromPage, toPage);
    const size_t last = std::min(std::max(fromPage, toPage) + 1, m_host.editor().document().pages.size() - 1);

    std::optional<std::pair<size_t, qreal>> entered; // the page entered first, and where
    for (size_t pageNum = first; pageNum <= last; ++pageNum) {
        const auto onPage = QInk::clipLine(layout.toPage(fromMousePos, pageNum), layout.toPage(toMousePos, pageNum), pageRect(pageNum));
        if (onPage && onPage->first < onPage->second && (!entered || onPage->first < entered->second)) {
            entered = std::make_pair(pageNum, onPage->first);
        }
    }
    if (!entered) {
        return false;
    }
    m_pageNum = entered->first;
    m_host.paintingOn(m_pageNum);
    m_pageChosen = true;
    return true;
}

void PenTool::startStrokePart(QPointF pagePos, qreal pressure)
{
    const PenStyle style = m_host.penStyle();
    m_stroke = QInkDoc::Stroke();
    m_stroke.pattern = style.pattern;
    m_stroke.points.append(pagePos);
    m_stroke.pressures.append(pressure);
    m_stroke.penWidth = style.width;
    m_stroke.color = style.color;
    m_dashOffset = 0.0;
    m_penOnPage = true;
}

void PenTool::finishStrokePart()
{
    m_stroke.finalize(dotSize(m_host.zoom()));
    // Its segments are on the page already: painted once more over them, their smooth edges would be
    // darker until the page is drawn again. A tap has none, and may have become a dot.
    if (m_stroke.points.size() == 1) {
        m_host.renderer().paintStroke(m_pageNum, m_stroke);
    }
    m_finishedStrokes.push_back(m_stroke);
    m_penOnPage = false;
}

void PenTool::move(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    if (m_startAtNextMove) {
        startAt(event);
        return;
    }
    const QPointF mousePos = event.pos;
    const qreal pressure = event.pressure;

    // A stroke stays on the page it started on: only the part of this pen move that lies on that
    // page is drawn. Leaving the page ends the current part of the stroke at the page edge, and
    // coming back starts a new part at the edge. A pen put down off the pages draws on the first page
    // it moves onto.
    if (!m_pageChosen && !choosePage(m_previousMousePos, mousePos)) {
        m_previousMousePos = mousePos;
        m_previousPressure = pressure;
        return;
    }
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const QPointF from = layout.toPage(m_previousMousePos, m_pageNum);
    const QPointF to = layout.toPage(mousePos, m_pageNum);
    const QRectF page = pageRect(m_pageNum);
    const auto onPage = QInk::clipLine(from, to, page);

    // Coming back only counts if the move really crosses into the page, not just touches its edge.
    if (onPage && (m_penOnPage || onPage->first < onPage->second)) {
        const auto [t0, t1] = *onPage;
        const auto pointAt = [&](qreal t) {
            // Rounding could put an edge point a hair off the page.
            const QPointF point = from + t * (to - from);
            return QPointF(std::clamp(point.x(), page.left(), page.right()), std::clamp(point.y(), page.top(), page.bottom()));
        };
        const auto pressureAt = [&](qreal t) {
            return m_previousPressure + t * (pressure - m_previousPressure);
        };

        if (!m_penOnPage) {
            startStrokePart(pointAt(t0), pressureAt(t0));
        }
        m_stroke.points.append(pointAt(t1));
        m_stroke.pressures.append(pressureAt(t1));
        m_host.renderer().paintNewestSegment(m_pageNum, m_stroke, m_dashOffset);
        m_dashOffset += m_stroke.newestDashes();

        const QPointF drawnFrom = m_previousMousePos + t0 * (mousePos - m_previousMousePos);
        const QPointF drawnTo = m_previousMousePos + t1 * (mousePos - m_previousMousePos);
        const qreal widest = std::max(m_stroke.pressures.last(), m_stroke.pressures.at(m_stroke.pressures.size() - 2));
        repaint(QRectF(drawnFrom, drawnTo).normalized(), widest);

        if (t1 < 1.0) {
            finishStrokePart(); // the pen left the page
            // A short part is a dot now, wider than its segments.
            const QPointF dot = layout.toCanvas(m_finishedStrokes.back().points.first(), m_pageNum);
            repaint(QRectF(dot, dot), 1.0);
        }
    }

    m_previousMousePos = mousePos;
    m_previousPressure = pressure;
}

void PenTool::repaint(const QRectF &points, qreal pressure)
{
    const qreal zoom = m_host.zoom();
    // Half the stroke's width, and what smooth edges spread, more where the page's picture is
    // stretched. A dot is as wide as the pen, however lightly tapped.
    const qreal spread = 2.0 * std::max(1.0, zoom / std::max(m_host.paintZoom(m_pageNum), 0.01));
    const qreal pad = m_stroke.penWidth * std::max(pressure, 1.0) * zoom / 2.0 + spread;
    m_host.updateCanvas(points.adjusted(-pad, -pad, pad, pad).toAlignedRect());
}

void PenTool::release(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }

    // After a zoom the pen has drawn nothing yet: lifting it adds no dot.
    if (!m_startAtNextMove) {
        move(event);
    }
    m_drawing = false;
    m_startAtNextMove = false;
    commitStroke();

    m_host.setCurrentState(CanvasState::IDLE);

    m_host.updateCanvas();
}

void PenTool::cancel(const ToolEvent &event)
{
    Q_UNUSED(event)
    if (!m_drawing) {
        return;
    }
    // What the stroke painted onto the page's buffer is drawn again from the document.
    QRectF drawn;
    qreal pressure = 0.0; // the widest point's
    const auto add = [&](const QInkDoc::Stroke &stroke) {
        drawn |= stroke.points.boundingRect();
        for (const qreal p : stroke.pressures) {
            pressure = std::max(pressure, p);
        }
    };
    if (m_penOnPage) {
        add(m_stroke);
    }
    for (const auto &stroke : m_finishedStrokes) {
        add(stroke);
    }
    if (m_penOnPage || !m_finishedStrokes.empty()) {
        const qreal zoom = m_host.paintZoom(m_pageNum); // of the picture it painted on
        const qreal pad = m_stroke.penWidth * pressure * zoom / 2.0 + 2.0;
        const QRectF region(drawn.topLeft() * zoom, drawn.bottomRight() * zoom);
        m_host.renderer().requestRegion(m_pageNum, region.adjusted(-pad, -pad, pad, pad), m_host.renderSettings());
    }
    m_drawing = false;
    m_startAtNextMove = false;
    m_penOnPage = false;
    m_finishedStrokes.clear();
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
}

void PenTool::aboutToZoom()
{
    if (!m_drawing) {
        return;
    }
    // The stroke drawn so far is only in the page's buffer, which the zoom draws again from the
    // document: it goes into the document first. The pen is then over another point of the page.
    commitStroke();
    m_startAtNextMove = true;
}

void PenTool::commitStroke()
{
    if (m_penOnPage) {
        finishStrokePart();
    }

    // All parts of one pen stroke are one undo step.
    QUndoStack &undoStack = m_host.editor().undoStack();
    if (m_finishedStrokes.size() > 1) {
        undoStack.beginMacro(QCoreApplication::translate("PenTool", "Add Element"));
    }
    for (const auto &stroke : m_finishedStrokes) {
        undoStack.push(new AddElementCommand(&m_host.editor(), m_pageNum, stroke.clone(), true, 0, false, true));
    }
    if (m_finishedStrokes.size() > 1) {
        undoStack.endMacro();
    }
    m_finishedStrokes.clear();
}
