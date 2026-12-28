// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/rulercontroller.h"
#include "app/canvas/rulerlayer.h"
#include "app/canvas/widget.h"

#include <QTouchEvent>
#include <QTransform>

#include <algorithm>

RulerController::RulerController(Widget &canvas)
    : m_canvas(canvas)
{
}

void RulerController::show(QPointF centre)
{
    const QInkDoc::PageLayout layout = m_canvas.pageLayout();
    const size_t pageNum = layout.pageAt(centre.y());
    m_place = Place{pageNum, layout.toPage(centre, pageNum), 0.0};
    placeLayer();
}

void RulerController::putAway()
{
    m_grab.reset();
    m_place.reset();
    placeLayer();
}

const std::optional<RulerController::Place> &RulerController::place() const
{
    return m_place;
}

void RulerController::setPlace(const Place &place)
{
    if (!m_place) {
        return;
    }
    m_place = place;
    m_place->pageNum = std::min(place.pageNum, m_canvas.editor().document().pages.size() - 1);
    placeLayer();
}

Ruler RulerController::ruler() const
{
    Ruler shown;
    if (m_place) {
        shown.centre = m_canvas.pageLayout().toCanvas(m_place->pagePos, m_place->pageNum);
        shown.angle = m_place->angle;
    }
    shown.pixelsPerMm = m_canvas.zoom() * 72.0 / 25.4; // the page's millimetres: 72 points an inch
    return shown;
}

QRect RulerController::rect() const
{
    if (!m_place) {
        return QRect();
    }
    return ruler().outline().boundingRect().toAlignedRect().adjusted(-3, -3, 3, 3);
}

void RulerController::makeLayer()
{
    m_layer = new RulerLayer(&m_canvas);
}

void RulerController::deleteLayer()
{
    delete m_layer;
}

void RulerController::placeLayer()
{
    if (m_layer && !m_layerHeld) {
        m_layer->place();
    }
}

QScopedValueRollback<bool> RulerController::holdLayer()
{
    return QScopedValueRollback<bool>(m_layerHeld, true);
}

void RulerController::pageInserted(size_t pageNum)
{
    if (m_place && pageNum <= m_place->pageNum) {
        ++m_place->pageNum;
        // A finger dragging it goes on from its page.
        if (m_grab) {
            m_grab->start.pageNum = m_place->pageNum;
        }
    }
}

void RulerController::pageRemoved(size_t pageNum)
{
    if (!m_place) {
        return;
    }
    if (pageNum < m_place->pageNum) {
        --m_place->pageNum;
    }
    // Its own page gone, it lies on the page that took its place, or the last one.
    m_place->pageNum = std::min(m_place->pageNum, m_canvas.editor().document().pages.size() - 1);
    if (m_grab) {
        m_grab->start.pageNum = m_place->pageNum;
    }
    placeLayer();
}

void RulerController::pageMoved(size_t from, size_t to)
{
    if (!m_place) {
        return;
    }
    size_t &page = m_place->pageNum;
    if (page == from) {
        page = to;
    } else if (from < page && page <= to) {
        --page;
    } else if (to <= page && page < from) {
        ++page;
    }
    if (m_grab) {
        m_grab->start.pageNum = page;
    }
    placeLayer();
}

void RulerController::grab(const QTouchEvent &touch)
{
    m_grab.reset();
    if (m_place && ruler().contains(m_canvas.fromGlobal(touch.points().at(0).globalPosition()))) {
        m_grab = Grab{*m_place, {}, {}};
        this->touch(touch);
    }
}

bool RulerController::isGrabbed() const
{
    return m_grab.has_value();
}

void RulerController::letGo()
{
    m_grab.reset();
}

void RulerController::touch(const QTouchEvent &touch)
{
    QHash<int, QPointF> fingers;
    for (const QEventPoint &point : touch.points()) {
        if (point.state() == QEventPoint::Released) {
            m_grab->latest.remove(point.id());
            continue;
        }
        if (point.state() != QEventPoint::Stationary || !m_grab->latest.contains(point.id())) {
            m_grab->latest.insert(point.id(), point.globalPosition());
        }
        fingers.insert(point.id(), m_grab->latest.value(point.id()));
    }
    // Other fingers than at the grab: the ruler goes on from where it is, with these.
    QList<int> ids = fingers.keys();
    QList<int> grabbed = m_grab->fingers.keys();
    std::sort(ids.begin(), ids.end());
    std::sort(grabbed.begin(), grabbed.end());
    if (ids != grabbed) {
        m_grab->start = *m_place;
        m_grab->fingers = fingers;
        return;
    }
    const Place &start = m_grab->start;
    Place place = start;
    if (ids.size() == 1) {
        place.pagePos = start.pagePos + (fingers.value(ids[0]) - m_grab->fingers.value(ids[0])) / m_canvas.zoom();
    } else if (ids.size() == 2) {
        const QPointF from0 = m_canvas.fromGlobal(m_grab->fingers.value(ids[0]));
        const QPointF from1 = m_canvas.fromGlobal(m_grab->fingers.value(ids[1]));
        const QPointF to0 = m_canvas.fromGlobal(fingers.value(ids[0]));
        const QPointF to1 = m_canvas.fromGlobal(fingers.value(ids[1]));
        // How far the line between the fingers turned, clockwise on the screen: QLineF counts its
        // angles the other way round, so this is the angle from the line now to the line then.
        const qreal turn = QLineF(to0, to1).angleTo(QLineF(from0, from1));
        place.angle = Ruler::snappedAngle(start.angle + (turn > 180.0 ? turn - 360.0 : turn));
        // The centre turns about the point between the fingers, and moves with it.
        const QInkDoc::PageLayout layout = m_canvas.pageLayout();
        const QPointF fromMiddle = (from0 + from1) / 2.0;
        const QPointF toMiddle = (to0 + to1) / 2.0;
        const QPointF fromCentre = layout.toCanvas(start.pagePos, start.pageNum);
        const QPointF toCentre = toMiddle + QTransform().rotate(place.angle - start.angle).map(fromCentre - fromMiddle);
        place.pagePos = layout.toPage(toCentre, start.pageNum);
    } else {
        return; // three fingers or more: the ruler stays
    }
    setPlace(place);
}

void RulerController::takeEdge(QPointF pos)
{
    if (!m_place) {
        return;
    }
    if (const std::optional<QLineF> edge = ruler().edgeNear(pos, SnapDistance)) {
        const QInkDoc::PageLayout layout = m_canvas.pageLayout();
        const size_t pageNum = m_place->pageNum;
        m_edge = Edge{pageNum, QLineF(layout.toPage(edge->p1(), pageNum), layout.toPage(edge->p2(), pageNum))};
    }
}

void RulerController::leaveEdge()
{
    m_edge.reset();
}

ToolEvent RulerController::onEdge(const ToolEvent &event) const
{
    if (!m_edge) {
        return event;
    }
    const QInkDoc::PageLayout layout = m_canvas.pageLayout();
    ToolEvent onEdge = event;
    onEdge.pos = layout.toCanvas(Ruler::onEdge(m_edge->line, layout.toPage(event.pos, m_edge->pageNum)), m_edge->pageNum);
    return onEdge;
}
