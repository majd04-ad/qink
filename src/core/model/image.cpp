// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/image.h"
#include "core/formats/gzip.h"
#include "core/geometry.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QImageReader>
#include <QXmlStreamReader>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace QInkDoc
{

namespace
{

// What a placeholder measures where the picture's own size is not known.
constexpr QSize UnknownSize(200, 150);

bool isJpeg(QByteArrayView data)
{
    return data.startsWith("\xff\xd8\xff");
}

bool isPng(QByteArrayView data)
{
    return data.startsWith("\x89PNG\r\n\x1a\n");
}

// The format to read data by, told from its first bytes; empty for what a document does not hold.
QByteArray fileFormat(QByteArrayView data)
{
    return isPng(data) ? QByteArrayLiteral("png") : isJpeg(data) ? QByteArrayLiteral("jpeg") : QByteArray();
}

// Qt refuses pictures past a limit of its own, which would refuse some within QInk's: a pixel of a
// PNG may take 8 bytes. What is larger still is not worth reading to make it smaller.
void allowLargePictures()
{
    static const bool allowed = [] {
        constexpr int Megabytes = 1024;
        QImageReader::setAllocationLimit(Megabytes);
        return true;
    }();
    Q_UNUSED(allowed)
}

// Whether an SVG draws anything of another file, which Qt would look for on this computer. Pictures
// inside it may be PNG or JPEG, not SVG again, which could.
bool namesOtherFiles(const QByteArray &svg)
{
    constexpr qsizetype MostUnpacked = qsizetype(64) << 20;
    const std::optional<QByteArray> xml = svg.startsWith("\x1f\x8b") ? gzipDecompress(svg, MostUnpacked) : svg;
    if (!xml) {
        return true;
    }
    QXmlStreamReader reader(*xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isProcessingInstruction() && reader.processingInstructionTarget() == u"xml-stylesheet") {
            return true;
        }
        if (!reader.isStartElement() || reader.name() == u"a") {
            continue;
        }
        const QXmlStreamAttributes attributes = reader.attributes();
        for (const QXmlStreamAttribute &attribute : attributes) {
            const QStringView value = attribute.value().trimmed();
            if (attribute.name() != u"href" || value.isEmpty() || value.startsWith(u'#')) {
                continue;
            }
            const qsizetype comma = value.indexOf(u',');
            const bool inside = value.startsWith(u"data:") && comma > 0 && value.first(comma).endsWith(u";base64");
            if (!inside || fileFormat(QByteArray::fromBase64(value.sliced(comma + 1).toLatin1())).isEmpty()) {
                return true;
            }
        }
    }
    return reader.hasError();
}

}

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

    if (isPlaceholder()) {
        paintPlaceholder(painter);
    } else {
        painter.drawImage(m_image.rect(), m_image, m_image.rect());
    }
    painter.setTransform(oldTransform);
}

// A crossed frame, seen on light and dark pages.
void Image::paintPlaceholder(QPainter &painter) const
{
    const QRectF area(QPointF(0, 0), QSizeF(m_placeholder));
    QPen pen(Qt::gray, 1.0);
    pen.setCosmetic(true); // as thin however large the picture is
    painter.save();
    painter.fillRect(area, QColor(128, 128, 128, 48));
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(area);
    painter.drawLine(area.topLeft(), area.bottomRight());
    painter.drawLine(area.bottomLeft(), area.topRight());
    painter.restore();
}

void Image::toXml(QXmlStreamWriter &writer) const
{
    if (!m_missing.isEmpty()) {
        toXml(writer, m_missing); // all there is of it
        return;
    }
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

bool Image::fromXml(QXmlStreamReader &reader)
{
    QXmlStreamAttributes attributes = reader.attributes();
    QString elementText = reader.readElementText(QXmlStreamReader::SkipChildElements);
    if (const QByteArray data = QByteArray::fromBase64(elementText.toLatin1()); !data.isEmpty() && !loadFromData(data)) {
        keepUnreadable(data);
    }
    return readPlacement(attributes);
}

bool Image::readPlacement(const QXmlStreamAttributes &attributes)
{
    m_transform = QTransform();
    if (!attributes.hasAttribute(QLatin1String("matrix"))) {
        return true;
    }
    const std::optional<QTransform> read = QInk::stringToTransform(attributes.value(QLatin1String("matrix")));
    if (!read || !QInk::isWithinReach(read->mapRect(QRectF(QPointF(0, 0), QSizeF(size()))))) {
        return false;
    }
    m_transform = *read;
    return true;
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
        if (!m_image.save(&buffer, "PNG")) {
            return QByteArray(); // the writer fails, rather than leave the picture out
        }
        m_file->png = png;
        m_file->imageKey = m_image.cacheKey();
    }
    return m_file->png;
}

