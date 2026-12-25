// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef GZIP_H
#define GZIP_H

#include "core/formats/sizelimit.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QIODevice>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

namespace QInkDoc
{

// Compresses data into a gzip stream. Empty data stays empty; an empty result
// for non-empty data means zlib failed.
QByteArray gzipCompress(const QByteArray &data);

// Compresses what is written to it, as gzip, and passes it on to another device as it comes: a
// document's XML is never held whole, however long it is.
class GzipDevice : public QIODevice
{
public:
    explicit GzipDevice(QIODevice &out);
    ~GzipDevice() override;
    bool finish(); // writes the end; false if zlib or any write failed
    qint64 bytesIn() const; // what was written to it, before compressing

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *data, qint64 size) override;

private:
    bool deflateChunk(bool last);
    struct State;
    std::unique_ptr<State> m_state;
};

// The most gzipDecompress unpacks by default: 1 GiB, far more than any real document.
constexpr qsizetype MaxDecompressedSize = qsizetype(1024) * 1024 * 1024;

// Decompresses the first gzip stream in data and ignores anything after it.
// Empty data stays empty. Returns std::nullopt if the stream is invalid or
// incomplete, or if it unpacks to more than maxSize bytes.
std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize = MaxDecompressedSize);
// As above, calling keepGoing with what is unpacked so far after each chunk; false stops it
// (std::nullopt).
std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize, const std::function<bool(qint64 unpacked)> &keepGoing);

// Reads a device to its end in chunks and gives take what they unpack to, or, of a file not gzipped,
// the chunks as they are. As gzipDecompress(), it stops after the first gzip stream. False if the
// file cannot be read, is damaged or cut off, or take returns false.
bool gunzipFile(QIODevice &file, const std::function<bool(QByteArrayView unpacked)> &take);

// A file's XML: gzipped, as Xournal++ and older QInk write it, or plain. gzip lists no size to
// trust, so what is unpacked is counted against gate as it is unpacked (other: what the document
// holds besides its XML, if known); plain XML counts at its size. std::nullopt if it cannot be
// unpacked or the gate stops it.
std::optional<QByteArray> readXmlCounted(const QByteArray &content, SizeLimit::Gate &gate, qint64 other = 0);

// A file's content, read whole only once its size allows (SizeLimit): plain XML counts at its size
// before it is read, and a packed file (gzip, ZIP) is stopped if its size alone is past the stop.
// std::nullopt if it cannot be read or the gate stops it.
std::optional<QByteArray> readFileCounted(const QString &fileName, SizeLimit::Gate &gate);

// Writes data, gzipped, to a file, as writeFileSafely does. False if it could not be written.
bool writeGzipFile(const QString &fileName, const QByteArray &data);

}

#endif // GZIP_H
