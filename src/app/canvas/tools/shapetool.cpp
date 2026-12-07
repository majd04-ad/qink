// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/shapetool.h"
#include "core/editing/commands.h"
#include "core/geometry.h"

#include <QLineF>
#include <QPainter>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <utility>

ShapeTool::ShapeTool(ToolHost &host, Shape shape)
    : m_host(host)
    , m_shape(shape)
{
}

QRectF ShapeTool::pageRect() const
{
    const auto &page = m_host.editor().document().pages.at(m_pageNum);
    return QRectF(0.0, 0.0, page.width(), page.height());
}

QPointF ShapeTool::limitToPage(QPointF pagePos) const
{
    const QRectF rect = pageRect();
    return QPointF(std::clamp(pagePos.x(), rect.left(), rect.right()), std::clamp(pagePos.y(), rect.top(), rect.bottom()));
}

QPointF ShapeTool::rulerEnd(QPointF start, QPointF pagePos) const
{
    const auto onPage = QInk::clipLine(start, pagePos, pageRect());
    if (!onPage) {
        return start;
    }
    return limitToPage(start + onPage->second * (pagePos - start));
}

QPointF ShapeTool::snapped(QPointF pagePos) const
{
    return m_host.snappingToGrid() ? m_host.pagePosToGrid(pagePos) : pagePos;
}

void ShapeTool::press(const ToolEvent &event)
{
    m_pageNum = m_host.pageLayout().pageAt(event.pos.y());
    m_firstMousePos = event.pos;

    const PenStyle style = m_host.penStyle();
    m_stroke = QInkDoc::Stroke();
    m_stroke.pattern = style.pattern;
    m_stroke.penWidth = style.width;
    m_stroke.color = style.color;

    m_host.setCurrentState(CanvasState::SHAPING);

    m_host.overlay().fit(m_host.renderer(), m_pageNum);
    m_host.overlay().clearDrawn(); // nothing, unless the last shape was never let go
    m_shown.clear();
    m_drawing = true;
}

bool ShapeTool::usesOverlay() const
{
    return true;
}

void ShapeTool::updateStroke(QPointF mousePos, bool keepProportions)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    // The shape starts where the pen went down, on its page.
    const QPointF start = limitToPage(snapped(layout.toPage(m_firstMousePos, m_pageNum)));
    QPointF end = snapped(layout.toPage(mousePos, m_pageNum));

    switch (m_shape) {
    case Shape::Line:
    case Shape::Arrow:
    case Shape::DoubleArrow:
        // Turned first, if Shift turns it, then cut where it meets the page edge.
        end = rulerEnd(start, shapePoints(Shape::Line, start, end, m_stroke.penWidth, keepProportions).at(1));
        keepProportions = false;
        break;
    case Shape::Circle: {
        // Its radius stops where the circle touches the page edge.
        const QRectF page = pageRect();
        const qreal maxRadius = std::min({start.x() - page.left(), page.right() - start.x(), start.y() - page.top(), page.bottom() - start.y()});
        const QLineF radius(start, end);
        if (radius.length() > maxRadius) {
            end = start + (end - start) * (maxRadius / radius.length());
        }
        break;
    }
    default:
        // Its corners stop at the page edge.
        end = limitToPage(end);
        break;
    }

    // The shape stays whole on its page.
    m_stroke.points = shapePoints(m_shape, start, end, m_stroke.penWidth, keepProportions);
    for (QPointF &point : m_stroke.points) {
        point = limitToPage(point);
    }
    m_stroke.pressures = QVector<qreal>(m_stroke.points.size(), 1.0);
}

