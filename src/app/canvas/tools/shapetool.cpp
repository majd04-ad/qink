// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/shapetool.h"
#include "core/editing/commands.h"
#include "core/geometry.h"

#include <QLineF>
#include <QPainter>
#include <QTransform>
#include <qmath.h>

#include <algorithm>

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

    switch (m_shape) {
    case Shape::Line:
        // A ruler line starts where the pen went down, on the page.
        m_stroke.points.append(limitToPage(snapped(m_host.pageLayout().toPage(event.pos, m_pageNum))));
        m_stroke.pressures.append(1);
        m_host.setCurrentState(CanvasState::RULING);
        break;
    case Shape::Circle:
        m_host.setCurrentState(CanvasState::CIRCLING);
        break;
    case Shape::Rectangle:
        m_host.setCurrentState(CanvasState::RECTING);
        break;
    }

    m_host.overlay().fit(m_host.renderer(), m_pageNum);
    m_host.overlay().clearDrawn(); // nothing, unless the last shape was never let go
    m_drawing = true;
}

bool ShapeTool::usesOverlay() const
{
    return true;
}

void ShapeTool::updateStroke(QPointF mousePos)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    QPointF pagePos = snapped(layout.toPage(mousePos, m_pageNum));

    if (m_shape == Shape::Line) {
        pagePos = rulerEnd(m_stroke.points.first(), pagePos);
        if (m_stroke.points.length() > 1) {
            m_stroke.points.removeAt(1);
            m_stroke.pressures.removeAt(1);
        }
        m_stroke.points.append(pagePos);
        m_stroke.pressures.append(1);
        return;
    }

    m_stroke.points.clear();
    m_stroke.pressures.clear();
    // The shape stays whole on its page.
    const QPointF firstPagePos = limitToPage(snapped(layout.toPage(m_firstMousePos, m_pageNum)));

    if (m_shape == Shape::Circle) {
        // Its center is on the page, and its radius stops where the circle touches the page edge.
        const QRectF page = pageRect();
        const qreal maxRadius =
            std::min({firstPagePos.x() - page.left(), page.right() - firstPagePos.x(), firstPagePos.y() - page.top(), page.bottom() - firstPagePos.y()});
        const qreal radius = std::min(QLineF(firstPagePos, pagePos).length(), maxRadius);
        const qreal phi0 = QLineF(firstPagePos, pagePos).angle() * M_PI / 180.0;

        const int N = 100;
        for (int i = 0; i <= N; ++i) {
            const qreal phi = phi0 + i * (2.0 * M_PI / N);
            m_stroke.points.append(QPointF(firstPagePos.x() + radius * cos(phi), firstPagePos.y() - radius * sin(phi)));
            m_stroke.pressures.append(1.0);
        }
        return;
    }

    // A rectangle's corners stop at the page edge.
    pagePos = limitToPage(pagePos);
    m_stroke.points.append(QPointF(firstPagePos.x(), firstPagePos.y()));
    m_stroke.points.append(QPointF(firstPagePos.x(), pagePos.y()));
    m_stroke.points.append(QPointF(pagePos.x(), pagePos.y()));
    m_stroke.points.append(QPointF(pagePos.x(), firstPagePos.y()));
    m_stroke.points.append(QPointF(firstPagePos.x(), firstPagePos.y()));
    for (int i = 0; i < 5; i++) {
        m_stroke.pressures.append(1.0);
    }
}

void ShapeTool::paintOverlay()
{
    ToolOverlay &overlay = m_host.overlay();
    // A zoom meanwhile makes the canvas fit it to the page in the middle of the view.
    overlay.fit(m_host.renderer(), m_pageNum);
    const QRectF before = overlay.drawn();
    overlay.clearDrawn();

    // Around the shape by a whole pen width: more than its round caps and joins reach.
    const qreal zoom = m_host.zoom();
    const qreal pad = m_stroke.penWidth * zoom + 2.0;
    const QRectF outline = QTransform::fromScale(zoom, zoom).mapRect(m_stroke.points.boundingRect()).adjusted(-pad, -pad, pad, pad);
    QPainter painter(&overlay.pixmap());
    const QRectF drawn = overlay.clearForPainting(painter, outline);
#if !(defined(_WIN32) || defined(_WIN64)) // turn off antialiasing on windows to speed up drawing
    painter.setRenderHints(PageRenderer::RenderHints);
#endif
    m_stroke.paint(painter, zoom);
    painter.end();

    const QPointF pageTopLeft = m_host.pageLayout().toCanvas(QPointF(0.0, 0.0), m_pageNum);
    m_host.updateCanvas(before.united(drawn).translated(pageTopLeft).toAlignedRect());
}

void ShapeTool::move(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    updateStroke(event.pos);
    paintOverlay();
}

void ShapeTool::release(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    m_drawing = false;
    updateStroke(event.pos);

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
