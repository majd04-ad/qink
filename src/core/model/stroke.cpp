// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/stroke.h"
#include "core/formats/numbertext.h"
#include "core/formats/strokepoints.h"
#include "core/geometry.h"
#include "core/model/strokeoutline.h"

#include <QImage>
#include <QPaintEngine>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>

namespace QInkDoc
{

Stroke::Stroke()
{
}

void Stroke::paintNewestSegment(QPainter &painter, qreal zoom, qreal dashOffset) const
{
    const qsizetype last = points.size() - 1;
    if (last < 1) {
        return;
    }
    QPen pen;
    pen.setColor(color);
    if (pattern != solidLinePattern) {
        pen.setDashPattern(pattern);
        pen.setDashOffset(dashOffset);
    }
    pen.setCapStyle(Qt::RoundCap);
    pen.setWidthF(zoom * penWidth * (pressures.at(last - 1) + pressures.at(last)) / 2.0);
    painter.setPen(pen);
    painter.drawLine(zoom * points.at(last - 1), zoom * points.at(last));
}

qreal Stroke::newestDashes() const
{
    const qsizetype last = points.size() - 1;
    const qreal width = last < 1 ? 0.0 : penWidth * (pressures.at(last - 1) + pressures.at(last)) / 2.0;
    return width > 0.0 ? QLineF(points.at(last - 1), points.at(last)).length() / width : 0.0;
}

void Stroke::paint(QPainter &painter, qreal zoom) const
{
    if (points.length() == 1) {
        QRectF pointRect(zoom * points[0], QSizeF(0, 0));
        qreal pad = penWidth * zoom / 2;
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(color));
        painter.drawEllipse(pointRect.adjusted(-pad, -pad, pad, pad));
    } else {
        QPen pen;
        pen.setColor(color);
        if (pattern != solidLinePattern) {
            pen.setDashPattern(pattern);
        }
        pen.setCapStyle(Qt::RoundCap);
        // A see-through stroke of one width, such as a highlighter stroke, is drawn as one line:
        // drawn segment by segment, it would be darker where the segments overlap. So is a stroke
        // of one width with flat or square ends, which only its two ends have.
        const bool asOneLine = (color.alpha() < 255 || capStyle != Qt::RoundCap) && std::all_of(pressures.cbegin(), pressures.cend(), [this](qreal p) {
                                   return p == pressures.first();
                               });
        const bool filled = fill >= 0;
        if (filled && color.alpha() < 255) {
            paintSeeThroughFilled(painter, zoom);
            return;
        }
        // A solid stroke with round ends is filled as its outline: quicker than a line per segment
        // by far, and one shape where it is see-through. In a PDF the segments stay lines: a viewer draws
        // their round ends truly round at any zoom, and the file stays small.
        const bool toPdf = painter.paintEngine() && painter.paintEngine()->type() == QPaintEngine::Pdf;
        if (!toPdf && pattern == solidLinePattern && capStyle == Qt::RoundCap) {
            QPolygonF zoomed;
            QVector<qreal> widths;
            zoomed.reserve(points.size());
            widths.reserve(points.size());
            const auto pressureAt = [this](qsizetype i) {
                return i < pressures.size() ? pressures.at(i) : 1.0;
            };
            for (qsizetype i = 0; i < points.size(); ++i) {
                zoomed.append(zoom * points.at(i));
                if (i > 0) {
                    // Each segment as wide as the mean of its ends, as always.
                    widths.append(zoom * penWidth * (pressureAt(i - 1) + pressureAt(i)) / 2.0);
                }
            }
            if (filled) {
                paintFill(painter, zoomed);
            }
            const QPen oldPen = painter.pen();
            const QBrush brush = painter.brush();
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            if (color.alpha() == 255) {
                // Opaque, its pieces may overlap: filled one by one, as polygons, which is quicker.
                for (const QPolygonF &piece : strokeOutlinePolygons(zoomed, widths, outlineTolerance(painter))) {
                    painter.drawPolygon(piece, Qt::WindingFill);
                }
            } else {
                painter.drawPath(strokeOutline(zoomed, widths, outlineTolerance(painter)));
            }
            // A segment of no width has no outline: the thinnest line, as a pen of no width draws.
            if (std::any_of(widths.cbegin(), widths.cend(), [](qreal width) {
                    return width == 0;
                })) {
                QPen hairline(color, 0);
                hairline.setCapStyle(Qt::RoundCap);
                painter.setPen(hairline);
                for (qsizetype j = 0; j < widths.size(); ++j) {
                    if (widths.at(j) == 0) {
                        painter.drawLine(zoomed.at(j), zoomed.at(j + 1));
                    }
                }
            }
            painter.setPen(oldPen);
            painter.setBrush(brush);
            return;
        }
        QPolygonF zoomed;
        if (asOneLine || filled) {
            for (const QPointF &point : points) {
                zoomed.append(zoom * point);
            }
        }
        if (filled) {
            paintFill(painter, zoomed);
        }
        if (!asOneLine && capStyle != Qt::RoundCap) {
            paintSegmentsWithEnds(painter, pen, zoom);
            return;
        }
        if (asOneLine) {
            pen.setCapStyle(capStyle);
            pen.setJoinStyle(Qt::RoundJoin);
            pen.setWidthF(zoom * penWidth * pressures.first());
            painter.setPen(pen);
            painter.drawPolyline(zoomed);
            return;
        }
        painter.setPen(pen);
        qreal dashOffset = 0.0;
        for (int j = 1; j < points.length(); ++j) {
            qreal tmpPenWidth = zoom * penWidth * (pressures.at(j - 1) + pressures.at(j)) / 2.0;
            if (pattern != solidLinePattern) {
                pen.setDashOffset(dashOffset);
            }
            pen.setWidthF(tmpPenWidth);
            painter.setPen(pen);
            painter.drawLine(zoom * points.at(j - 1), zoom * points.at(j));

            if (tmpPenWidth != 0)
                dashOffset += 1.0 / tmpPenWidth * (QLineF(zoom * points.at(j - 1), zoom * points.at(j))).length();
        }
    }
}