void ShapeTool::paintOverlay()
{
    ToolOverlay &overlay = m_host.overlay();
    // A zoom meanwhile makes the canvas fit it to the page in the middle of the view.
    overlay.fit(m_host.renderer(), m_pageNum);
    overlay.clearDrawn(); // the outline it had

    const qreal zoom = m_host.zoom();
    const QList<QRectF> cover = outlineCover(zoom);
    for (const QRectF &rect : cover) {
        overlay.markDrawn(rect);
    }
    QPainter painter(&overlay.pixmap());
#if !(defined(_WIN32) || defined(_WIN64)) // turn off antialiasing on windows to speed up drawing
    painter.setRenderHints(PageRenderer::RenderHints);
#endif
    m_stroke.paint(painter, zoom);
    painter.end();

    // Repainted: where the outline was, and where it is.
    const QPointF pageTopLeft = m_host.pageLayout().toCanvas(QPointF(0.0, 0.0), m_pageNum);
    for (const QRect &rect : std::as_const(m_shown)) {
        m_host.updateCanvas(rect);
    }
    m_shown.clear();
    for (const QRectF &rect : cover) {
        m_shown.append(rect.translated(pageTopLeft).toAlignedRect());
        m_host.updateCanvas(m_shown.last());
    }
}

QList<QRectF> ShapeTool::outlineCover(qreal zoom) const
{
    // By a whole pen width: more than its round caps and joins reach.
    const qreal pad = m_stroke.penWidth * zoom + 2.0;
    const auto padded = [pad](const QRectF &rect) {
        return rect.adjusted(-pad, -pad, pad, pad);
    };
    // How wide and high at once a rectangle may be before it covers more than the outline: segments
    // in a row share one while their box stays this thin, and a slanted one longer than this is
    // covered in pieces.
    const qreal thin = std::max(2.0 * pad, 32.0);
    const auto isThin = [thin](const QRectF &rect) {
        return std::min(rect.width(), rect.height()) <= thin;
    };

    QList<QRectF> cover;
    QRectF group(zoom * m_stroke.points.first(), QSizeF(0.0, 0.0));
    for (qsizetype i = 1; i < m_stroke.points.size(); ++i) {
        const QPointF from = zoom * m_stroke.points.at(i - 1);
        const QPointF to = zoom * m_stroke.points.at(i);
        const QRectF segment = QRectF(from, to).normalized();
        if (const QRectF joined = group.united(segment); isThin(joined)) {
            group = joined;
            continue;
        }
        cover.append(padded(group));
        if (isThin(segment)) {
            group = segment;
            continue;
        }
        const int pieces = static_cast<int>(std::ceil(std::min(segment.width(), segment.height()) / thin));
        for (int k = 0; k < pieces; ++k) {
            cover.append(padded(QRectF(from + (to - from) * k / pieces, from + (to - from) * (k + 1) / pieces).normalized()));
        }
        group = QRectF(to, QSizeF(0.0, 0.0));
    }
    cover.append(padded(group));
    return cover;
}

void ShapeTool::move(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    updateStroke(event.pos, event.modifiers.testFlag(Qt::ShiftModifier));
    paintOverlay();
}

void ShapeTool::release(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    m_drawing = false;
    updateStroke(event.pos, event.modifiers.testFlag(Qt::ShiftModifier));

    m_host.editor().undoStack().push(new AddElementCommand(&m_host.editor(), m_pageNum, m_stroke.clone()));

    if (m_shape == Shape::Line) {
        const qreal zoom = m_host.zoom();
        QTransform scaleTrans;
        scaleTrans = scaleTrans.scale(zoom, zoom);
        QRect clipRect = scaleTrans.mapRect(m_stroke.points.boundingRect()).toRect();
        const int clipRad = static_cast<int>(zoom * m_stroke.penWidth / 2) + 2;
        clipRect = clipRect.normalized().adjusted(-clipRad, -clipRad, clipRad, clipRad);
        m_host.renderer().renderRegion(m_pageNum, clipRect, m_host.renderSettings());
    } else {
        m_host.renderer().paintStroke(m_pageNum, m_stroke, m_host.zoom(), false);
    }

    m_host.overlay().clearDrawn();
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
}

void ShapeTool::paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const
{
    if (m_drawing && pageNum == m_pageNum) {
        painter.drawPixmap(target, m_host.overlay().pixmap(), source);
    }
}
