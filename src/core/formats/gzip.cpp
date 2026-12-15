// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/gzip.h"

#include <QFile>
#include <QSaveFile>

#include <algorithm>
#include <array>
#include <limits>

#include <zlib.h>

namespace QInkDoc
{

namespace
{

// A 32 KiB window, plus 16 to make zlib read and write a gzip header instead of a zlib one.
constexpr int GzipWindowBits = 15 + 16;
constexpr int DefaultMemLevel = 8;
constexpr qsizetype ChunkSize = 32 * 1024;

// zlib takes a non-const pointer to its input, but never writes through it.
Bytef *zlibInput(const QByteArray &data)
{
    return reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
}

bool fitsInZlib(const QByteArray &data)
{
    return data.size() <= qsizetype(std::numeric_limits<uInt>::max());
}

}

QByteArray gzipCompress(const QByteArray &data)
{
    return gzipCompress(data, {});
}

QByteArray gzipCompress(const QByteArray &data, const std::function<bool(qreal done)> &keepGoing)
{
    if (data.isEmpty() || !fitsInZlib(data)) {
        return {};
    }

    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, GzipWindowBits, DefaultMemLevel, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }

    // zlib's output depends on how the input is split up. Feeding it ChunkSize bytes at a time,
    // as MrWriter always has, keeps saved files byte-identical to those of earlier versions.
    QByteArray compressed;
    std::array<char, ChunkSize> chunk;
    stream.next_in = zlibInput(data);
    qsizetype remaining = data.size();
    int result = Z_OK;
    // keepGoing is told every this many bytes taken in.
    constexpr qsizetype TellEvery = 1 << 20;
    qsizetype told = 0;
    while (result == Z_OK) {
        if (stream.avail_in == 0 && remaining > 0) {
            const qsizetype taken = data.size() - remaining;
            if (keepGoing && taken - told >= TellEvery) {
                told = taken;
                if (!keepGoing(qreal(taken) / qreal(data.size()))) {
                    deflateEnd(&stream);
                    return {};
                }
            }
            stream.avail_in = uInt(std::min<qsizetype>(remaining, ChunkSize));
            remaining -= stream.avail_in;
        }
        stream.next_out = reinterpret_cast<Bytef *>(chunk.data());
        stream.avail_out = uInt(chunk.size());
        result = deflate(&stream, remaining == 0 ? Z_FINISH : Z_NO_FLUSH);
        compressed.append(chunk.data(), qsizetype(chunk.size() - stream.avail_out));
    }
    deflateEnd(&stream);

    return result == Z_STREAM_END ? compressed : QByteArray();
}

std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize)
{
    return gzipDecompress(data, maxSize, {});
}

std::optional<QByteArray> gzipDecompress(const QByteArray &data, qsizetype maxSize, const std::function<bool(qint64 unpacked)> &keepGoing)
{
    if (data.isEmpty()) {
        return QByteArray();
    }
    if (!fitsInZlib(data)) {
        return std::nullopt;
    }

    z_stream stream{};
    if (inflateInit2(&stream, GzipWindowBits) != Z_OK) {
        return std::nullopt;
    }
    stream.next_in = zlibInput(data);
    stream.avail_in = uInt(data.size());

    // The decompressed size is unknown, so decompress a chunk at a time until the stream ends.
    // Any other result is an error: corrupt data, or Z_BUF_ERROR when the input ends early.
    // Going past maxSize ends it too, before a few bytes can fill the memory.
    QByteArray decompressed;
    std::array<char, ChunkSize> chunk;
    int result = Z_OK;
    bool tooLarge = false;
    while (result == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(chunk.data());
        stream.avail_out = uInt(chunk.size());
        result = inflate(&stream, Z_NO_FLUSH);
        decompressed.append(chunk.data(), qsizetype(chunk.size() - stream.avail_out));
        if (decompressed.size() > maxSize || (keepGoing && !keepGoing(decompressed.size()))) {
            tooLarge = true;
            break;
        }
    }
    inflateEnd(&stream);

    if (tooLarge || result != Z_STREAM_END) {
        return std::nullopt;
    }
    return decompressed;
}

bool writeGzipFile(const QString &fileName, const QByteArray &data)
{
    const QByteArray compressed = gzipCompress(data);
    return !compressed.isEmpty() && writeFileSafely(fileName, compressed);
}

bool writeFileSafely(const QString &fileName, const QByteArray &data)
{
    QSaveFile file(fileName);
    // Where no file can be made next to it to write first, as in a folder that is read-only for
    // all but this file, the file is written in place, as it always was.
    file.setDirectWriteFallback(true);
    // Flushed here: on a file written in place, commit() of Qt 6.8 and older ignores a failed flush.
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush() && file.commit();
}

std::optional<QByteArray> readXmlCounted(const QByteArray &content, SizeLimit::Gate &gate, qint64 other)
{
    if (!content.startsWith("\x1f\x8b")) {
        if (!gate.allow({content.size(), other})) {
            return std::nullopt;
        }
        return content;
    }
    return gzipDecompress(content, std::numeric_limits<qsizetype>::max(), [&gate, other](qint64 unpacked) {
        return gate.allow({unpacked, other});
    });
}

std::optional<QByteArray> readFileCounted(const QString &fileName, SizeLimit::Gate &gate)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const qint64 size = file.size();
    const QByteArray start = file.peek(4);
    const bool packed = start.startsWith("\x1f\x8b") || start.startsWith("PK\x03\x04");
    if (!packed) {
        if (!gate.allow({size, 0})) {
            return std::nullopt;
        }
    } else if (size > SizeLimit::stopAbove() && !gate.allow({0, size})) {
        return std::nullopt; // what it unpacks to is more still
    }
    return file.readAll();
}

}
