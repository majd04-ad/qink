// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/highlightertool.h"
#include "core/editing/commands.h"
#include "core/formats/qinkdoc.h"
#include "core/model/strokeoutline.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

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
    m_host.paintingOn(m_pageNum);
    m_host.overlay().fit(m_host.renderer(), m_pageNum);
}

bool HighlighterTool::usesOverlay() const
{
    return true;
}

void HighlighterTool::startAt(const ToolEvent &event)
{
    m_startAtNextMove = false;
    m_pageChosen = false;
    m_host.overlay().clearDrawn(); // nothing, unless the last stroke was never lifted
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
    // The overlay is of the page's picture, at its zoom, stretched with it if of another.
    const qreal zoom = m_host.paintZoom(m_pageNum);
    const qreal toOverlay = zoom / m_host.zoom();
    const QPointF pageTopLeft = m_host.pageLayout().toCanvas(QPointF(0.0, 0.0), m_pageNum);
    ToolOverlay &overlay = m_host.overlay();
    QPainter painter(&overlay.pixmap());
    const QRectF onPage = QRectF(changed).translated(-pageTopLeft);
    const QRectF region = overlay.clearForPainting(painter, QRectF(onPage.topLeft() * toOverlay, onPage.size() * toOverlay));
    painter.setRenderHints(PageRenderer::RenderHints);
    if (m_stroke.points.size() == 1) {
        m_stroke.paint(painter, zoom); // a dot
    } else {
        paintNear(painter, region);
    }
    painter.end();

    // The region painted is of whole pixels of the overlay: it reaches past the change by up to one.
    const int beyond = static_cast<int>(std::ceil(std::max(1.0, 1.0 / toOverlay)));
    m_host.updateCanvas(changed.adjusted(-beyond, -beyond, beyond, beyond));
}

void HighlighterTool::paintNear(QPainter &painter, const QRectF &region) const
{
    // As Stroke::paint draws the stroke, its outline, of only the segments near the region: each
    // stretch of them outlined as Stroke::paint outlines the whole (what the outline does at a
    // point depends on that point's neighbours alone), all filled at once. Where a stretch ends,
    // its round end lies within the left-out segment's reach, which is away from the region.
    const qreal zoom = m_host.paintZoom(m_pageNum);
    const qreal width = m_stroke.penWidth * zoom;
    const qreal halfWidth = width / 2.0;
    const qreal tolerance = QInkDoc::outlineTolerance(painter);
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    QPolygonF stretch;
    const auto finish = [&]() {
        if (stretch.size() > 1) {
            path.addPath(QInkDoc::strokeOutline(stretch, QVector<qreal>(stretch.size() - 1, width), tolerance));
        }
        stretch.clear();
    };
    for (qsizetype i = 1; i < m_stroke.points.size(); ++i) {
        const QPointF from = zoom * m_stroke.points.at(i - 1);
        const QPointF to = zoom * m_stroke.points.at(i);
        if (!QRectF(from, to).normalized().adjusted(-halfWidth, -halfWidth, halfWidth, halfWidth).intersects(region)) {
            finish();
            continue;
        }
        if (stretch.isEmpty()) {
            stretch.append(from);
        }
        stretch.append(to);
    }
    finish();
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_stroke.color);
    painter.drawPath(path);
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
    m_host.overlay().clearDrawn();
    // Back to idle, the canvas draws the region the stroke made dirty from the document.
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
}

void HighlighterTool::cancel(const ToolEvent &event)
{
    Q_UNUSED(event)
    if (!m_drawing) {
        return;
    }
    // The stroke is only on the overlay.
    m_drawing = false;
    m_startAtNextMove = false;
    m_host.overlay().clearDrawn();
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
    // The canvas fits the overlay to the new zoom.
    m_host.overlay().clearDrawn();
    m_startAtNextMove = true;
}

void HighlighterTool::commitStroke()
{
    m_stroke.finalize(dotSize(m_host.zoom())); // as the pen's: too short to see, it is a dot
    m_host.editor().undoStack().push(new AddElementCommand(&m_host.editor(), m_pageNum, m_stroke.clone()));
    // On the page at once, as the overlay is cleared: its region is drawn again on a worker thread.
    m_host.renderer().paintStroke(m_pageNum, m_stroke, false);
}

void HighlighterTool::paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const
{
    if (m_drawing && !m_startAtNextMove && m_pageChosen && pageNum == m_pageNum) {
        painter.drawPixmap(target, m_host.overlay().pixmap(), source);
    }
}
