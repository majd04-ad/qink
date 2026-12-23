// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/ruler.h"

#include <QFont>
#include <QPainter>
#include <QPalette>
#include <QTransform>

#include <cmath>

qreal Ruler::length() const
{
    return LengthMm * pixelsPerMm;
}

qreal Ruler::width() const
{
    return WidthMm * pixelsPerMm;
}

QTransform Ruler::toCanvas() const
{
    return QTransform::fromTranslate(centre.x(), centre.y()).rotate(angle);
}

QPolygonF Ruler::outline() const
{
    const QRectF body(-length() / 2.0, -width() / 2.0, length(), width());
    return toCanvas().map(QPolygonF(body));
}

bool Ruler::contains(QPointF pos) const
{
    const QPointF local = toCanvas().inverted().map(pos);
    return std::abs(local.x()) <= length() / 2.0 && std::abs(local.y()) <= width() / 2.0;
}

std::optional<QLineF> Ruler::edgeNear(QPointF pos, qreal distance) const
{
    const QPointF local = toCanvas().inverted().map(pos);
    if (std::abs(local.x()) > length() / 2.0) {
        return std::nullopt;
    }
    const qreal fromTop = std::abs(local.y() + width() / 2.0);
    const qreal fromBottom = std::abs(local.y() - width() / 2.0);
    if (std::min(fromTop, fromBottom) > distance) {
        return std::nullopt;
    }
    const qreal y = fromTop <= fromBottom ? -width() / 2.0 : width() / 2.0;
    return toCanvas().map(QLineF(-length() / 2.0, y, length() / 2.0, y));
}

QPointF Ruler::onEdge(const QLineF &edge, QPointF pos)
{
    const QPointF along = edge.p2() - edge.p1();
    const qreal squared = QPointF::dotProduct(along, along);
    if (squared <= 0.0) {
        return edge.p1();
    }
    return edge.p1() + along * (QPointF::dotProduct(pos - edge.p1(), along) / squared);
}

qreal Ruler::snappedAngle(qreal degrees)
{
    const qreal nearest = std::round(degrees / AngleStep) * AngleStep;
    return std::abs(degrees - nearest) <= AngleSnap ? nearest : degrees;
}

qreal Ruler::shownAngle() const
{
    // Counterclockwise, as in geometry: the angle is clockwise on the screen.
    qreal shown = std::fmod(-angle, 180.0);
    if (shown < 0.0) {
        shown += 180.0;
    }
    return shown;
}

void Ruler::paint(QPainter &painter, const QPalette &palette, const QRectF &region) const
{
    const qreal mm = pixelsPerMm;
    const QTransform transform = toCanvas();
    // The part of the ruler to paint, in its own frame: along it, from first to last.
    qreal first = -length() / 2.0;
    qreal last = length() / 2.0;
    if (!region.isNull()) {
        const QRectF local = transform.inverted().map(QPolygonF(region)).boundingRect();
        first = std::max(first, local.left());
        last = std::min(last, local.right());
        if (first > last || local.bottom() < -width() / 2.0 - 2.0 || local.top() > width() / 2.0 + 2.0) {
            return;
        }
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (!region.isNull()) {
        painter.setClipRect(region, Qt::IntersectClip);
    }
    painter.setTransform(transform, true);

    const QRectF body(-length() / 2.0, -width() / 2.0, length(), width());
    // The window colour: the base colour is the paper's white in a light theme.
    QColor surface = palette.color(QPalette::Window);
    surface.setAlphaF(0.8F);
    const QColor ink = palette.color(QPalette::Text);
    QPen pen(ink, 1.0);
    pen.setCosmetic(true); // a pixel wide at any zoom
    pen.setCapStyle(Qt::FlatCap);
    painter.setPen(pen);
    painter.setBrush(surface);
    painter.drawRoundedRect(body, mm, mm);

    // Ticks on both long edges: every millimetre, longer every 5, longest every centimetre, from 0
    // InsetMm in from the left end. Only those in the part painted, and the numbers that reach it.
    painter.setBrush(Qt::NoBrush);
    const int lastMm = qRound(LengthMm - 2.0 * InsetMm);
    const qreal left = -length() / 2.0 + InsetMm * mm;
    const qreal top = -width() / 2.0;
    const qreal bottom = width() / 2.0;
    const int from = std::max(0, static_cast<int>(std::floor((first - left) / mm)) - 5);
    const int to = std::min(lastMm, static_cast<int>(std::ceil((last - left) / mm)) + 5);
    QFont font = painter.font();
    font.setPixelSize(std::max(1, qRound(3.0 * mm)));
    painter.setFont(font);
    for (int i = from; i <= to; ++i) {
        const qreal x = left + i * mm;
        const qreal tick = (i % 10 == 0 ? 5.0 : i % 5 == 0 ? 3.5 : 2.0) * mm;
        painter.drawLine(QLineF(x, top, x, top + tick));
        painter.drawLine(QLineF(x, bottom, x, bottom - tick));
        if (i % 10 == 0) {
            const QRectF label(x - 5.0 * mm, top + 5.5 * mm, 10.0 * mm, 4.0 * mm);
            painter.drawText(label, Qt::AlignHCenter | Qt::AlignTop, QString::number(i / 10));
        }
    }

    // The angle, in the middle.
    const QRectF middle(-15.0 * mm, -0.5 * mm, 30.0 * mm, 5.0 * mm);
    if (middle.right() >= first && middle.left() <= last) {
        font.setPixelSize(std::max(1, qRound(3.5 * mm)));
        painter.setFont(font);
        painter.drawText(middle, Qt::AlignCenter, QStringLiteral("%1°").arg(qRound(shownAngle()) % 180));
    }
    painter.restore();
}
