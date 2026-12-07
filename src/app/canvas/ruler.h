// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RULER_H
#define RULER_H

#include <QLineF>
#include <QPointF>
#include <QPolygonF>

#include <optional>

class QPainter;
class QPalette;
class QRectF;

// The ruler as it lies on the canvas at a moment: its centre and angle, and the page's millimetres
// at the canvas's zoom, so that it measures the page (and real centimetres at 100%). Everything in
// logical canvas pixels. In its own frame x runs along it and y across it, from its centre; its top edge is at
// y = -width / 2.
class Ruler
{
public:
    static constexpr qreal LengthMm = 210.0; // numbers 0 to 20, with InsetMm free at each end
    static constexpr qreal WidthMm = 25.0;
    // Where the 0 tick lies from the left end, and the last tick from the right end.
    static constexpr qreal InsetMm = 5.0;
    static constexpr qreal AngleStep = 15.0; // degrees
    static constexpr qreal AngleSnap = 2.0;

    QPointF centre;
    qreal angle = 0.0; // degrees, clockwise on the screen
    qreal pixelsPerMm = 1.0; // the page's millimetres on the canvas

    QPolygonF outline() const;
    bool contains(QPointF pos) const;
    // The long edge, as a line from end to end, within distance of pos, measured across it, with
    // pos between the ends; the nearer edge if both are.
    std::optional<QLineF> edgeNear(QPointF pos, qreal distance) const;
    // Where pos lies on the edge's line, which goes on past its ends.
    static QPointF onEdge(const QLineF &edge, QPointF pos);
    // The nearest multiple of AngleStep when within AngleSnap of it, otherwise the angle as it is.
    static qreal snappedAngle(qreal degrees);
    // The angle as the ruler shows it, counterclockwise as in geometry (a ruler rising to the right
    // shows its rise): a ruler turned half round looks the same, so 0 to under 180.
    qreal shownAngle() const;

    // Paints the ruler with a painter in canvas coordinates, only where it meets region (all of it
    // for a null region): only the ticks and numbers there are drawn, so that a small repaint, as
    // while the pen draws, costs little.
    void paint(QPainter &painter, const QPalette &palette, const QRectF &region = QRectF()) const;

private:
    qreal length() const;
    qreal width() const;
    // From the ruler's own frame to the canvas.
    QTransform toCanvas() const;
};

#endif // RULER_H
