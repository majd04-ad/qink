// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RULER_H
#define RULER_H

#include <QLineF>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>

#include <optional>

class QPalette;

// The ruler as it lies on the canvas at a moment: its centre and angle, and the screen's real
// millimetres, so that its centimetres are real ones at any zoom. Everything in logical canvas
// pixels. In its own frame x runs along it and y across it, from its centre; its top edge is at
// y = -width / 2.
class Ruler
{
public:
    static constexpr qreal LengthMm = 200.0;
    static constexpr qreal WidthMm = 35.0;
    // Where the 0 tick lies from the left end, and the last tick from the right end.
    static constexpr qreal InsetMm = 5.0;
    static constexpr qreal AngleStep = 15.0; // degrees
    static constexpr qreal AngleSnap = 2.0;

    QPointF centre;
    qreal angle = 0.0; // degrees, clockwise on the screen
    qreal pixelsPerMm = 1.0; // real millimetres on this screen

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

    // The ruler painted, turned, into a transparent picture at the display scale. offset is where
    // the picture's top left lies from the centre, in logical pixels.
    QPixmap render(qreal devicePixelRatio, const QPalette &palette, QPointF *offset) const;

private:
    qreal length() const;
    qreal width() const;
    // From the ruler's own frame to the canvas.
    QTransform toCanvas() const;
};

#endif // RULER_H
