// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/selecttool.h"
#include "core/editing/commands.h"
#include "core/geometry.h"

#include <QLineF>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <memory>

SelectTool::SelectTool(ToolHost &host, Shape shape)
    : m_host(host)
    , m_shape(shape)
{
}

void SelectTool::press(const ToolEvent &event)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(event.pos.y());
    const QPointF pagePos = layout.toPage(event.pos, pageNum);
    const auto &page = m_host.editor().document().pages[pageNum];

    QInkDoc::Selection newSelection;
    newSelection.setPageNum(pageNum);
    newSelection.setWidth(page.width());
    newSelection.setHeight(page.height());
    newSelection.appendToSelectionPolygon(pagePos);
    // One still shown would lose its elements.
    m_host.editor().releaseSelection();
    m_host.editor().selection() = newSelection;

    m_start = pagePos;
    m_pageNum = pageNum;
    m_selecting = true;
    m_host.setCurrentState(CanvasState::SELECTING);
}

void SelectTool::move(const ToolEvent &event)
{
    if (!m_selecting) {
        return;
    }
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const QPointF pagePos = layout.toPage(event.pos, m_pageNum);
    const QPointF firstPagePos = m_start;
    QInkDoc::Selection &selection = m_host.editor().selection();

    if (m_shape == Shape::Lasso) {
        selection.appendToSelectionPolygon(pagePos);
    } else {
        // Clockwise when dragged to the left (selecting what it touches), counterclockwise when
        // dragged to the right (only what lies wholly inside), whether dragged up or down.
        QPolygonF selectionPolygon;
        if ((pagePos.x() > firstPagePos.x() && pagePos.y() > firstPagePos.y()) || (pagePos.x() < firstPagePos.x() && pagePos.y() > firstPagePos.y())) {
            selectionPolygon.append(QPointF(firstPagePos.x(), firstPagePos.y()));
            selectionPolygon.append(QPointF(firstPagePos.x(), pagePos.y()));
            selectionPolygon.append(QPointF(pagePos.x(), pagePos.y()));
            selectionPolygon.append(QPointF(pagePos.x(), firstPagePos.y()));
        } else {
            selectionPolygon.append(QPointF(firstPagePos.x(), firstPagePos.y()));
            selectionPolygon.append(QPointF(pagePos.x(), firstPagePos.y()));
            selectionPolygon.append(QPointF(pagePos.x(), pagePos.y()));
            selectionPolygon.append(QPointF(firstPagePos.x(), pagePos.y()));
        }
        selection.setSelectionPolygon(selectionPolygon);
    }

    m_host.updateCanvas();
    m_host.setStatusText(QInk::polygonIsClockwise(selection.selectionPolygon()) ? "selecting all intersecting strokes" : "selecting all contained strokes");
}

void SelectTool::release(const ToolEvent &event)
{
    if (!m_selecting) {
        return;
    }
    m_selecting = false;
    QInkDoc::Editor &editor = m_host.editor();
    const QInkDoc::PageLayout layout = m_host.pageLayout();

    // A tap selects what is under a small square around it. A pen's tremor adds points to the
    // polygon: how far it reaches tells a tap, not how many it has.
    const QRectF reach = editor.selection().selectionPolygon().boundingRect();
    if (std::max(reach.width(), reach.height()) * m_host.zoom() < TapDistance) {
        const double s = 10.0;
        QPolygonF selectionPolygon;
        selectionPolygon.append(layout.toPage(event.pos + QPointF(-s, -s), m_pageNum));
        selectionPolygon.append(layout.toPage(event.pos + QPointF(s, -s), m_pageNum));
        selectionPolygon.append(layout.toPage(event.pos + QPointF(s, s), m_pageNum));
        selectionPolygon.append(layout.toPage(event.pos + QPointF(-s, s), m_pageNum));
        editor.selection().setSelectionPolygon(selectionPolygon);
    }

    // The page is searched once, by the command.
    auto command = std::make_unique<CreateSelectionCommand>(&editor, m_pageNum, editor.selection());
    if (!command->selectsNothing()) {
        // Shows the selection, which makes the canvas's state SELECTED.
        editor.undoStack().push(command.release());
        m_host.updateCanvas();
    } else {
        m_host.setCurrentState(CanvasState::IDLE);
    }
    m_host.setStatusText(QString());
}

