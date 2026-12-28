// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RULERCONTROLLER_H
#define RULERCONTROLLER_H

#include "app/canvas/ruler.h"
#include "app/canvas/tools/canvastool.h"

#include <QHash>
#include <QLineF>
#include <QPointF>
#include <QPointer>
#include <QRect>
#include <QScopedValueRollback>

#include <optional>

class QTouchEvent;
class RulerLayer;
class Widget;

// The canvas's ruler: where it lies on the pages, the fingers that move and turn it, and the edge a
// stroke is drawn along. Who gets a touch or a pen event is the canvas's to say.
class RulerController
{
public:
    // Where the ruler lies: on a page, its centre over a page point, turned by an angle (degrees,
    // clockwise on the screen).
    struct Place {
        size_t pageNum = 0;
        QPointF pagePos;
        qreal angle = 0.0;
    };

    explicit RulerController(Widget &canvas);

    // Shows the ruler level, its centre at a canvas position, or puts it away.
    void show(QPointF centre);
    void putAway();
    const std::optional<Place> &place() const;
    // Puts the ruler shown elsewhere.
    void setPlace(const Place &place);
    // The ruler as it lies on the canvas now; only while it is shown.
    Ruler ruler() const;
    // The canvas pixels the ruler covers, which reach past the canvas where it lies across the
    // edge of the pages; empty while it is put away.
    QRect rect() const;

    // Where the ruler shows, over the view: made once the canvas is in the view, so that it lies on
    // top, and deleted before the canvas, which it paints from.
    void makeLayer();
    void deleteLayer();
    // Places the ruler's layer over where the ruler lies now, unless it is held.
    void placeLayer();
    // While a zoom step resizes the canvas and scrolls the view, the ruler waits to be placed
    // once, after both: as long as what this returns lives.
    [[nodiscard]] QScopedValueRollback<bool> holdLayer();

    // Pages inserted or removed: the ruler stays on the page it lies on, or the last one.
    void pageInserted(size_t pageNum);
    void pageRemoved(size_t pageNum);
    void pageMoved(size_t from, size_t to);

    // A touch whose first finger lands on the ruler is the ruler's whole touch: grabs it if this one is.
    void grab(const QTouchEvent &touch);
    bool isGrabbed() const;
    void letGo();
    // Moves or turns the ruler by the fingers of a touch that is the ruler's.
    void touch(const QTouchEvent &touch);

    // The pen or highlighter goes down at a canvas position: near a long edge of the ruler it draws
    // along it, until leaveEdge().
    void takeEdge(QPointF pos);
    void leaveEdge();
    // The event with its position put onto that edge, if there is one.
    ToolEvent onEdge(const ToolEvent &event) const;

private:
    // How near the ruler's long edge the pen must go down to draw along it, in logical pixels.
    static constexpr qreal SnapDistance = 12.0;

    Widget &m_canvas;
    std::optional<Place> m_place;
    // A child of the viewport, beside the canvas: gone if the viewport deleted it first.
    QPointer<RulerLayer> m_layer;
    bool m_layerHeld = false;
    // Where the ruler lay and where its fingers were on the screen, by id, since the fingers on it
    // last changed. Each move is measured from there, so that nothing a move rounds off adds up.
    struct Grab {
        Place start;
        QHash<int, QPointF> fingers;
        // Where each finger was last seen moving: a finger that keeps still need not come with its
        // position.
        QHash<int, QPointF> latest;
    };
    std::optional<Grab> m_grab;
    // The edge the stroke under way draws along, on the ruler's page, which zooms with it.
    struct Edge {
        size_t pageNum;
        QLineF line; // in page units
    };
    std::optional<Edge> m_edge;
};

#endif // RULERCONTROLLER_H
