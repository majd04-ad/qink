// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GZIP_H
#define GZIP_H

#include "core/formats/sizelimit.h"

#include <QByteArray>
#include <QString>

#include <functional>
#include <optional>

namespace QInkDoc
{

// Compresses data into a gzip stream. Empty data stays empty; an empty result
// for non-empty data means zlib failed.
QByteArray gzipCompress(const QByteArray &data);
// As gzipCompress(data), telling keepGoing every megabyte or so how much of data is compressed
// (0 to 1); empty if keepGoing returns false.
QByteArray gzipCompress(const QByteArray &data, const std::function<bool(qreal done)> &keepGoing);

// The most gzipDecompress unpacks by default: 1 GiB, far more than any real document.
constexpr qsizetype MaxDecompressedSize = qsizetype(1024) * 1024 * 1024;

// Decompresses the first gzip stream in data and ignores anything after it.
// Empty data stays empty. Returns std::nullopt if the stream is invalid or
// incomplete, or if it unpacks to more than maxSize bytes.
std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize = MaxDecompressedSize);
// As above, calling keepGoing with what is unpacked so far after each chunk; false stops it
// (std::nullopt).
std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize, const std::function<bool(qint64 unpacked)> &keepGoing);

// A file's XML: gzipped, as Xournal++ and older QInk write it, or plain. gzip lists no size to
// trust, so what is unpacked is counted against gate as it is unpacked (other: what the document
// holds besides its XML, if known); plain XML counts at its size. std::nullopt if it cannot be
// unpacked or the gate stops it.
std::optional<QByteArray> readXmlCounted(const QByteArray &content, SizeLimit::Gate &gate, qint64 other = 0);

// A file's content, read whole only once its size allows (SizeLimit): plain XML counts at its size
// before it is read, and a packed file (gzip, ZIP) is stopped if its size alone is past the stop.
// std::nullopt if it cannot be read or the gate stops it.
std::optional<QByteArray> readFileCounted(const QString &fileName, SizeLimit::Gate &gate);

// Writes data to a file. The file is replaced only once all of it is written, so that a save that
// fails, as on a full disk, leaves the file as it was; where no file can be made beside it, it is
// written in place. False if it could not be written.
bool writeFileSafely(const QString &fileName, const QByteArray &data);

// Writes data, gzipped, to a file. The file is replaced only once all of it is written, so that a
// save that fails, as on a full disk, leaves the file as it was. False if it could not be written.
bool writeGzipFile(const QString &fileName, const QByteArray &data);

}

#endif // GZIP_H
