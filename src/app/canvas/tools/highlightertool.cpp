// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/highlightertool.h"
#include "core/editing/commands.h"
#include "core/formats/qinkdoc.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>

HighlighterTool::HighlighterTool(ToolHost &host)
    : m_host(host)
{
}

QPointF HighlighterTool::onPage(QPointF canvasPos) const
{
    const QPointF pagePos = m_host.pageLayout().toPage(canvasPos, m_pageNum);
    const auto &page = m_host.editor().document().pages.at(m_pageNum);
    return QPointF(std::clamp(pagePos.x(), 0.0, page.width()), std::clamp(pagePos.y(), 0.0, page.height()));
}

QRect HighlighterTool::canvasRect(QPointF from, QPointF to) const
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const int pad = static_cast<int>(m_stroke.penWidth * m_host.zoom() / 2.0) + 2;
    const QRect rect(layout.toCanvas(from, m_pageNum).toPoint(), layout.toCanvas(to, m_pageNum).toPoint());
    return rect.normalized().adjusted(-pad, -pad, pad, pad);
}

void HighlighterTool::press(const ToolEvent &event)
{
    m_host.setCurrentState(CanvasState::HIGHLIGHTING);
    m_drawing = true;
    startAt(event);
}

std::optional<size_t> HighlighterTool::pageUnder(QPointF canvasPos) const
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(canvasPos.y());
    const auto &page = m_host.editor().document().pages.at(pageNum);
    if (QRectF(0.0, 0.0, page.width(), page.height()).contains(layout.toPage(canvasPos, pageNum))) {
        return pageNum;
    }
    return std::nullopt;
}

void HighlighterTool::choosePage(size_t pageNum)
{
    m_pageNum = pageNum;
    m_pageChosen = true;
    const QPixmap &buffer = m_host.renderer().buffers().at(m_pageNum);
    if (m_overlay.size() != buffer.size() || m_overlay.devicePixelRatio() != buffer.devicePixelRatio()) {
        m_overlay = m_host.renderer().emptyOverlay(m_pageNum);
        m_drawn = QRectF();
    }
}

void HighlighterTool::clearDrawn()
{
    if (m_drawn.isEmpty()) {
        return;
    }
    QPainter painter(&m_overlay);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(m_drawn, Qt::transparent); // without antialiasing: every pixel cleared whole
    painter.end();
    m_drawn = QRectF();
}

void HighlighterTool::startAt(const ToolEvent &event)
{
    m_startAtNextMove = false;
    m_pageChosen = false;
    clearDrawn(); // nothing, unless the last stroke was never lifted
    m_previousPos = event.pos;

    const PenStyle style = m_host.penStyle();
    m_stroke = QInkDoc::Stroke();
    m_stroke.color = style.color;
    m_stroke.color.setAlpha(HighlighterAlpha);
    m_stroke.penWidth = style.width * HighlighterWidthFactor;
    m_stroke.pattern = QInkDoc::solidLinePattern;

    if (const auto pageNum = pageUnder(event.pos)) {
        choosePage(*pageNum);
        addPoint(onPage(event.pos));
    }
}

void HighlighterTool::addPoint(QPointF pagePos)
{
    const QPointF previous = m_stroke.points.isEmpty() ? pagePos : m_stroke.points.last();
    m_stroke.points.append(pagePos);
    m_stroke.pressures.append(1.0);

    // Only the region around the new segment changes: there the overlay is cleared and the whole
    // stroke drawn again, clipped to it.
    const QRect changed = canvasRect(previous, pagePos);
    const qreal zoom = m_host.zoom();
    const QPointF pageTopLeft = m_host.pageLayout().toCanvas(QPointF(0.0, 0.0), m_pageNum);
    // The region in whole pixels of the overlay: at a display scale such as 125% a logical pixel's
    // edge falls inside a device pixel, which would be cleared only in part and then drawn over,
    // darker at every region's edge.
    const qreal dpr = m_overlay.devicePixelRatio();
    const QRectF logical = QRectF(changed).translated(-pageTopLeft);
    const QRect device = QRectF(logical.topLeft() * dpr, logical.size() * dpr).toAlignedRect();
    const QRectF region(QPointF(device.topLeft()) / dpr, QSizeF(device.size()) / dpr);
    m_drawn |= region;
    QPainter painter(&m_overlay);
    painter.setClipRect(region);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(region, Qt::transparent); // without antialiasing: every pixel cleared whole
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setRenderHints(PageRenderer::RenderHints);
    if (m_stroke.points.size() == 1) {
        m_stroke.paint(painter, zoom); // a dot
    } else {
        paintNear(painter, region);
    }
    painter.end();

    m_host.updateCanvas(changed);
}

void HighlighterTool::paintNear(QPainter &painter, const QRectF &region) const
{
    // As Stroke::paint draws a see-through stroke of one width. Where segments are left out the path
    // breaks, and the round caps there are the round joins it would have had.
    const qreal zoom = m_host.zoom();
    const qreal halfWidth = m_stroke.penWidth * zoom / 2.0;
    QPainterPath path;
    bool joined = false;
    for (qsizetype i = 1; i < m_stroke.points.size(); ++i) {
        const QPointF from = zoom * m_stroke.points.at(i - 1);
        const QPointF to = zoom * m_stroke.points.at(i);
        if (!QRectF(from, to).normalized().adjusted(-halfWidth, -halfWidth, halfWidth, halfWidth).intersects(region)) {
            joined = false;
            continue;
        }
        if (!joined) {
            path.moveTo(from);
            joined = true;
        }
        path.lineTo(to);
    }
    painter.strokePath(path, QPen(m_stroke.color, m_stroke.penWidth * zoom, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
}

void HighlighterTool::move(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    if (m_startAtNextMove) {
        startAt(event);
        return;
    }
    if (!m_pageChosen) {
        const auto pageNum = pageUnder(event.pos);
        if (!pageNum) {
            m_previousPos = event.pos;
            return;
        }
        // It starts where the pen came onto the page: its previous position, moved onto it.
        choosePage(*pageNum);
        addPoint(onPage(m_previousPos));
    }
    m_previousPos = event.pos;
    const QPointF pagePos = onPage(event.pos);
    if (pagePos != m_stroke.points.last()) {
        addPoint(pagePos);
    }
}

void HighlighterTool::release(const ToolEvent &event)
{
    if (!m_drawing) {
        return;
    }
    // After a zoom the pen has drawn nothing yet: lifting it adds no dot.
    if (!m_startAtNextMove) {
        move(event);
        if (m_pageChosen) {
            commitStroke();
        }
    }
    m_drawing = false;
    m_startAtNextMove = false;
    clearDrawn();
    // Back to idle, the canvas draws the region the stroke made dirty from the document.
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
}

void HighlighterTool::aboutToZoom()
{
    if (!m_drawing || m_startAtNextMove) {
        return;
    }
    // The overlay is drawn at the old zoom: the stroke so far goes into the document, from which the
    // zoom draws the pages again. The pen is then over another point of the page.
    if (m_pageChosen) {
        commitStroke();
    }
    // The overlay is of the old zoom's size: the next stroke gets a new one.
    m_overlay = QPixmap();
    m_drawn = QRectF();
    m_startAtNextMove = true;
}

void HighlighterTool::commitStroke()
{
    m_host.editor().undoStack().push(new AddElementCommand(&m_host.editor(), m_pageNum, m_stroke.clone()));
}

void HighlighterTool::paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const
{
    if (m_drawing && !m_startAtNextMove && m_pageChosen && pageNum == m_pageNum) {
        painter.drawPixmap(target, m_overlay, source);
    }
}
