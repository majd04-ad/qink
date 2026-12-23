// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/selection.h"
#include "core/logging.h"

#include "core/geometry.h"

#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace QInkDoc
{

Selection::Selection()
{
    m_pageNum = 0;
    setWidth(10.0);
    setHeight(10.0);
    setBackgroundColor(QColor(255, 255, 255, 0)); // transparent
}

void Selection::setPageNum(size_t pageNum)
{
    m_pageNum = pageNum;
}

size_t Selection::pageNum() const
{
    return m_pageNum;
}

void Selection::setSelectionPolygon(QPolygonF selectionPolygon)
{
    m_selectionPolygon = selectionPolygon;
}

QPolygonF Selection::selectionPolygon() const
{
    return m_selectionPolygon;
}

Selection::GrabZone Selection::grabZone(QPointF pagePos, qreal zoom)
{
    GrabZone grabZone = GrabZone::None;
    pagePos = toBox().map(pagePos);
    QRectF bRect = boxRect();
    QRectF moveRect = bRect;

    qreal scaled_ad = m_ad / zoom;

    QRectF topRect = bRect;
    topRect.setTop(topRect.top() - scaled_ad);
    topRect.setHeight(scaled_ad);

    QRectF bottomRect = bRect;
    bottomRect.setTop(bottomRect.bottom());
    bottomRect.setHeight(scaled_ad);

    QRectF leftRect = bRect;
    leftRect.setLeft(leftRect.left() - scaled_ad);
    leftRect.setWidth(scaled_ad);

    QRectF rightRect = bRect;
    rightRect.setLeft(rightRect.right());
    rightRect.setWidth(scaled_ad);

    QRectF topLeftRect = bRect;
    topLeftRect.setLeft(topLeftRect.left() - scaled_ad);
    topLeftRect.setTop(topLeftRect.top() - scaled_ad);
    topLeftRect.setWidth(scaled_ad);
    topLeftRect.setHeight(scaled_ad);

    QRectF topRightRect = bRect;
    topRightRect.setLeft(topRightRect.right());
    topRightRect.setTop(topRightRect.top() - scaled_ad);
    topRightRect.setWidth(scaled_ad);
    topRightRect.setHeight(scaled_ad);

    QRectF bottomLeftRect = bRect;
    bottomLeftRect.setLeft(bottomLeftRect.left() - scaled_ad);
    bottomLeftRect.setTop(bottomLeftRect.bottom());
    bottomLeftRect.setWidth(scaled_ad);
    bottomLeftRect.setHeight(scaled_ad);

    QRectF bottomRightRect = bRect;
    bottomRightRect.setLeft(bottomRightRect.right());
    bottomRightRect.setTop(bottomRightRect.bottom());
    bottomRightRect.setWidth(scaled_ad);
    bottomRightRect.setHeight(scaled_ad);

    QRectF rotateRect = bRect;
    rotateRect.setTop(rotateRect.top() - 1.0 * scaled_ad - (m_rotateRectCenter + m_rotateRectRadius) / zoom);
    rotateRect.setLeft(rotateRect.center().x() - m_rotateRectRadius / zoom);
    rotateRect.setWidth(2.0 * m_rotateRectRadius / zoom);
    rotateRect.setHeight(2.0 * m_rotateRectRadius / zoom);

    if (moveRect.contains(pagePos)) {
        grabZone = GrabZone::Move;
    } else if (topRect.contains(pagePos)) {
        grabZone = GrabZone::Top;
    } else if (bottomRect.contains(pagePos)) {
        grabZone = GrabZone::Bottom;
    } else if (leftRect.contains(pagePos)) {
        grabZone = GrabZone::Left;
    } else if (rightRect.contains(pagePos)) {
        grabZone = GrabZone::Right;
    } else if (topLeftRect.contains(pagePos)) {
        grabZone = GrabZone::TopLeft;
    } else if (topRightRect.contains(pagePos)) {
        grabZone = GrabZone::TopRight;
    } else if (bottomLeftRect.contains(pagePos)) {
        grabZone = GrabZone::BottomLeft;
    } else if (bottomRightRect.contains(pagePos)) {
        grabZone = GrabZone::BottomRight;
    } else if (rotateRect.contains(pagePos)) {
        grabZone = GrabZone::Rotate;
    }
    qCDebug(lcElements) << "Selection grab zone" << static_cast<int>(grabZone) << "at" << pagePos << "selection" << bRect << "rotate handle" << rotateRect;
    return grabZone;
}

void Selection::setAngle(qreal angle)
{
    m_angle = angle;
}

qreal Selection::boxAngle() const
{
    return m_boxAngle;
}

QRectF Selection::boxRect() const
{
    return toBox().map(m_selectionPolygon).boundingRect();
}

void Selection::turnBoxToElements()
{
    // Angles closer than this are the same: a turn saved to a file and read back may differ a little.
    constexpr qreal SameAngle = 0.01;
    m_boxAngle = 0.0;
    if (m_elements.empty()) {
        return;
    }
    const std::optional<qreal> shared = m_elements.front()->angle();
    for (const auto &element : m_elements) {
        const std::optional<qreal> angle = element->angle();
        if (!shared || !angle || std::abs(std::remainder(*angle - *shared, 360.0)) > SameAngle) {
            return;
        }
    }
    m_boxAngle = std::remainder(*shared, 360.0);
}

QTransform Selection::toBox() const
{
    return QTransform().rotate(-m_boxAngle);
}

QTransform Selection::fromBox() const
{
    return QTransform().rotate(m_boxAngle);
}

void Selection::appendToSelectionPolygon(QPointF pagePos)
{
    m_selectionPolygon.append(pagePos);
}

QRectF Selection::boundingRect() const
{
    return m_selectionPolygon.boundingRect();
}

qreal Selection::boundedScale(QSizeF area, qreal scale)
{
    const qreal pixels = area.width() * scale * area.height() * scale;
    const qreal most = static_cast<qreal>(MaxBufferPixels);
    return pixels > most ? scale * std::sqrt(most / pixels) : scale;
}

QImage Selection::drawn(const QRect &pixels, qreal scale, const QColor &background) const
{
    QImage image(pixels.size(), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return image; // nothing in it, or no memory for it
    }
    image.fill(background);
    QPainter painter(&image);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter.translate(-pixels.topLeft());
    Page::paint(painter, scale);
    return image;
}

void Selection::updateBuffer(qreal zoom, qreal devicePixelRatio)
{
    // On the page's own pixels, so that what is selected looks as it did on the page: nothing is
    // resampled. Where the elements are, which is not where the box is during a gesture.
    const QRectF box = m_pending.inverted().mapRect(m_selectionPolygon.boundingRect());
    m_bufferScale = boundedScale(box.size(), zoom * devicePixelRatio);
    const QRect pixels = QRectF(box.topLeft() * m_bufferScale, box.size() * m_bufferScale).toAlignedRect();
    m_bufferTopLeft = pixels.topLeft();
    m_sinceBuffer = m_pending;
    m_buffer = drawn(pixels, m_bufferScale, Qt::transparent);
}

void Selection::dropBuffer()
{
    m_buffer = QImage();
}

QImage Selection::picture(qreal pixelsPerPoint, const QColor &background) const
{
    const QRectF box = m_selectionPolygon.boundingRect();
    const qreal scale = boundedScale(box.size(), pixelsPerPoint);
    return drawn(QRectF(box.topLeft() * scale, box.size() * scale).toAlignedRect(), scale, background);
}

const QImage &Selection::buffer() const
{
    return m_buffer;
}

bool Selection::empty() const
{
    if (m_elements.size() == 0) {
        return true;
    } else {
        return false;
    }
}

void Selection::paint(QPainter &painter, qreal zoom, QRectF region) const
{
    Q_UNUSED(region)

    QTransform scaleTrans;
    scaleTrans = scaleTrans.scale(zoom, zoom);

    QTransform paintTrans;
    paintTrans.translate(m_selectionPolygon.boundingRect().center().x() * zoom, m_selectionPolygon.boundingRect().center().y() * zoom);
    paintTrans.rotate(m_angle);
    paintTrans.translate(-m_selectionPolygon.boundingRect().center().x() * zoom, -m_selectionPolygon.boundingRect().center().y() * zoom);

    painter.setTransform(paintTrans, true);

    painter.setRenderHint(QPainter::Antialiasing, true);
    paintElements(painter, zoom);

    QPen pen;
    pen.setStyle(Qt::DashLine);
    pen.setWidth(2);
    pen.setCapStyle(Qt::RoundCap);
    if (QInk::polygonIsClockwise(selectionPolygon()) && !m_finalized) {
        painter.setBrush(QBrush(QColor(255, 127, 127, 50), Qt::SolidPattern));
    } else if (!m_finalized) {
        painter.setBrush(QBrush(QColor(127, 255, 127, 50), Qt::SolidPattern));
    } else {
        painter.setBrush(QBrush(QColor(127, 127, 127, 50), Qt::SolidPattern));
    }
    painter.setPen(pen);
    if (!m_finalized) {
        painter.drawPolygon(scaleTrans.map(m_selectionPolygon), Qt::OddEvenFill);
    } else {
        // The box and its handles, drawn in the box's frame.
        painter.save();
        painter.setTransform(fromBox(), true);
        const QRectF box = scaleTrans.mapRect(boxRect());

        // draw GrabZones for resizing
        pen.setColor(QColor(127, 127, 127, 255));
        pen.setWidthF(0.5);
        painter.setPen(pen);
        QRect brect = box.toRect();
        qreal ad = m_ad;
        painter.drawLine(brect.topLeft() - QPointF(0, ad), brect.bottomLeft() + QPointF(0, ad));
        painter.drawLine(brect.topRight() - QPointF(0, ad), brect.bottomRight() + QPointF(0, ad));
        painter.drawLine(brect.topLeft() - QPointF(ad, 0), brect.topRight() + QPointF(ad, 0));
        painter.drawLine(brect.bottomLeft() - QPointF(ad, 0), brect.bottomRight() + QPointF(ad, 0));

        pen.setWidth(2);
        painter.setPen(pen);
        QRectF outerRect = box.adjusted(-m_ad, -m_ad, m_ad, m_ad);
        // draw bounding rect
        painter.drawRect(outerRect);

        // draw GrabZone for rotating
        pen.setColor(QColor(0, 0, 0, 127));
        pen.setStyle(Qt::SolidLine);
        painter.setPen(pen);
        painter.setBrush(QBrush(QColor(127, 127, 127, 127), Qt::SolidPattern));
        QPointF rotateLineFrom = (outerRect.topRight() + outerRect.topLeft()) / 2.0;
        QPointF rotateLineTo = (outerRect.topRight() + outerRect.topLeft()) / 2.0 - QPointF(0, m_rotateRectCenter - m_rotateRectRadius);
        painter.drawLine(rotateLineFrom, rotateLineTo);
        painter.drawEllipse(rotateLineTo - QPointF(0.0, m_rotateRectRadius), m_rotateRectRadius, m_rotateRectRadius);
        painter.restore();
    }
    painter.setRenderHint(QPainter::Antialiasing, false);

    painter.setTransform(paintTrans.inverted(), true);
}

void Selection::paintElements(QPainter &painter, qreal zoom) const
{
    painter.save();
    if (m_buffer.isNull()) {
        // No memory for a picture, or none made yet: slower, but nothing selected goes unseen.
        painter.setTransform(QTransform::fromScale(1 / zoom, 1 / zoom) * m_pending * QTransform::fromScale(zoom, zoom), true);
        Page::paint(painter, zoom);
        painter.restore();
        return;
    }
    const qreal dpr = painter.device()->devicePixelRatio();
    if (m_sinceBuffer.type() <= QTransform::TxTranslate && qFuzzyCompare(m_bufferScale, zoom * dpr)) {
        // Moved only: pixel for pixel, so that it stays as sharp. Not smoothed, it is laid at the
        // nearest whole pixel.
        const QPointF moved = QPointF(m_sinceBuffer.dx(), m_sinceBuffer.dy()) * m_bufferScale;
        const QPointF topLeft = (QPointF(m_bufferTopLeft) + moved) / dpr;
        painter.setRenderHint(QPainter::SmoothPixmapTransform, m_angle != 0.0);
        painter.drawImage(QRectF(topLeft, QSizeF(m_buffer.size()) / dpr), m_buffer);
    } else {
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.setTransform(QTransform::fromScale(1 / m_bufferScale, 1 / m_bufferScale) * m_sinceBuffer * QTransform::fromScale(zoom, zoom), true);
        painter.drawImage(m_bufferTopLeft, m_buffer);
    }
    painter.restore();
}

void Selection::transformShown(const QTransform &transform, size_t pageNum)
{
    m_pending *= transform;
    transformBox(transform);
    setPageNum(pageNum);
}

const QTransform &Selection::pendingTransform() const
{
    return m_pending;
}

void Selection::transform(QTransform transform, size_t pageNum)
{
    Q_ASSERT(m_pending.isIdentity());
    for (const auto &element : m_elements) {
        element->transform(transform);
    }
    elementsChanged();
    transformBox(transform);
    setPageNum(pageNum);
}

void Selection::transformBox(const QTransform &transform)
{
    m_sinceBuffer *= transform;
    m_selectionPolygon = transform.map(m_selectionPolygon);

    // The transform as the box sees it: a turn turns the box too, a stretch along its sides
    // stretches its padding.
    const QTransform inBox = fromBox() * transform * toBox();
    qreal sx = inBox.m11();
    qreal sy = inBox.m22();

    if (inBox.determinant() != 1) {
        m_x_padding *= sx;
        m_y_padding *= sy;
    }
    if (inBox.isRotating()) {
        m_x_padding = m_padding;
        m_y_padding = m_padding;
        m_boxAngle = std::remainder(m_boxAngle + qRadiansToDegrees(std::atan2(inBox.m12(), inBox.m11())), 360.0);
    }

    m_angle = 0.0;
}

QPointF Selection::offsetOntoPage(QSizeF pageSize) const
{
    // How much of an element is on the page at least, across and down: enough to see it and take
    // hold of it. All of an element smaller than that.
    constexpr qreal Shown = 10.0;

    // The offsets along one side of the page with which something from low to high meets it.
    struct Offsets {
        qreal least = -std::numeric_limits<qreal>::infinity();
        qreal most = std::numeric_limits<qreal>::infinity();

        void meet(qreal low, qreal high, qreal page)
        {
            const qreal shown = std::min({Shown, high - low, page});
            least = std::max(least, shown - high);
            most = std::min(most, page - shown - low);
        }
    };
    const auto offset = [](const Offsets &each, const Offsets &whole) {
        const Offsets &offsets = each.least <= each.most ? each : whole;
        return std::clamp(0.0, offsets.least, offsets.most);
    };

    if (m_elements.empty()) {
        return QPointF();
    }
    QRectF all;
    Offsets x;
    Offsets y;
    for (const auto &element : m_elements) {
        const QRectF box = element->boundingRect();
        all = all.united(box);
        x.meet(box.left(), box.right(), pageSize.width());
        y.meet(box.top(), box.bottom(), pageSize.height());
    }
    Offsets wholeX;
    Offsets wholeY;
    wholeX.meet(all.left(), all.right(), pageSize.width());
    wholeY.meet(all.top(), all.bottom(), pageSize.height());
    return QPointF(offset(x, wholeX), offset(y, wholeY));
}

void Selection::finalize()
{
    // The box fits the elements as they lie in its frame.
    const QTransform toBox = this->toBox();
    QRectF box;
    for (size_t i = 0; i < m_elements.size(); ++i) {
        std::unique_ptr<Element> inBox = m_elements[i]->clone();
        inBox->transform(toBox);
        box = box.united(inBox->boundingRect());
    }

    if (box.width() < 10.0 || box.height() < 10.0) {
        box.adjust(-m_x_padding, -m_y_padding, m_x_padding, m_y_padding);
    }
    m_selectionPolygon = fromBox().map(QPolygonF(box));

    // The selection's buffer holds the upright rectangle around the box.
    const QRectF boundingRect = m_selectionPolygon.boundingRect();
    setWidth(boundingRect.width());
    setHeight(boundingRect.height());

    m_angle = 0.0;

    m_finalized = true;
}
}
