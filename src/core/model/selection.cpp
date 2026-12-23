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

void Selection::updateBuffer(qreal zoom)
{
    QPainter imgPainter;
    qreal upscale = 2.0;
    m_buffer = QImage(static_cast<int>(upscale * zoom * width()), static_cast<int>(upscale * zoom * height()), QImage::Format_ARGB32_Premultiplied);
    m_buffer.fill(qRgba(0, 0, 0, 0));
    m_buffer.setAlphaChannel(m_buffer);
    imgPainter.begin(&m_buffer);
    imgPainter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

    imgPainter.translate(-upscale * zoom * m_selectionPolygon.boundingRect().topLeft());
    Page::paint(imgPainter, upscale * zoom);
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
    painter.drawImage(scaleTrans.map(m_selectionPolygon).boundingRect(), m_buffer, QRectF(m_buffer.rect()));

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

void Selection::transform(QTransform transform, size_t pageNum)
{
    m_selectionPolygon = transform.map(m_selectionPolygon);

    // The transform as the box sees it: a turn turns the box too, a stretch along its sides
    // stretches its padding.
    const QTransform inBox = fromBox() * transform * toBox();
    qreal sx = inBox.m11();
    qreal sy = inBox.m22();

    for (size_t i = 0; i < m_elements.size(); ++i) {
        m_elements[i]->transform(transform);
    }
    elementsChanged();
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

    setPageNum(pageNum);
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