void SelectTool::cancel(const ToolEvent &event)
{
    Q_UNUSED(event)
    m_selecting = false;
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.updateCanvas();
    m_host.setStatusText(QString());
}

SelectionTransformTool::SelectionTransformTool(ToolHost &host)
    : m_host(host)
{
}

QInkDoc::Selection::GrabZone SelectionTransformTool::grabZoneAt(QPointF mousePos) const
{
    // Where it is seen: on its own page and past that page's edges, not at the same place of the
    // page under the pen.
    QInkDoc::Selection &selection = m_host.editor().selection();
    return selection.grabZone(m_host.pageLayout().toPage(mousePos, selection.pageNum()), m_host.zoom());
}

QPointF SelectionTransformTool::snapped(QPointF pagePos) const
{
    return m_host.snappingToGrid() ? m_host.pagePosToGrid(pagePos) : pagePos;
}

void SelectionTransformTool::press(const ToolEvent &event)
{
    using GrabZone = QInkDoc::Selection::GrabZone;
    const GrabZone grabZone = grabZoneAt(event.pos);
    if (grabZone == GrabZone::None) {
        return;
    }
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    m_before = m_host.editor().selection();

    if (grabZone == GrabZone::Move) {
        m_transform = Transform::Move;
        m_startPageNum = m_host.editor().selection().pageNum();
        m_previousPagePos = snapped(layout.toPage(event.pos, m_startPageNum));
        m_pressPagePos = m_previousPagePos;
        m_startBox = m_host.editor().selection().boundingRect();
        m_startedAtDropArea = m_host.touchesDropArea(seenAt(event.pos));
        m_out = false;
        m_host.setCurrentState(CanvasState::MOVING_SELECTION);
        return;
    }

    m_previousPagePos = layout.toPage(event.pos, m_host.editor().selection().pageNum());
    if (grabZone == GrabZone::Rotate) {
        m_transform = Transform::Rotate;
        m_angle = 0.0;
        m_host.setCurrentState(CanvasState::ROTATING_SELECTION);
    } else {
        m_transform = Transform::Resize;
        m_grabZone = grabZone;
        m_host.setCurrentState(CanvasState::RESIZING_SELECTION);
    }
}

void SelectionTransformTool::move(const ToolEvent &event)
{
    switch (m_transform) {
    case Transform::None:
        break;
    case Transform::Move:
        moveTo(event.pos);
        break;
    case Transform::Rotate:
        rotateTo(event.pos);
        break;
    case Transform::Resize:
        resizeTo(event.pos);
        break;
    }
}

void SelectionTransformTool::release(const ToolEvent &event)
{
    QInkDoc::Selection &selection = m_host.editor().selection();
    switch (m_transform) {
    case Transform::None:
        return;
    case Transform::Move:
        if (m_out) {
            m_out = false;
            m_host.dragSelectionOut(ToolHost::DragOut::Dropped, event.pos, seenAt(event.pos));
        } else if (commitShown()) {
            m_host.editor().keepSelectionOnPage();
        }
        break;
    case Transform::Rotate: {
        rotateTo(event.pos);
        // The rotation shown so far becomes one transform of the elements.
        const QPointF center = selection.boundingRect().center();
        QTransform transform;
        transform.translate(center.x(), center.y());
        transform.rotate(m_angle);
        transform.translate(-center.x(), -center.y());
        selection.setAngle(0.0);
        if (!transform.isIdentity()) {
            m_host.editor().undoStack().push(new TransformSelectionCommand(&m_host.editor(), selection.pageNum(), transform));
            selection.finalize();
            m_host.editor().keepSelectionOnPage();
            drawSelection();
        }
        m_transform = Transform::None;
        m_before = QInkDoc::Selection();
        m_host.setCurrentState(CanvasState::SELECTED);
        m_host.setStatusText(QString());
        return;
    }
    case Transform::Resize:
        resizeTo(event.pos);
        if (commitShown()) {
            selection.finalize();
            m_host.editor().keepSelectionOnPage();
            drawSelection();
        }
        break;
    }
    m_transform = Transform::None;
    m_before = QInkDoc::Selection();
    m_host.setCurrentState(CanvasState::SELECTED);
}

