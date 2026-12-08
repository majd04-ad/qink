// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/image.h"
#include "core/geometry.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QImageReader>
#include <QtMath>

#include <cmath>

namespace QInkDoc
{

Image::Image(QPointF position)
{
    QTransform transform;
    transform.translate(position.x(), position.y());
    m_transform = transform;
}

void Image::paint(QPainter &painter, qreal zoom, bool last)
{
    (void)last;

    QTransform oldTransform = painter.transform();
    QTransform newTransform = QInk::reallyScaleTransform(m_transform, zoom);
    painter.setTransform(newTransform, true);

    painter.drawImage(m_image.rect(), m_image, m_image.rect());
    painter.setTransform(oldTransform);
}

void Image::toXml(QXmlStreamWriter &writer)
{
    writer.writeStartElement("image");
    writer.writeAttribute(QXmlStreamAttribute("matrix", QInk::transformToString(m_transform)));
    writer.writeCDATA(fileData().toBase64());
    writer.writeEndElement();
}

void Image::toXml(QXmlStreamWriter &writer, const QString &entryName) const
{
    writer.writeEmptyElement("image");
    writer.writeAttribute(QXmlStreamAttribute("src", entryName));
    writer.writeAttribute(QXmlStreamAttribute("matrix", QInk::transformToString(m_transform)));
}

void Image::fromXml(QXmlStreamReader &reader)
{
    QXmlStreamAttributes attributes = reader.attributes();
    QString elementText = reader.readElementText();
    loadFromData(QByteArray::fromBase64(elementText.toUtf8()));
    readPlacement(attributes);
}

void Image::readPlacement(const QXmlStreamAttributes &attributes)
{
    m_transform = QInk::stringToTransform(attributes.value("", "matrix").toString());
}

const QByteArray &Image::fileData()
{
    if (m_data.isEmpty() && !m_image.isNull()) {
        QBuffer buffer(&m_data);
        buffer.open(QIODevice::WriteOnly);
        m_image.save(&buffer, "PNG");
    }
    return m_data;
}

QString Image::entryName()
{
    const QByteArray &data = fileData();
    if (data.isEmpty()) {
        return QString();
    }
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
    return QStringLiteral("images/") + hash + (data.startsWith("\xff\xd8\xff") ? QStringLiteral(".jpg") : QStringLiteral(".png"));
}

bool Image::loadFromData(const QByteArray &data)
{
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QByteArray format = reader.format();
    const QImage image = reader.read();
    if (image.isNull()) {
        return false;
    }
    m_image = image;
    // Other formats may need a plugin that another computer lacks.
    m_data = format == "png" || format == "jpeg" || format == "jpg" ? data : QByteArray();
    return true;
}

std::unique_ptr<Element> Image::clone() const
{
    return std::make_unique<Image>(*this);
}

bool Image::containedInPolygon(QPolygonF selectionPolygon)
{
    QPolygonF poly = boundingPolygon();

    bool containsImage;
    if (QInk::polygonIsClockwise(selectionPolygon)) {
        containsImage = selectionPolygon.intersects(poly);
    } else {
        containsImage = true;
        for (auto &point : poly) {
            if (!selectionPolygon.containsPoint(point, Qt::OddEvenFill)) {
                containsImage = false;
            }
        }
        if (QInk::polygonLinesIntersect(poly, selectionPolygon)) {
            containsImage = false;
        }
    }

    return containsImage;
}

void Image::transform(QTransform transform)
{
    m_transform = m_transform * transform;
}

std::optional<qreal> Image::angle() const
{
    // The direction its matrix turns the element's own x axis to.
    return qRadiansToDegrees(std::atan2(m_transform.m12(), m_transform.m11()));
}

QPolygonF Image::boundingPolygon() const
{
    QRectF rect = m_image.rect();

    QPolygonF poly(rect);
    poly = m_transform.map(poly);

    return poly;
}

QRectF Image::boundingRect() const
{
    QPolygonF poly = boundingPolygon();
    QRectF rect = poly.boundingRect();

    return rect;
}

}
