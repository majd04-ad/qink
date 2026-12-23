// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef IMAGE_H
#define IMAGE_H

#include "core/model/element.h"

#include <memory>
#include <mutex>

namespace QInkDoc
{

class Image : public Element
{
public:
    explicit Image(QPointF position);

    void paint(QPainter &painter, qreal zoom, bool last = false) const override;
    void toXml(QXmlStreamWriter &writer) const override;
    void fromXml(QXmlStreamReader &reader) override;
    std::unique_ptr<Element> clone() const override;
    bool containedInPolygon(QPolygonF selectionPolygon) const override;
    void transform(QTransform transform) override;
    std::optional<qreal> angle() const override;
    QPolygonF boundingPolygon() const;
    QRectF boundingRect() const override;

    // Reads the picture from file data in a format Qt reads; false, changing nothing, if it cannot.
    bool loadFromData(const QByteArray &data);
    // A picture's file dropped on the canvas: loadFromData(), and a photo its camera stored turned
    // or mirrored, saying so in its EXIF, is placed upright.
    bool loadDropped(const QByteArray &data);

    // The picture as a file: m_data, or, for a picture without it (pasted, dropped), PNG encoded
    // once, at its first save, and kept for the picture and its copies, also those made before,
    // as undo keeps. Empty for a picture with no pixels. Safe to call from another thread.
    QByteArray fileData() const;
    // Its name in a .qink container: "images/" and the SHA-256 of fileData() in hex, with ".jpg"
    // for JPEG data and ".png" otherwise, worked out once. A picture never changes, so its name
    // never does. Empty for a picture with no pixels.
    QString entryName() const;
    // <image src="..." matrix="..."/>: the picture named, its data written as entryName.
    void toXml(QXmlStreamWriter &writer, const QString &entryName) const;
    // Its matrix, from the attributes of an <image> element.
    void readPlacement(const QXmlStreamAttributes &attributes);

    QImage m_image;
    QTransform m_transform;
    // The PNG or JPEG data the picture was read from, saved as it is, so that saving never
    // compresses it again. Empty for other pictures, such as pasted ones: they are saved as PNG,
    // which keeps every pixel (fileData()).
    QByteArray m_data;

private:
    // What fileData() and entryName() worked out, shared by a picture and its copies. Each part
    // remembers what it was made from, so that a copy given another picture does not use it.
    struct FileCache {
        std::mutex mutex;
        qint64 imageKey = 0; // QImage::cacheKey() of the picture png was encoded from
        QByteArray png;
        QByteArray named; // the data name was worked out from
        QString name;
    };
    std::shared_ptr<FileCache> m_file = std::make_shared<FileCache>();
};

}

#endif // IMAGE_H