void Stroke::paintSegmentsWithEnds(QPainter &painter, QPen pen, qreal zoom) const
{
    // Flat or square ends on a stroke whose width changes: each segment ends flat and a disc joins
    // it to the next. Near an end, a disc would show round beyond it: there it is cut off.
    QPolygonF zoomed;
    for (const QPointF &point : points) {
        zoomed.append(zoom * point);
    }
    const qsizetype count = zoomed.size();
    QVector<qreal> widths(count, 0.0); // widths[j]: the segment from point j - 1 to point j
    for (qsizetype j = 1; j < count; ++j) {
        widths[j] = zoom * penWidth * (pressures.at(j - 1) + pressures.at(j)) / 2.0;
    }
    // Where each end is, and which way the stroke goes on from it.
    const auto direction = [&](qsizetype from, qsizetype step) {
        for (qsizetype i = from + step; i >= 0 && i < count; i += step) {
            const QLineF line(zoomed.at(from), zoomed.at(i));
            if (line.length() > 0) {
                return QPointF(line.dx(), line.dy()) / line.length();
            }
        }
        return QPointF();
    };
    const QPointF startDirection = direction(0, 1);
    const QPointF endDirection = direction(count - 1, -1);
    const qreal startReach = capStyle == Qt::SquareCap ? widths.at(1) / 2 : 0.0;
    const qreal endReach = capStyle == Qt::SquareCap ? widths.at(count - 1) / 2 : 0.0;
    if (startDirection.isNull()) {
        // All its points in one place: a square end is a square, a flat one nothing.
        if (capStyle == Qt::SquareCap) {
            const qreal side = *std::max_element(widths.cbegin(), widths.cend());
            painter.fillRect(QRectF(zoomed.first() - QPointF(side, side) / 2, QSizeF(side, side)), color);
        }
        return;
    }
    const QPointF start = zoomed.first() - startDirection * startReach;
    const QPointF end = zoomed.last() - endDirection * endReach;

    pen.setCapStyle(Qt::FlatCap);
    qreal dashOffset = 0.0;
    for (qsizetype j = 1; j < count; ++j) {
        if (pattern != solidLinePattern) {
            pen.setDashOffset(dashOffset);
        }
        pen.setWidthF(widths.at(j));
        painter.setPen(pen);
        const QPointF from = j == 1 ? start : zoomed.at(j - 1);
        const QPointF to = j == count - 1 ? end : zoomed.at(j);
        painter.drawLine(from, to);
        if (widths.at(j) != 0) {
            dashOffset += QLineF(zoomed.at(j - 1), zoomed.at(j)).length() / widths.at(j);
        }
    }
    // A dashed line has gaps at its joints anyway.
    if (pattern != solidLinePattern) {
        return;
    }
    // The side of an end the stroke lies on, as far as a disc of radius reaches.
    const auto inFront = [](QPointF tip, QPointF outward, qreal reach) {
        const QPointF across(-outward.y(), outward.x());
        QPainterPath side;
        side.addPolygon(QPolygonF({tip + across * reach,
                                   tip + across * reach + outward * 2 * reach,
                                   tip - across * reach + outward * 2 * reach,
                                   tip - across * reach,
                                   tip + across * reach}));
        return side;
    };
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    for (qsizetype i = 1; i + 1 < count; ++i) {
        const qreal radius = std::max(widths.at(i), widths.at(i + 1)) / 2;
        const QPointF centre = zoomed.at(i);
        QPainterPath disc;
        disc.addEllipse(centre, radius, radius);
        // Near an end only: a bend behind it, as in an "o", is joined as any other.
        const auto behind = [&](QPointF endPoint, QPointF dir, qreal endWidth) {
            return QPointF::dotProduct(centre - endPoint, dir) < radius && QLineF(endPoint, centre).length() < radius + endWidth;
        };
        if (!startDirection.isNull() && behind(start, startDirection, widths.at(1))) {
            const qreal reach = radius + QLineF(start, centre).length();
            disc = disc.intersected(inFront(start, startDirection, reach));
        }
        if (!endDirection.isNull() && behind(end, endDirection, widths.at(count - 1))) {
            const qreal reach = radius + QLineF(end, centre).length();
            disc = disc.intersected(inFront(end, endDirection, reach));
        }
        painter.drawPath(disc);
    }
}

