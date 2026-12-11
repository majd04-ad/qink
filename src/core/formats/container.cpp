// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/container.h"
#include "core/logging.h"

#include <zip.h>

#include <algorithm>
#include <array>
#include <cstdio>

namespace QInkDoc::Container
{

namespace
{

constexpr qsizetype ChunkSize = 64 * 1024;

// The bytes a source holds, or std::nullopt.
std::optional<QByteArray> sourceBytes(zip_source_t *source)
{
    if (zip_source_open(source) < 0) {
        return std::nullopt;
    }
    QByteArray bytes;
    zip_stat_t stat;
    if (zip_source_stat(source, &stat) == 0 && (stat.valid & ZIP_STAT_SIZE) && stat.size <= zip_uint64_t(MaxDecompressedSize)) {
        bytes.reserve(qsizetype(stat.size));
    }
    std::array<char, ChunkSize> chunk;
    zip_int64_t got = 0;
    while ((got = zip_source_read(source, chunk.data(), chunk.size())) > 0) {
        bytes.append(chunk.data(), qsizetype(got));
    }
    zip_source_close(source);
    if (got < 0) {
        return std::nullopt;
    }
    return bytes;
}

}

std::optional<QByteArray> build(const std::vector<Entry> &entries, LoadProgress *progress)
{
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t *archive = zip_source_buffer_create(nullptr, 0, 0, &error);
    zip_t *zip = archive ? zip_open_from_source(archive, ZIP_TRUNCATE, &error) : nullptr;
    if (!zip) {
        qCWarning(lcDocument) << "Could not make a ZIP archive:" << zip_error_strerror(&error);
        if (archive) {
            zip_source_free(archive);
        }
        zip_error_fini(&error);
        return std::nullopt;
    }
    zip_error_fini(&error);
    // Kept past zip_close, which would free it, to read what was written.
    zip_source_keep(archive);

    bool added = true;
    for (const Entry &entry : entries) {
        // The entry's bytes are read at zip_close: entries outlives it.
        zip_source_t *source = zip_source_buffer(zip, entry.data.constData(), zip_uint64_t(entry.data.size()), 0);
        const zip_int64_t index = source ? zip_file_add(zip, entry.name.toUtf8().constData(), source, ZIP_FL_ENC_UTF_8) : -1;
        if (index < 0) {
            if (source) {
                zip_source_free(source);
            }
            added = false;
            break;
        }
        if (zip_set_file_compression(zip, zip_uint64_t(index), entry.compressed ? ZIP_CM_DEFLATE : ZIP_CM_STORE, 0) < 0) {
            added = false;
            break;
        }
    }
    if (progress) {
        // Called by zip_close as it compresses, every hundredth of the way.
        zip_register_progress_callback_with_state(
            zip,
            0.01,
            [](zip_t *, double fraction, void *state) {
                static_cast<LoadProgress *>(state)->report(fraction);
            },
            nullptr,
            progress);
        zip_register_cancel_callback_with_state(
            zip,
            [](zip_t *, void *state) {
                return static_cast<LoadProgress *>(state)->cancelled() ? 1 : 0;
            },
            nullptr,
            progress);
    }
    if (!added || zip_close(zip) < 0) {
        if (!progress || !progress->cancelled()) {
            qCWarning(lcDocument) << "Could not write a ZIP archive:" << zip_strerror(zip);
        }
        zip_discard(zip);
        zip_source_free(archive);
        return std::nullopt;
    }
    std::optional<QByteArray> bytes = sourceBytes(archive);
    zip_source_free(archive);
    return bytes;
}

bool isZip(QByteArrayView data)
{
    return data.startsWith("PK\x03\x04");
}

Reader::Reader(QByteArray data, qsizetype limit)
    : m_data(std::move(data))
    , m_left(limit)
    , m_limit(limit)
{
}

Reader::~Reader()
{
    if (m_zip) {
        zip_discard(m_zip);
    }
}

std::unique_ptr<Reader> Reader::open(QByteArray data, qsizetype limit)
{
    std::unique_ptr<Reader> reader(new Reader(std::move(data), limit));
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t *source = zip_source_buffer_create(reader->m_data.constData(), zip_uint64_t(reader->m_data.size()), 0, &error);
    reader->m_zip = source ? zip_open_from_source(source, ZIP_RDONLY | ZIP_CHECKCONS, &error) : nullptr;
    if (!reader->m_zip) {
        qCDebug(lcDocument) << "Not a ZIP archive:" << zip_error_strerror(&error);
        if (source) {
            zip_source_free(source);
        }
        zip_error_fini(&error);
        return nullptr;
    }
    zip_error_fini(&error);
    if (zip_get_num_entries(reader->m_zip, 0) > MaxEntries) {
        qCWarning(lcDocument) << "A ZIP archive with more than" << MaxEntries << "entries is not read";
        return nullptr;
    }
    return reader;
}

bool Reader::contains(const QString &name) const
{
    return zip_name_locate(m_zip, name.toUtf8().constData(), 0) >= 0;
}

std::optional<QByteArray> Reader::read(const QString &name)
{
    if (const auto it = m_read.constFind(name); it != m_read.constEnd()) {
        return *it;
    }
    zip_file_t *file = zip_fopen(m_zip, name.toUtf8().constData(), 0);
    if (!file) {
        return std::nullopt;
    }
    const qsizetype most = std::min(m_limit, m_left);
    QByteArray bytes;
    std::array<char, ChunkSize> chunk;
    zip_int64_t got = 0;
    bool tooLarge = false;
    while ((got = zip_fread(file, chunk.data(), chunk.size())) > 0) {
        bytes.append(chunk.data(), qsizetype(got));
        if (bytes.size() > most) {
            tooLarge = true;
            break;
        }
    }
    const bool closed = zip_fclose(file) == 0;
    if (tooLarge) {
        qCWarning(lcDocument) << "The entry" << name << "unpacks to more than" << most << "bytes and is not read";
        return std::nullopt;
    }
    if (got < 0 || !closed) {
        qCDebug(lcDocument) << "The entry" << name << "is damaged";
        return std::nullopt;
    }
    m_left -= bytes.size();
    m_read.insert(name, bytes);
    return bytes;
}

}
