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

void Image::paint(QPainter &painter, qreal zoom, bool last) const
{
    (void)last;

    QTransform oldTransform = painter.transform();
    QTransform newTransform = QInk::reallyScaleTransform(m_transform, zoom);
    painter.setTransform(newTransform, true);

    painter.drawImage(m_image.rect(), m_image, m_image.rect());
    painter.setTransform(oldTransform);
}

void Image::toXml(QXmlStreamWriter &writer) const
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
    QString elementText = reader.readElementText(QXmlStreamReader::SkipChildElements);
    loadFromData(QByteArray::fromBase64(elementText.toUtf8()));
    readPlacement(attributes);
}

void Image::readPlacement(const QXmlStreamAttributes &attributes)
{
    m_transform = QInk::stringToTransform(attributes.value("", "matrix").toString());
}

QByteArray Image::fileData() const
{
    if (!m_data.isEmpty() || m_image.isNull()) {
        return m_data;
    }
    const std::lock_guard lock(m_file->mutex);
    if (m_file->png.isEmpty() || m_file->imageKey != m_image.cacheKey()) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        m_image.save(&buffer, "PNG");
        m_file->png = png;
        m_file->imageKey = m_image.cacheKey();
    }
    return m_file->png;
}

QString Image::entryName() const
{
    const QByteArray data = fileData();
    if (data.isEmpty()) {
        return QString();
    }
    const std::lock_guard lock(m_file->mutex);
    // The same bytes, not only equal ones: kept here, they cannot be freed and their place reused.
    if (m_file->named.constData() != data.constData() || m_file->named.size() != data.size()) {
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        m_file->name = QStringLiteral("images/") + hash + (data.startsWith("\xff\xd8\xff") ? QStringLiteral(".jpg") : QStringLiteral(".png"));
        m_file->named = data;
    }
    return m_file->name;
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

bool Image::loadDropped(const QByteArray &data)
{
    if (!loadFromData(data)) {
        return false;
    }
    // The turn goes into the matrix, which a file keeps, so the file stays as it came and a
    // picture read from a file is never turned twice. Qt mirrors or flips first, then turns a
    // quarter clockwise.
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    const QImageIOHandler::Transformations turn = QImageReader(&buffer).transformation();
    const qreal width = m_image.width();
    const qreal height = m_image.height();
    QTransform upright;
    if (turn & QImageIOHandler::TransformationMirror) {
        upright *= QTransform(-1, 0, 0, 1, width, 0);
    }
    if (turn & QImageIOHandler::TransformationFlip) {
        upright *= QTransform(1, 0, 0, -1, 0, height);
    }
    if (turn & QImageIOHandler::TransformationRotate90) {
        upright *= QTransform(0, 1, -1, 0, height, 0);
    }
    m_transform = upright * m_transform;
    return true;
}

std::unique_ptr<Element> Image::clone() const
{
    return std::make_unique<Image>(*this);
}

bool Image::containedInPolygon(QPolygonF selectionPolygon) const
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