void Stroke::paintFill(QPainter &painter, const QPolygonF &zoomed) const
{
    QColor fillColor = color;
    fillColor.setAlphaF(color.alphaF() * fill / 255.0);
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(fillColor);
    painter.drawPolygon(zoomed, Qt::WindingFill);
    painter.restore();
}

void Stroke::paintSeeThroughFilled(QPainter &painter, qreal zoom) const
{
    // As Xournal++ does: line and fill are painted opaque into a layer, which is laid on as
    // see-through as the stroke, so that neither darkens the other or leaves a seam between them.
    // The layer covers only what is painted; it is finer than the device where that is a printer
    // or a PDF.
    qreal widest = 0.0;
    for (qreal pressure : pressures) {
        widest = std::max(widest, pressure);
    }
    const qreal pad = zoom * penWidth * widest;
    QRectF area = QRectF(zoom * boundingRectSansPenWidth().topLeft(), zoom * boundingRectSansPenWidth().bottomRight()).adjusted(-pad, -pad, pad, pad);
    if (painter.hasClipping()) {
        area &= painter.clipBoundingRect();
    }
    const QTransform toDevice = painter.deviceTransform();
    // No more of it than a picture has room for: a region drawn again on a page, 20 points of it,
    // would otherwise cost the whole shape. A widget's place on its window is not known here.
    QRectF onDevice = toDevice.mapRect(area);
    if (const QPaintDevice *device = painter.device(); device && (device->devType() == QInternal::Image || device->devType() == QInternal::Pixmap)) {
        onDevice &= QRectF(0, 0, device->width(), device->height());
    }
    if (area.isEmpty() || onDevice.isEmpty()) {
        return;
    }
    // Whole device pixels, so that the layer is laid on without being resampled.
    area = toDevice.inverted().mapRect(QRectF(onDevice.toAlignedRect()));
    const QPaintEngine *engine = painter.paintEngine();
    const bool screen = engine && engine->type() == QPaintEngine::Raster;
    // Coarser where it would be larger than any page's picture: a shape far larger than its page.
    constexpr qreal MostPixels = 64.0 * 1024 * 1024;
    const qreal wanted = std::sqrt(std::abs(toDevice.determinant())) * (screen ? 1.0 : 4.0);
    const qreal scale = std::min(wanted, std::sqrt(MostPixels / area.width() / area.height()));
    const QSize size = (area.size() * scale).toSize();
    if (size.isEmpty()) {
        return;
    }
    QImage layer(size, QImage::Format_ARGB32_Premultiplied);
    if (layer.isNull()) {
        return; // no memory for it
    }
    layer.fill(Qt::transparent);
    QPainter layerPainter(&layer);
    layerPainter.setRenderHints(painter.renderHints());
    layerPainter.scale(scale, scale);
    layerPainter.translate(-area.topLeft());
    Stroke opaque = *this;
    opaque.color.setAlpha(255);
    opaque.fill = -1;
    QPolygonF zoomed;
    for (const QPointF &point : points) {
        zoomed.append(zoom * point);
    }
    QColor fillColor = opaque.color;
    fillColor.setAlpha(fill);
    layerPainter.setPen(Qt::NoPen);
    layerPainter.setBrush(fillColor);
    layerPainter.drawPolygon(zoomed, Qt::WindingFill);
    opaque.paint(layerPainter, zoom);
    layerPainter.end();

    painter.save();
    painter.setOpacity(painter.opacity() * color.alphaF());
    painter.drawImage(area, layer);
    painter.restore();
}

