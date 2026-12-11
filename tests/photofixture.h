// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PHOTOFIXTURE_H
#define PHOTOFIXTURE_H

#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <QImageWriter>

// A JPEG of the image, its EXIF saying it was stored turned or mirrored as orientation says, as a
// camera writes it: Qt's own writer turns the pixels instead.
inline QByteArray jpegWithOrientation(const QImage &image, int orientation)
{
    QByteArray jpeg;
    QBuffer out(&jpeg);
    out.open(QIODevice::WriteOnly);
    QImageWriter writer(&out, "jpeg");
    writer.setQuality(100);
    if (!writer.write(image)) {
        return QByteArray();
    }
    // An APP1 segment: "Exif", a little-endian TIFF header and one directory of one entry, the
    // orientation (tag 0x0112, a 16-bit value), put right after the JPEG's start.
    const QByteArray tiff = QByteArray("II*\0\x08\0\0\0", 8) + QByteArray("\x01\0", 2) // one entry
        + QByteArray("\x12\x01\x03\0\x01\0\0\0", 8) + char(orientation) + QByteArray(3, '\0') // tag, type, count, value
        + QByteArray(4, '\0'); // no next directory
    const QByteArray body = QByteArray("Exif\0\0", 6) + tiff;
    const int length = int(body.size()) + 2;
    const QByteArray app1 = QByteArray("\xff\xe1", 2) + char(length >> 8) + char(length & 0xff) + body;
    return jpeg.left(2) + app1 + jpeg.mid(2);
}

#endif // PHOTOFIXTURE_H
