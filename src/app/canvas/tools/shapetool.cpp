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

std::optional<Shape> shapeOf(Tool tool)
{
    switch (tool) {
    case Tool::LINE:
        return Shape::Line;
    case Tool::ARROW:
        return Shape::Arrow;
    case Tool::DOUBLE_ARROW:
        return Shape::DoubleArrow;
    case Tool::RECT:
        return Shape::Rectangle;
    case Tool::SQUARE:
        return Shape::Square;
    case Tool::ELLIPSE:
        return Shape::Ellipse;
    case Tool::CIRCLE:
        return Shape::Circle;
    case Tool::TRIANGLE:
        return Shape::Triangle;
    case Tool::RIGHT_TRIANGLE:
        return Shape::RightTriangle;
    case Tool::POLYGON:
        return Shape::Polygon;
    case Tool::AXES:
        return Shape::Axes;
    case Tool::PEN:
    case Tool::HIGHLIGHTER:
    case Tool::TEXT:
    case Tool::ERASER:
    case Tool::STROKE_ERASER:
    case Tool::SELECT:
    case Tool::RECT_SELECT:
    case Tool::HAND:
        return std::nullopt;
    }
    return std::nullopt;
}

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

namespace
{

// How near the first corner, in logical pixels, a tap closes a polygon.
constexpr qreal CloseDistance = 12.0;

}

void ShapeTool::press(const ToolEvent &event)
{
    if (m_shape == Shape::Polygon) {
        pressCorner(event);
        return;
    }
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    m_pageNum = layout.pageAt(event.pos.y());
    m_host.paintingOn(m_pageNum);
    m_pressed = layout.toPage(event.pos, m_pageNum);
    m_start = limitToPage(snapped(m_pressed));
    m_end = m_start;

    const PenStyle style = m_host.penStyle();
    m_stroke = QInkDoc::Stroke();
    m_stroke.pattern = style.pattern;
    m_stroke.penWidth = style.width;
    m_stroke.color = style.color;
    m_stroke.fill = hasInside(m_shape) ? style.fill : -1;

    m_host.setCurrentState(CanvasState::SHAPING);

    m_host.overlay().fit(m_host.renderer(), m_pageNum);
    m_host.overlay().clearDrawn(); // nothing, unless the last shape was never let go
    m_shown.clear();
    m_drawing = true;
}

bool ShapeTool::usesOverlay() const
{
    // A polygon kept between gestures is painted over its page as it is: the overlay is the page's
    // in the middle of the view, and drawn again at each zoom.
    return m_shape != Shape::Polygon;
}

void ShapeTool::pressCorner(const ToolEvent &event)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(event.pos.y());
    m_cornerAdded = false;
    m_polygonClosed = false;
    if (!m_corners.isEmpty() && pageNum != m_pageNum) {
        endPolygon(false); // a polygon stays on its page
    }
    if (m_corners.isEmpty()) {
        m_pageNum = pageNum;
        m_host.paintingOn(m_pageNum);
        const PenStyle style = m_host.penStyle();
        m_stroke = QInkDoc::Stroke();
        m_stroke.pattern = style.pattern;
        m_stroke.penWidth = style.width;
        m_stroke.color = style.color;
        m_stroke.fill = style.fill; // once it is closed
    } else if (QLineF(layout.toCanvas(m_corners.first(), m_pageNum), event.pos).length() < CloseDistance) {
        // At the first corner: three corners or more close the polygon; fewer would only draw back
        // over the same line.
        if (m_corners.size() >= 3) {
            endPolygon(true);
            m_polygonClosed = true;
        }
        return;
    }
    const QPointF corner = limitToPage(snapped(layout.toPage(event.pos, m_pageNum)));
    if (!m_corners.isEmpty() && QLineF(m_corners.last(), corner).length() * m_host.zoom() < TapDistance) {
        return; // the last corner tapped twice
    }
    m_corners.append(corner);
    m_cornerAdded = true;
    m_drawing = true;
    m_host.setCurrentState(CanvasState::SHAPING);
    showPolygon();
}

void ShapeTool::endPolygon(bool closed)
{
    if (m_corners.size() >= 2) {
        QInkDoc::Stroke stroke = m_stroke;
        stroke.points = m_corners;
        if (closed) {
            stroke.points.append(m_corners.first());
        } else {
            stroke.fill = -1;
        }
        stroke.pressures = QVector<qreal>(stroke.points.size(), 1.0);
        m_host.editor().undoStack().push(new AddElementCommand(&m_host.editor(), m_pageNum, stroke.clone()));
        m_host.renderer().paintStroke(m_pageNum, stroke);
    }
    m_corners.clear();
    showPolygon();
}

void ShapeTool::showPolygon()
{
    QRect shown;
    if (!m_corners.isEmpty()) {
        const qreal zoom = m_host.zoom();
        const qreal pad = m_stroke.penWidth * zoom + 2.0;
        const QPointF pageTopLeft = m_host.pageLayout().toCanvas(QPointF(0.0, 0.0), m_pageNum);
        const QRectF corners(zoom * m_corners.boundingRect().topLeft() + pageTopLeft, zoom * m_corners.boundingRect().size());
        shown = corners.adjusted(-pad, -pad, pad, pad).toAlignedRect();
    }
    m_host.updateCanvas(m_polygonShown.united(shown));
    m_polygonShown = shown;
}