void Stroke::toXml(QXmlStreamWriter &writer) const
{
    writer.writeStartElement("stroke");
    writer.writeAttribute(QXmlStreamAttribute("tool", "pen"));
    writer.writeAttribute(QXmlStreamAttribute("color", QInkDoc::toRGBA(this->color.name(QColor::HexArgb))));
    QString patternString;
    if (this->pattern == QInkDoc::solidLinePattern) {
        patternString = "solid";
    } else if (this->pattern == QInkDoc::dashLinePattern) {
        patternString = "dash";
    } else if (this->pattern == QInkDoc::dashDotLinePattern) {
        patternString = "dashdot";
    } else if (this->pattern == QInkDoc::dotLinePattern) {
        patternString = "dot";
    } else {
        patternString = "custom";
    }
    writer.writeAttribute(QXmlStreamAttribute("style", patternString));
    if (patternString == u"custom") {
        QStringList dashes;
        for (const qreal length : pattern) {
            dashes.append(QString::number(length, 'g', 9));
        }
        writer.writeAttribute(QStringLiteral("dashes"), dashes.join(u' '));
    }
    qreal width = this->penWidth;
    writer.writeAttribute(QXmlStreamAttribute("width", QString::number(width)));
    // The numbers as QString::number writes them, without a QString each: a document has millions.
    QByteArray numbers;
    // One a point, whatever the stroke has: a file never holds what a reader would have to repair.
    numbers.resize(this->points.size() * (QInkDoc::NumberText::MaxLength + 1));
    char *at = numbers.data();
    for (qsizetype k = 0; k < this->points.size(); ++k) {
        if (k > 0) {
            *at++ = ' ';
        }
        at = QInkDoc::NumberText::write(at, this->pressures.value(k, StrokePoints::UsualPressure), 6);
    }
    numbers.truncate(at - numbers.constData());
    writer.writeAttribute(QStringLiteral("pressures"), QLatin1StringView(numbers));
    if (capStyle == Qt::FlatCap) {
        writer.writeAttribute(QStringLiteral("capStyle"), QStringLiteral("butt"));
    } else if (capStyle == Qt::SquareCap) {
        writer.writeAttribute(QStringLiteral("capStyle"), QStringLiteral("square"));
    }
    if (fill >= 0) {
        writer.writeAttribute(QStringLiteral("fill"), QString::number(fill));
    }
    if (std::abs(m_angle) > QInk::SameAngle) {
        writer.writeAttribute(QStringLiteral("angle"), QString::number(m_angle));
    }
    numbers.resize(this->points.size() * 2 * (QInkDoc::NumberText::MaxLength + 1));
    at = numbers.data();
    for (qsizetype k = 0; k < this->points.size(); ++k) {
        if (k > 0) {
            *at++ = ' ';
        }
        at = QInkDoc::NumberText::write(at, this->points[k].x(), 6);
        *at++ = ' ';
        at = QInkDoc::NumberText::write(at, this->points[k].y(), 6);
    }
    numbers.truncate(at - numbers.constData());
    writer.writeCharacters(QLatin1StringView(numbers));
    writer.writeEndElement(); // closing "stroke"
}

