// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/text.h"
#include "core/formats/fontattributes.h"
#include "core/formats/numbertext.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/xmltext.h"
#include "core/geometry.h"
#include "core/logging.h"
#include <QImage>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <optional>

namespace QInkDoc
{

namespace
{

// A device of 72 DPI, on which a font's points are pixels: text is measured on it in page units.
const QPaintDevice *pointDevice()
{
    static const QImage device = [] {
        QImage image(1, 1, QImage::Format_ARGB32_Premultiplied);
        image.setDotsPerMeterX(2835); // 72 DPI
        image.setDotsPerMeterY(2835);
        return image;
    }();
    return &device;
}

// font as a font of its own. Copies of a text share their font's insides, which Qt changes as it
// draws with the font (its font engine), unguarded: a page is drawn on several threads at once
// (an export's pieces, the window), so each draws with its own. As setFont() makes it.
QFont unshared(const QFont &font)
{
    QFont own;
    own.fromString(font.toString());
    return own;
}

}

Text::Text()
{
}

void Text::paint(QPainter &painter, qreal zoom, bool last) const
{
    (void)last;

    painter.setPen(m_color);

    QTransform oldTransform = painter.transform();
    QTransform newTransform = QInk::reallyScaleTransform(m_transform, zoom);
    painter.setTransform(newTransform, true);

    painter.setFont(fontForDpi(unshared(m_font), painter.device()->logicalDpiY()));
    qCDebug(lcElements) << "Painting text of" << m_font.pointSizeF() << "points at device point size" << painter.font().pointSizeF();
    painter.drawText(textRect(), m_text);
    painter.setTransform(oldTransform);
}

void Text::toXml(QXmlStreamWriter &writer) const
{
    writer.writeStartElement("text");
    writer.writeAttribute(QXmlStreamAttribute("matrix", QInk::transformToString(m_transform)));
    writer.writeAttribute(QXmlStreamAttribute("color", QInkDoc::toRGBA(m_color.name(QColor::HexArgb))));
    FontAttributes::write(writer, m_font);
    // Cleaned: one character XML cannot hold would fail the whole document.
    writer.writeCharacters(XmlText::cleaned(m_text));
    writer.writeEndElement();
}

bool Text::fromXml(QXmlStreamReader &reader)
{
    QXmlStreamAttributes attributes = reader.attributes();
    // With the words of elements inside it, as a later version may mark parts of a text.
    m_text = reader.readElementText(QXmlStreamReader::IncludeChildElements);

    QStringView color = attributes.value("", "color");
    m_color = stringToColor(color.toString());

    m_font = FontAttributes::read(attributes);
    const QStringView size = attributes.value(QLatin1String("size"));
    bool sound = size.isEmpty() || FontAttributes::isUsableSize(NumberText::read(size));

    m_transform = QTransform();
    if (attributes.hasAttribute(QLatin1String("matrix"))) {
        if (const std::optional<QTransform> read = QInk::stringToTransform(attributes.value(QLatin1String("matrix")))) {
            m_transform = *read;
        } else {
            sound = false; // at the page's top left, where it is seen
        }
        // Measured only where it may matter: measuring text takes long.
        constexpr qreal Large = 100.0;
        if (std::max({std::abs(m_transform.m11()), std::abs(m_transform.m12()), std::abs(m_transform.m21()), std::abs(m_transform.m22())}) > Large
            && !QInk::isWithinReach(boundingRect())) {
            m_transform = QTransform();
            sound = false;
        }
    }
    return sound;
}

std::unique_ptr<Element> Text::clone() const
{
    return std::make_unique<Text>(*this);
}

bool Text::containedInPolygon(QPolygonF selectionPolygon) const
{
    QPolygonF poly = boundingPolygon();

    bool containsText;
    if (QInk::polygonIsClockwise(selectionPolygon)) {
        containsText = selectionPolygon.intersects(poly);
    } else {
        containsText = true;
        for (auto &point : poly) {
            if (!selectionPolygon.containsPoint(point, Qt::OddEvenFill)) {
                containsText = false;
            }
        }
        if (QInk::polygonLinesIntersect(poly, selectionPolygon)) {
            containsText = false;
        }
    }

    return containsText;
}

void Text::transform(QTransform transform)
{
    qCDebug(lcElements) << "Transforming text by" << transform << "from" << m_transform;
    m_transform = m_transform * transform;
}

std::optional<qreal> Text::angle() const
{
    // The direction its matrix turns the element's own x axis to.
    return qRadiansToDegrees(std::atan2(m_transform.m12(), m_transform.m11()));
}

QPolygonF Text::boundingPolygon() const
{
    QRectF rect = textRect();

    QPolygonF poly(rect);
    poly = m_transform.map(poly);

    return poly;
}

QRectF Text::boundingRect() const
{
    QPolygonF poly = boundingPolygon();
    QRectF rect = poly.boundingRect();

    return rect;
}

QFont Text::fontForDpi(const QFont &font, qreal dpi)
{
    QFont scaled = font;
    if (font.pointSizeF() > 0 && dpi > 0) { // a font sized in pixels needs no scaling
        scaled.setPointSizeF(font.pointSizeF() * 72.0 / dpi);
    }
    return scaled;
}

QRectF Text::textRect() const
{
    QFontMetricsF fontMetrics(unshared(m_font), pointDevice());
    return fontMetrics.boundingRect(QRectF(0, 0, 5, 5), Qt::AlignLeft, m_text);
}

}
