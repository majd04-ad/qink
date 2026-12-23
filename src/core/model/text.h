// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TEXT_H
#define TEXT_H

#include "core/model/element.h"

namespace QInkDoc
{

class Text : public Element
{
public:
    Text();

    void paint(QPainter &painter, qreal zoom, bool last = false) const override;
    void toXml(QXmlStreamWriter &writer) const override;
    void fromXml(QXmlStreamReader &reader) override;
    std::unique_ptr<Element> clone() const override;
    bool containedInPolygon(QPolygonF selectionPolygon) const override;
    void transform(QTransform transform) override;
    std::optional<qreal> angle() const override;
    QRectF boundingRect() const override;

    QString m_text;
    QColor m_color;
    QTransform m_transform;
    QFont m_font;
    QRectF textRect() const;
    QPolygonF boundingPolygon() const;

    // A text's point size is in page units, as in a PDF: a text of 12 points is 12 units high at
    // zoom 1. A font's points become pixels at the paint device's DPI (96 on Linux and Windows
    // screens, 72 on macOS and in PDFs), so this gives the font to use on a device of that DPI.
    static QFont fontForDpi(const QFont &font, qreal dpi);
};

}

#endif // TEXT_H