bool Stroke::fromXml(QXmlStreamReader &reader)
{
    // The attributes first: readElementText moves the reader past them.
    const QXmlStreamAttributes attributes = reader.attributes();
    this->color = stringToColor(attributes.value(QLatin1String("color")).toString());
    const QStringView style = attributes.value(QLatin1String("style"));
    this->pattern = style == u"dash" ? QInkDoc::dashLinePattern
        : style == u"dashdot"        ? QInkDoc::dashDotLinePattern
        : style == u"dot"            ? QInkDoc::dotLinePattern
                                     : QInkDoc::solidLinePattern;
    if (style == u"custom") {
        QVector<qreal> lengths;
        NumberText::forEach(attributes.value(QLatin1String("dashes")), [&lengths](std::optional<double> length) {
            lengths.append(length.value_or(-1.0)); // no length: the line is solid
        });
        this->pattern = linePatternOf(lengths);
    }
    const QStringView cap = attributes.value(QLatin1String("capStyle"));
    capStyle = cap == u"butt" ? Qt::FlatCap : cap == u"square" ? Qt::SquareCap : Qt::RoundCap;
    bool fillRead = false;
    const int fillValue = attributes.value(QLatin1String("fill")).toInt(&fillRead);
    fill = fillRead && fillValue >= 0 ? std::min(fillValue, 255) : -1;
    const std::optional<qreal> width = StrokePoints::usableWidth(NumberText::read(attributes.value(QLatin1String("width"))));
    this->penWidth = width.value_or(StrokePoints::UsualWidth);
    const std::optional<double> angle = attributes.hasAttribute(QLatin1String("angle")) ? NumberText::read(attributes.value(QLatin1String("angle"))) : 0.0;
    m_angle = std::remainder(angle.value_or(0.0), 360.0);

    const QStringView pressureText = attributes.value(QLatin1String("pressures"));
    this->pressures.clear();
    this->pressures.reserve(pressureText.count(u' ') + 1);
    NumberText::forEach(pressureText, [this](std::optional<double> pressure) {
        this->pressures.append(pressure.value_or(qQNaN()));
    });
    const QString text = reader.readElementText(QXmlStreamReader::SkipChildElements);
    const StrokePoints::Points read = StrokePoints::readPoints(text);
    this->points = read.points;
    const bool pressuresSound = StrokePoints::fitPressures(this->pressures, read);
    return width && angle && read.sound && pressuresSound;
}

std::unique_ptr<Element> Stroke::clone() const
{
    return std::make_unique<Stroke>(*this);
}

bool Stroke::containedInPolygon(const QInk::Lasso &lasso) const
{
    bool containsStroke;
    if (lasso.isClockwise()) {
        containsStroke = false;
        for (int j = 0; j < points.size(); ++j) {
            if (lasso.containsPoint(points.at(j))) {
                containsStroke = true;
                break;
            }
        }
        if (lasso.crossedBy(points)) {
            containsStroke = true;
        }
    } else {
        containsStroke = true;
        for (int j = 0; j < points.size(); ++j) {
            if (!lasso.containsPoint(points.at(j))) {
                containsStroke = false;
                break;
            }
        }
        if (lasso.crossedBy(points)) {
            containsStroke = false;
        }
    }
    return containsStroke;
}

void Stroke::transform(QTransform _transform)
{
    const qreal s = std::sqrt(std::abs(_transform.determinant())); // below 0 where it mirrors

    this->points = _transform.map(this->points);
    this->penWidth = this->penWidth * s;
    m_angle = QInk::turnedAngle(m_angle, _transform);
}

qreal Stroke::angle() const
{
    return m_angle;
}

QRectF Stroke::boundingRect() const
{
    QRectF bRect = boundingRectSansPenWidth();
    qreal maxPressure = 0.0;
    for (qreal p : pressures) {
        if (p > maxPressure) {
            maxPressure = p;
        }
    }
    // A dot is painted as wide as the pen, however lightly it was tapped.
    const qreal pad = std::max(maxPressure * penWidth, points.size() == 1 ? penWidth / 2 : 0.0);
    return bRect.adjusted(-pad, -pad, pad, pad);
}

QRectF Stroke::boundingRectSansPenWidth() const
{
    QPolygonF tmpPoints = points;
    QRectF bRect = tmpPoints.boundingRect();
    if (bRect.isNull()) {
        qreal ad = 0.0001;
        bRect.adjust(-ad, -ad, ad, ad);
    }
    return bRect;
}

void Stroke::finalize(qreal dotSize)
{
    const QRectF box = points.boundingRect();
    if (box.width() * box.width() + box.height() * box.height() < dotSize * dotSize) {
        QPointF point = points.at(0);
        qreal pressure = pressures.at(0);
        points.clear();
        points.append(point);
        pressures.clear();
        pressures.append(pressure);
    }
}

}
