// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/gzip.h"
#include "core/formats/safewrite.h"

#include <QBuffer>
#include <QFile>
#include <QScopeGuard>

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

struct GzipDevice::State {
    z_stream stream{};
    bool sound = false;
    QByteArray chunk; // not yet compressed
    QIODevice *out = nullptr;
    qint64 in = 0;
};

GzipDevice::GzipDevice(QIODevice &out)
    : m_state(std::make_unique<State>())
{
    m_state->out = &out;
    m_state->sound = deflateInit2(&m_state->stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, GzipWindowBits, DefaultMemLevel, Z_DEFAULT_STRATEGY) == Z_OK;
    m_state->chunk.reserve(ChunkSize);
    open(QIODevice::WriteOnly | QIODevice::Unbuffered);
}

GzipDevice::~GzipDevice()
{
    deflateEnd(&m_state->stream);
}

qint64 GzipDevice::bytesIn() const
{
    return m_state->in + m_state->chunk.size(); // those not yet compressed too
}

qint64 GzipDevice::readData(char *, qint64)
{
    return -1;
}

qint64 GzipDevice::writeData(const char *data, qint64 size)
{
    if (!m_state->sound) {
        return -1;
    }
    // zlib's output depends on how the input is split up. Feeding it ChunkSize bytes at a time,
    // as MrWriter always has, keeps saved files byte-identical to those of earlier versions.
    for (qint64 taken = 0; taken < size;) {
        const qint64 some = std::min<qint64>(size - taken, ChunkSize - m_state->chunk.size());
        m_state->chunk.append(data + taken, some);
        taken += some;
        if (m_state->chunk.size() == ChunkSize && !deflateChunk(false)) {
            return -1;
        }
    }
    return size;
}

bool GzipDevice::deflateChunk(bool last)
{
    State &s = *m_state;
    s.stream.next_in = zlibInput(s.chunk);
    s.stream.avail_in = uInt(s.chunk.size());
    s.in += s.chunk.size();
    std::array<char, ChunkSize> made;
    int result = Z_OK;
    do {
        s.stream.next_out = reinterpret_cast<Bytef *>(made.data());
        s.stream.avail_out = uInt(made.size());
        result = s.sound ? deflate(&s.stream, last ? Z_FINISH : Z_NO_FLUSH) : Z_STREAM_ERROR;
        const qint64 size = qint64(made.size() - s.stream.avail_out);
        if (size > 0 && s.out->write(made.data(), size) != size) {
            result = Z_ERRNO;
        }
    } while (result == Z_OK && (last || s.stream.avail_in > 0));
    s.chunk.resize(0); // it keeps its memory
    s.sound = result == (last ? Z_STREAM_END : Z_OK);
    return s.sound;
}

bool GzipDevice::finish()
{
    return deflateChunk(true);
}

QByteArray gzipCompress(const QByteArray &data)
{
    if (data.isEmpty()) {
        return {};
    }
    QBuffer compressed;
    compressed.open(QIODevice::WriteOnly);
    GzipDevice device(compressed);
    return device.write(data) == data.size() && device.finish() ? compressed.data() : QByteArray();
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
    const auto end = qScopeGuard([&stream] {
        inflateEnd(&stream);
    });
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
    if (tooLarge || result != Z_STREAM_END) {
        return std::nullopt;
    }
    return decompressed;
}

bool gunzipFile(QIODevice &file, const std::function<bool(QByteArrayView unpacked)> &take)
{
    std::array<char, ChunkSize> packed;
    qint64 size = file.read(packed.data(), ChunkSize);
    if (!QByteArrayView(packed.data(), std::max<qint64>(size, 0)).startsWith("\x1f\x8b")) {
        for (; size > 0; size = file.read(packed.data(), ChunkSize)) {
            if (!take(QByteArrayView(packed.data(), size))) {
                return false;
            }
        }
        return size == 0;
    }
    z_stream stream{};
    if (inflateInit2(&stream, GzipWindowBits) != Z_OK) {
        return false;
    }
    const auto end = qScopeGuard([&stream] {
        inflateEnd(&stream);
    });
    std::array<char, ChunkSize> unpacked;
    for (; size > 0; size = file.read(packed.data(), ChunkSize)) {
        stream.next_in = reinterpret_cast<Bytef *>(packed.data());
        stream.avail_in = uInt(size);
        do {
            stream.next_out = reinterpret_cast<Bytef *>(unpacked.data());
            stream.avail_out = uInt(unpacked.size());
            const int result = inflate(&stream, Z_NO_FLUSH);
            const qsizetype made = qsizetype(unpacked.size() - stream.avail_out);
            if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR) { // Z_BUF_ERROR: it wants more of the file
                return false;
            }
            if (made > 0 && !take(QByteArrayView(unpacked.data(), made))) {
                return false;
            }
            if (result == Z_STREAM_END) {
                return true;
            }
        } while (stream.avail_out == 0);
    }
    return false; // cut off, or it could not be read
}

bool writeGzipFile(const QString &fileName, const QByteArray &data)
{
    const QByteArray compressed = gzipCompress(data);
    return !compressed.isEmpty() && writeFileSafely(fileName, compressed);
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
