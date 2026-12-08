// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef IMAGE_H
#define IMAGE_H

#include "core/model/element.h"

namespace QInkDoc
{

class Image : public Element
{
public:
    explicit Image(QPointF position);

    void paint(QPainter &painter, qreal zoom, bool last = false) override;
    void toXml(QXmlStreamWriter &writer) override;
    void fromXml(QXmlStreamReader &reader) override;
    std::unique_ptr<Element> clone() const override;
    bool containedInPolygon(QPolygonF selectionPolygon) override;
    void transform(QTransform transform) override;
    std::optional<qreal> angle() const override;
    QPolygonF boundingPolygon() const;
    QRectF boundingRect() const override;

    // Reads the picture from file data in a format Qt reads; false, changing nothing, if it cannot.
    bool loadFromData(const QByteArray &data);

    // The picture as a file: m_data, or, for a picture without it (pasted, dropped), PNG encoded
    // once and kept in m_data, so that later saves reuse it. Empty for a picture with no pixels.
    const QByteArray &fileData();
    // Its name in a .qink container: "images/" and the SHA-256 of fileData() in hex, with ".jpg"
    // for JPEG data and ".png" otherwise. A picture never changes, so its name never does.
    // Empty for a picture with no pixels.
    QString entryName();
    // <image src="..." matrix="..."/>: the picture named, its data written as entryName.
    void toXml(QXmlStreamWriter &writer, const QString &entryName) const;
    // Its matrix, from the attributes of an <image> element.
    void readPlacement(const QXmlStreamAttributes &attributes);

    QImage m_image;
    QTransform m_transform;
    // The PNG or JPEG data the picture was read from, saved as it is, so that saving never
    // compresses it again. Empty at first for other pictures, such as pasted ones: they are encoded
    // as PNG, which keeps every pixel, when first saved (fileData()), and keep that data.
    QByteArray m_data;
};

}

#endif // IMAGE_H