void SelectionTransformTool::cancel(const ToolEvent &event)
{
    if (m_transform == Transform::Move && m_out) {
        m_out = false;
        m_transform = Transform::None;
        m_before = QInkDoc::Selection();
        m_host.dragSelectionOut(ToolHost::DragOut::Cancelled, event.pos, seenAt(event.pos));
        m_host.setCurrentState(CanvasState::SELECTED);
        return;
    }
    if (m_transform == Transform::None) {
        return;
    }
    // As it was: a pen held still moves a little all the same.
    putBack();
    m_transform = Transform::None;
    m_before = QInkDoc::Selection();
    m_host.setCurrentState(CanvasState::SELECTED);
    m_host.updateCanvas();
    m_host.setStatusText(QString());
}

void SelectionTransformTool::putBack()
{
    m_host.editor().selection() = m_before;
}

bool SelectionTransformTool::commitShown()
{
    QInkDoc::Editor &editor = m_host.editor();
    const QTransform transform = editor.selection().pendingTransform();
    const size_t pageNum = editor.selection().pageNum();
    editor.selection() = m_before;
    if (transform.isIdentity() && pageNum == m_before.pageNum()) {
        return false; // moved and moved back: nothing to undo
    }
    editor.undoStack().push(new TransformSelectionCommand(&editor, pageNum, transform));
    return true;
}

void SelectionTransformTool::drawSelection()
{
    const PageRenderer::Settings settings = m_host.renderSettings();
    m_host.editor().selection().updateBuffer(settings.zoom, settings.devicePixelRatio);
}

QRectF SelectionTransformTool::seenAt(QPointF mousePos) const
{
    // Moved as moveTo moves it: by the snapped travel, from page to page; worked out at the zoom of
    // now, which a pinch may have changed since the pen went down.
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(mousePos.y());
    const QPointF pen = layout.toCanvas(snapped(layout.toPage(mousePos, pageNum)), pageNum);
    const QPointF travel = pen - layout.toCanvas(m_pressPagePos, m_startPageNum);
    const QRectF start(layout.toCanvas(m_startBox.topLeft(), m_startPageNum), layout.toCanvas(m_startBox.bottomRight(), m_startPageNum));
    return start.translated(travel);
}

void SelectionTransformTool::moveTo(QPointF mousePos)
{
    // Out of the view, or seen reaching the side panel, the selection is dragged over the window,
    // from where it was.
    const QRectF seen = seenAt(mousePos);
    if (!m_host.isInView(mousePos) || (!m_startedAtDropArea && m_host.touchesDropArea(seen))) {
        if (!m_out) {
            putBack();
            m_out = true;
        }
        m_host.dragSelectionOut(ToolHost::DragOut::Moved, mousePos, seen);
        return;
    }
    if (m_out) {
        // Back in the view: moved by how far the pen went since it went down.
        m_out = false;
        m_host.dragSelectionOut(ToolHost::DragOut::Cancelled, mousePos, seen);
        m_previousPagePos = m_pressPagePos;
    }
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(mousePos.y());
    const QPointF pagePos = snapped(layout.toPage(mousePos, pageNum));
    const QPointF delta = pagePos - m_previousPagePos;

    QTransform transform;
    transform.translate(delta.x(), delta.y());
    // Shown so until the pen is lifted, when it is done to the elements.
    m_host.editor().selection().transformShown(transform, pageNum);

    m_previousPagePos = pagePos;
}

