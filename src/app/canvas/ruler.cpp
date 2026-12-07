// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/ruler.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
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

QPixmap Ruler::render(qreal devicePixelRatio, const QPalette &palette, QPointF *offset) const
{
    // Around the centre at (0, 0), with a pixel to spare for the outline's antialiasing.
    Ruler atOrigin = *this;
    atOrigin.centre = QPointF();
    const QRectF box = atOrigin.outline().boundingRect().adjusted(-2, -2, 2, 2);
    const QRect pixels = box.toAlignedRect();
    if (offset) {
        *offset = pixels.topLeft();
    }

    QPixmap picture(qCeil(pixels.width() * devicePixelRatio), qCeil(pixels.height() * devicePixelRatio));
    picture.setDevicePixelRatio(devicePixelRatio);
    picture.fill(Qt::transparent);

    QPainter painter(&picture);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(-QPointF(pixels.topLeft()));
    painter.rotate(angle);

    const qreal mm = pixelsPerMm;
    const QRectF body(-length() / 2.0, -width() / 2.0, length(), width());
    // The window colour: the base colour is the paper's white in a light theme.
    QColor surface = palette.color(QPalette::Window);
    surface.setAlphaF(0.8);
    const QColor ink = palette.color(QPalette::Text);
    QPen pen(ink, 1.0);
    pen.setCapStyle(Qt::FlatCap);
    painter.setPen(pen);
    painter.setBrush(surface);
    painter.drawRoundedRect(body, mm, mm);

    // Ticks on both long edges: every millimetre, longer every 5, longest every centimetre, from 0
    // InsetMm in from the left end to the last whole centimetre before the right end's inset.
    painter.setBrush(Qt::NoBrush);
    const int lastMm = static_cast<int>(std::floor((LengthMm - 2.0 * InsetMm) / 10.0)) * 10;
    const qreal left = -length() / 2.0 + InsetMm * mm;
    const qreal top = -width() / 2.0;
    const qreal bottom = width() / 2.0;
    QFont font = painter.font();
    font.setPixelSize(std::max(1, qRound(3.0 * mm)));
    painter.setFont(font);
    for (int i = 0; i <= lastMm; ++i) {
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
    font.setPixelSize(std::max(1, qRound(4.0 * mm)));
    painter.setFont(font);
    const QRectF middle(-15.0 * mm, -3.0 * mm, 30.0 * mm, 6.0 * mm);
    painter.drawText(middle, Qt::AlignCenter, QStringLiteral("%1°").arg(qRound(shownAngle()) % 180));
    painter.end();
    return picture;
}
