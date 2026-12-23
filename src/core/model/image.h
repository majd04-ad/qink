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
    bool fromXml(QXmlStreamReader &reader) override;
    std::unique_ptr<Element> clone() const override;
    bool containedInPolygon(QPolygonF selectionPolygon) const override;
    void transform(QTransform transform) override;
    std::optional<qreal> angle() const override;
    QPolygonF boundingPolygon() const;
    QRectF boundingRect() const override;

    // The largest picture a document holds, for writing and reading alike (ADR 0046): as many
    // pixels as 8,192 by 8,192, and neither side longer than libjpeg writes.
    static constexpr qint64 MaxPixels = qint64(1) << 26;
    static constexpr int MaxSide = 65500;
    static bool fits(QSize size);
    // The size a picture past the limit is made smaller to; size itself within it.
    static QSize fittedSize(QSize size);
    static QImage fitted(const QImage &image);
    // The memory the pixels of a PNG or JPEG file take, by its header, made smaller to the limit; 0
    // for other data.
    static qint64 pixelBytes(const QByteArray &data);

    // Reads the picture from the data of a PNG or JPEG file, whatever else Qt could read: false,
    // changing nothing, for other data, a damaged file or a picture past the limit.
    bool loadFromData(const QByteArray &data);
    enum class Loaded {
        No, // unreadable: nothing changed
        AsItIs,
        MadeSmaller, // to the limit
    };
    // As loadFromData(), but a picture past the limit is made smaller.
    Loaded loadFitted(const QByteArray &data);
    // A picture's file dropped on the canvas, in any format Qt reads: as loadFitted(), and a photo
    // its camera stored turned or mirrored, saying so in its EXIF, is placed upright. An SVG that
    // names other files is not read: Qt would draw them into the picture.
    Loaded loadDropped(const QByteArray &data);

    // A picture of a file that cannot be shown: a placeholder is, and the file keeps the picture's
    // data as it came, or, with none at hand, its name.
    void keepUnreadable(const QByteArray &data);
    void keepMissing(const QString &entryName);
    bool isPlaceholder() const;
    // The picture's pixels, or a placeholder's.
    QSize size() const;

    // The picture as a file: m_data, or, for a picture without it (pasted, dropped), PNG encoded
    // once, at its first save, and kept for the picture and its copies, also those made before,
    // as undo keeps. Empty for a missing picture, one with nothing in it, and one that cannot be
    // encoded. Safe to call from another thread.
    QByteArray fileData() const;
    // Its name in a .qink container: "images/" and the SHA-256 of fileData() in hex, with ".png" or
    // ".jpg" for those, worked out once. A picture never changes, so its name never does. A missing
    // picture's is the one it had; empty where fileData() is otherwise.
    QString entryName() const;
    // <image src="..." matrix="..."/>: the picture named, its data written as entryName.
    void toXml(QXmlStreamWriter &writer, const QString &entryName) const;
    // Its matrix, from the attributes of an <image> element, once its pixels are read. False if it
    // cannot be used: the picture then lies at the page's top left, as large as it is.
    bool readPlacement(const QXmlStreamAttributes &attributes);

    QImage m_image;
    QTransform m_transform;
    // The PNG or JPEG data the picture was read from, saved as it is, so that saving never
    // compresses it again. Empty for other pictures, such as pasted ones: they are saved as PNG,
    // which keeps every pixel (fileData()).
    QByteArray m_data;

private:
    void paintPlaceholder(QPainter &painter) const;
    // Reads data in any format Qt reads, made smaller to the limit.
    Loaded loadAny(const QByteArray &data);

    QSize m_placeholder; // its size in pixels; empty for a picture that is shown
    QString m_missing; // the entry a missing picture was named by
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