void ShapeTool::leave()
{
    if (m_shape == Shape::Polygon) {
        endPolygon(false);
    }
}

void ShapeTool::updateStroke(QPointF mousePos, bool keepProportions)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    // The shape starts where the pen went down, on its page.
    const QPointF start = m_start;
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
    case Shape::Square:
    case Shape::Rectangle:
    case Shape::Ellipse:
        if (m_shape == Shape::Square || keepProportions) {
            // A square as large as the drag's longer side, and as the page has room for in the
            // drag's direction: it stays square at the page edge, and a circle round.
            const QRectF page = pageRect();
            const QPointF d = end - start;
            const qreal roomX = d.x() < 0 ? start.x() - page.left() : page.right() - start.x();
            const qreal roomY = d.y() < 0 ? start.y() - page.top() : page.bottom() - start.y();
            const qreal side = std::min({std::max(std::abs(d.x()), std::abs(d.y())), roomX, roomY});
            end = start + QPointF(d.x() < 0 ? -side : side, d.y() < 0 ? -side : side);
            break;
        }
        end = limitToPage(end);
        break;
    default:
        // Its corners stop at the page edge.
        end = limitToPage(end);
        break;
    }

    m_end = end;
    // The shape stays whole on its page.
    m_stroke.points = shapePoints(m_shape, start, end, m_stroke.penWidth, keepProportions);
    for (QPointF &point : m_stroke.points) {
        point = limitToPage(point);
    }
    m_stroke.pressures = QVector<qreal>(m_stroke.points.size(), 1.0);
}

bool ShapeTool::isTap(QPointF mousePos) const
{
    const qreal moved = QLineF(m_host.pageLayout().toCanvas(m_pressed, m_pageNum), mousePos).length();
    return std::min(moved, QLineF(m_start, m_end).length() * m_host.zoom()) < TapDistance;
}

void ShapeTool::paintOverlay()
{
    ToolOverlay &overlay = m_host.overlay();
    // A zoom meanwhile makes the canvas fit it to the page in the middle of the view.
    overlay.fit(m_host.renderer(), m_pageNum);
    overlay.clearDrawn(); // the outline it had

    // On the overlay at the picture's zoom; on the canvas at the canvas's.
    const qreal zoom = m_host.paintZoom(m_pageNum);
    const qreal toCanvas = m_host.zoom() / zoom;
    const QList<QRectF> cover = outlineCover(zoom);
    for (const QRectF &rect : cover) {
        overlay.markDrawn(rect);
    }
    QPainter painter(&overlay.pixmap());
    painter.setRenderHints(PageRenderer::RenderHints);
    m_stroke.paint(painter, zoom);
    painter.end();

    // Repainted: where the outline was, and where it is.
    const QPointF pageTopLeft = m_host.pageLayout().toCanvas(QPointF(0.0, 0.0), m_pageNum);
    for (const QRect &rect : std::as_const(m_shown)) {
        m_host.updateCanvas(rect);
    }
    m_shown.clear();
    for (const QRectF &rect : cover) {
        m_shown.append(QRectF(rect.topLeft() * toCanvas, rect.size() * toCanvas).translated(pageTopLeft).toAlignedRect());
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

    // A filled shape covers its inside too.
    if (m_stroke.fill >= 0) {
        return {padded(QRectF(zoom * m_stroke.points.boundingRect().topLeft(), zoom * m_stroke.points.boundingRect().bottomRight()))};
    }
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
    if (!m_drawing || m_shape == Shape::Polygon) {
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
    if (m_shape == Shape::Polygon) {
        m_host.setCurrentState(CanvasState::IDLE); // its corner is where the pen went down
        return;
    }
    updateStroke(event.pos, event.modifiers.testFlag(Qt::ShiftModifier));

    if (!isTap(event.pos)) {
        m_host.editor().undoStack().push(new AddElementCommand(&m_host.editor(), m_pageNum, m_stroke.clone()));
        // Shown at once; its region is drawn again on a worker thread, as for every edit.
        m_host.renderer().paintStroke(m_pageNum, m_stroke);
    }

    m_host.overlay().clearDrawn();
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
}

void ShapeTool::cancel(const ToolEvent &event)
{
    Q_UNUSED(event)
    if (!m_drawing) {
        return;
    }
    m_drawing = false;
    if (m_shape == Shape::Polygon) {
        if (m_cornerAdded) {
            m_corners.removeLast();
            showPolygon();
        }
    } else {
        m_host.overlay().clearDrawn();
    }
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
}

bool ShapeTool::hasActed() const
{
    return m_shape == Shape::Polygon && m_polygonClosed;
}

void ShapeTool::paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const
{
    if (m_shape == Shape::Polygon) {
        if (!m_corners.isEmpty() && pageNum == m_pageNum) {
            // Scaled to the page as it is painted, stretched during zoom steps too.
            QInkDoc::Stroke stroke = m_stroke;
            stroke.points = m_corners;
            stroke.pressures = QVector<qreal>(stroke.points.size(), 1.0);
            stroke.fill = -1; // not closed yet
            painter.save();
            painter.translate(target.topLeft());
            painter.setRenderHints(PageRenderer::RenderHints);
            stroke.paint(painter, target.width() / pageRect().width());
            painter.restore();
        }
        return;
    }
    if (m_drawing && pageNum == m_pageNum) {
        painter.drawPixmap(target, m_host.overlay().pixmap(), source);
    }
}