QString Image::entryName() const
{
    const QByteArray data = fileData();
    if (data.isEmpty()) {
        return m_missing;
    }
    const std::lock_guard lock(m_file->mutex);
    // The same bytes, not only equal ones: kept here, they cannot be freed and their place reused.
    if (m_file->named.constData() != data.constData() || m_file->named.size() != data.size()) {
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        m_file->name = QStringLiteral("images/") + hash + (isJpeg(data) ? QStringLiteral(".jpg") : isPng(data) ? QStringLiteral(".png") : QString());
        m_file->named = data;
    }
    return m_file->name;
}

bool Image::fits(QSize size)
{
    return qint64(size.width()) * size.height() <= MaxPixels && size.width() <= MaxSide && size.height() <= MaxSide;
}

QSize Image::fittedSize(QSize size)
{
    if (size.isEmpty() || fits(size)) {
        return size;
    }
    const qreal width = size.width();
    const qreal height = size.height();
    // The longer side first: what is left of the other may bring the pixels within the limit.
    const qreal bySide = std::min(1.0, MaxSide / std::max(width, height));
    const qreal byPixels = std::min(1.0, std::sqrt(qreal(MaxPixels) / (width * height)));
    const qreal scale = std::min(bySide, byPixels);
    const auto scaled = [scale](qreal side) {
        return std::max(1, qFloor(side * scale + 1e-6)); // a whole number, but for rounding, is one
    };
    return QSize(scaled(width), scaled(height));
}

QImage Image::fitted(const QImage &image)
{
    return fits(image.size()) ? image : image.scaled(fittedSize(image.size()), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

qint64 Image::pixelBytes(const QByteArray &data)
{
    const QByteArray format = fileFormat(data);
    if (format.isEmpty()) {
        return 0;
    }
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, format);
    const QSize size = fittedSize(reader.size()); // no more is ever kept, whatever the header says
    if (size.isEmpty()) {
        return 0;
    }
    const QImage::Format pixels = reader.imageFormat();
    const int depth = pixels == QImage::Format_Invalid ? 32 : QImage::toPixelFormat(pixels).bitsPerPixel();
    return (qint64(size.width()) * depth + 31) / 32 * 4 * size.height(); // lines of whole 32 bits, as QImage's
}

bool Image::loadFromData(const QByteArray &data)
{
    const QByteArray format = fileFormat(data);
    if (format.isEmpty()) {
        return false;
    }
    allowLargePictures();
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, format);
    if (!fits(reader.size())) {
        return false;
    }
    const QImage image = reader.read();
    if (image.isNull()) {
        return false;
    }
    m_image = image;
    m_data = data;
    return true;
}

Image::Loaded Image::loadFitted(const QByteArray &data)
{
    if (loadFromData(data)) {
        return Loaded::AsItIs;
    }
    return fileFormat(data).isEmpty() ? Loaded::No : loadAny(data);
}

Image::Loaded Image::loadAny(const QByteArray &data)
{
    allowLargePictures();
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QByteArray format = reader.format();
    if (format.startsWith("svg") && namesOtherFiles(data)) {
        return Loaded::No;
    }
    const QSize size = reader.size();
    if (size.isValid() && !fits(size)) {
        reader.setScaledSize(fittedSize(size)); // a JPEG is decoded no larger than needed
    }
    const QImage read = reader.read();
    if (read.isNull()) {
        return Loaded::No;
    }
    const bool smaller = (size.isValid() && !fits(size)) || !fits(read.size());
    const QImage image = fitted(read);
    // A photo stays a JPEG: as a PNG it would be many times the size.
    if (smaller && isJpeg(data)) {
        constexpr int Quality = 92;
        QByteArray jpeg;
        QBuffer output(&jpeg);
        output.open(QIODevice::WriteOnly);
        if (image.save(&output, "JPEG", Quality) && loadFromData(jpeg)) {
            return Loaded::MadeSmaller;
        }
    }
    m_image = image;
    m_data = QByteArray(); // a PNG of it is written: only PNG and JPEG are read on every computer
    return smaller ? Loaded::MadeSmaller : Loaded::AsItIs;
}

Image::Loaded Image::loadDropped(const QByteArray &data)
{
    const Loaded loaded = loadFromData(data) ? Loaded::AsItIs : loadAny(data);
    if (loaded == Loaded::No) {
        return loaded;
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
    return loaded;
}

void Image::keepUnreadable(const QByteArray &data)
{
    m_image = QImage();
    m_data = data;
    m_missing.clear();
    // Its matrix is by its pixels: the placeholder lies where the picture did, if its header says.
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    const QByteArray format = fileFormat(data);
    const QSize size = format.isEmpty() ? QSize() : QImageReader(&buffer, format).size();
    m_placeholder = size.isEmpty() ? UnknownSize : size.boundedTo(QSize(MaxSide, MaxSide));
}

void Image::keepMissing(const QString &entryName)
{
    m_image = QImage();
    m_data.clear();
    m_missing = entryName;
    m_placeholder = UnknownSize;
}

bool Image::isPlaceholder() const
{
    return m_image.isNull() && !m_placeholder.isEmpty();
}

QSize Image::size() const
{
    return isPlaceholder() ? m_placeholder : m_image.size();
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
    QRectF rect(QPointF(0, 0), QSizeF(size()));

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