void SelectionTransformTool::rotateTo(QPointF mousePos)
{
    QInkDoc::Selection &selection = m_host.editor().selection();
    const QPointF pagePos = m_host.pageLayout().toPage(mousePos, selection.pageNum());
    const QPointF center = selection.boundingRect().center();

    m_angle = QLineF(center, pagePos).angleTo(QLineF(center, m_previousPagePos));
    if (m_host.snappingToGrid()) {
        m_angle = floor(m_angle / 5.0) * 5.0;
    }
    selection.setAngle(m_angle);
    m_host.setStatusText(QString("%1°").arg(m_angle > 180.0 ? 360.0 - m_angle : -m_angle));
}

void SelectionTransformTool::resizeTo(QPointF mousePos)
{
    QInkDoc::Selection &selection = m_host.editor().selection();
    size_t pageNum = selection.pageNum();
    QPointF pagePos = m_host.pageLayout().toPage(mousePos, pageNum);
    // The selection is stretched along the sides of its box, which may be turned: the stretch is
    // worked out in the box's frame.
    const QTransform toBox = QTransform().rotate(-selection.boxAngle());
    const QRectF box = selection.boxRect();
    QPointF delta = toBox.map(pagePos) - toBox.map(m_previousPagePos);

    QTransform transform;

    qreal moveX = box.x();
    qreal moveY = box.y();

    qreal sx = 0.0;
    qreal sy = 0.0;

    qreal moveBackX = 0.0;
    qreal moveBackY = 0.0;

    using GrabZone = QInkDoc::Selection::GrabZone;
    if (m_grabZone == GrabZone::Top) {
        sx = 1.0;
        sy = (box.height() - delta.y()) / box.height();
        moveBackX = -moveX;
        moveBackY = -moveY + delta.y() / sy;
    } else if (m_grabZone == GrabZone::Bottom) {
        sx = 1.0;
        sy = (box.height() + delta.y()) / box.height();
        moveBackX = -moveX;
        moveBackY = -moveY;
    } else if (m_grabZone == GrabZone::Left) {
        sx = (box.width() - delta.x()) / box.width();
        sy = 1.0;
        moveBackX = -moveX + delta.x() / sx;
        moveBackY = -moveY;
    } else if (m_grabZone == GrabZone::Right) {
        sx = (box.width() + delta.x()) / box.width();
        sy = 1.0;
        moveBackX = -moveX;
        moveBackY = -moveY;
    } else if (m_grabZone == GrabZone::TopLeft) {
        sx = (box.width() - delta.x()) / box.width();
        sy = (box.height() - delta.y()) / box.height();
        moveBackX = -moveX + delta.x() / sx;
        moveBackY = -moveY + delta.y() / sy;
    } else if (m_grabZone == GrabZone::TopRight) {
        sx = (box.width() + delta.x()) / box.width();
        sy = (box.height() - delta.y()) / box.height();
        moveBackX = -moveX;
        moveBackY = -moveY + delta.y() / sy;
    } else if (m_grabZone == GrabZone::BottomLeft) {
        sx = (box.width() - delta.x()) / box.width();
        sy = (box.height() + delta.y()) / box.height();
        moveBackX = -moveX + delta.x() / sx;
        moveBackY = -moveY;
    } else if (m_grabZone == GrabZone::BottomRight) {
        sx = (box.width() + delta.x()) / box.width();
        sy = (box.height() + delta.y()) / box.height();
        moveBackX = -moveX;
        moveBackY = -moveY;
    }

    if (sx <= 0.01) {
        sx = 1.0;
        moveX = 0.0;
        moveBackX = 0.0;
    }

    if (sy <= 0.01) {
        sy = 1.0;
        moveY = 0.0;
        moveBackY = 0.0;
    }

    transform.translate(moveX, moveY);
    transform.scale(sx, sy);
    transform.translate(moveBackX, moveBackY);
    transform = toBox * transform * toBox.inverted();

    selection.transformShown(transform, pageNum);

    m_previousPagePos = pagePos;
}
