// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GZIP_H
#define GZIP_H

#include <QByteArray>
#include <QString>

#include <optional>

namespace QInkDoc
{

// Compresses data into a gzip stream. Empty data stays empty; an empty result
// for non-empty data means zlib failed.
QByteArray gzipCompress(const QByteArray &data);

// The most gzipDecompress unpacks by default: 1 GiB, far more than any real document.
constexpr qsizetype MaxDecompressedSize = qsizetype(1024) * 1024 * 1024;

// Decompresses the first gzip stream in data and ignores anything after it.
// Empty data stays empty. Returns std::nullopt if the stream is invalid or
// incomplete, or if it unpacks to more than maxSize bytes.
std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize = MaxDecompressedSize);

// Writes data to a file. The file is replaced only once all of it is written, so that a save that
// fails, as on a full disk, leaves the file as it was; where no file can be made beside it, it is
// written in place. False if it could not be written.
bool writeFileSafely(const QString &fileName, const QByteArray &data);

// Writes data, gzipped, to a file. The file is replaced only once all of it is written, so that a
// save that fails, as on a full disk, leaves the file as it was. False if it could not be written.
bool writeGzipFile(const QString &fileName, const QByteArray &data);

}

#endif // GZIP_H
