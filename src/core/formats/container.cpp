// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/container.h"
#include "core/logging.h"

#include <QScopeGuard>

#include <zip.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>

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
    const auto close = qScopeGuard([source] {
        zip_source_close(source);
    });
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
    if (got < 0) {
        return std::nullopt;
    }
    return bytes;
}

}

bool isKnown(QStringView name)
{
    return name == u"mimetype" || name == u"document.xml" || name.startsWith(u"images/") || name.startsWith(u"pdfs/");
}

std::optional<QByteArray> build(const std::vector<Entry> &entries, LoadProgress *progress)
{
    if (qsizetype(entries.size()) > MaxEntries) {
        qCWarning(lcDocument) << "A ZIP archive of more than" << MaxEntries << "entries is not written: it could not be read";
        return std::nullopt;
    }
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

    // zlib's normal level: libzip's default (0) is its slowest, 9, three times as slow on large
    // documents for files 1% smaller.
    constexpr zip_uint32_t DeflateLevel = 6;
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
        if (zip_set_file_compression(zip, zip_uint64_t(index), entry.compressed ? ZIP_CM_DEFLATE : ZIP_CM_STORE, DeflateLevel) < 0) {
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
    const auto freeArchive = qScopeGuard([archive] { // also where there is no memory for its bytes
        zip_source_free(archive);
    });
    return sourceBytes(archive);
}

bool isZip(QByteArrayView data)
{
    return data.startsWith("PK\x03\x04");
}

Reader::Reader(QByteArray data)
    : m_data(std::move(data))
{
}

Reader::~Reader()
{
    if (m_zip) {
        zip_discard(m_zip);
    }
}

std::unique_ptr<Reader> Reader::open(QByteArray data)
{
    std::unique_ptr<Reader> reader(new Reader(std::move(data)));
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
    const zip_int64_t count = zip_get_num_entries(reader->m_zip, 0);
    for (zip_int64_t i = 0; i < count; ++i) {
        zip_stat_t stat;
        if (zip_stat_index(reader->m_zip, zip_uint64_t(i), 0, &stat) < 0 || !(stat.valid & ZIP_STAT_SIZE) || !(stat.valid & ZIP_STAT_NAME)) {
            qCWarning(lcDocument) << "A ZIP archive that does not list an entry's size is not read";
            return nullptr;
        }
        if (stat.size > zip_uint64_t(std::numeric_limits<qint64>::max() / SizeLimit::XmlFactor)) {
            qCWarning(lcDocument) << "A ZIP archive listing an entry of" << stat.size << "bytes is not read";
            return nullptr;
        }
        if (!isKnown(QString::fromUtf8(stat.name))) {
            continue;
        }
        const qint64 size = qint64(stat.size);
        if (qstrcmp(stat.name, "document.xml") == 0) {
            reader->m_listed.xml += size;
        } else {
            reader->m_listed.other += size;
        }
        if (reader->m_listed.unpacked() > std::numeric_limits<qint64>::max() / SizeLimit::XmlFactor) {
            qCWarning(lcDocument) << "A ZIP archive listing more bytes than can be counted is not read";
            return nullptr;
        }
    }
    return reader;
}

SizeLimit::Size Reader::listedSize() const
{
    return m_listed;
}

bool Reader::contains(const QString &name) const
{
    return zip_name_locate(m_zip, name.toUtf8().constData(), 0) >= 0;
}

QStringList Reader::names() const
{
    QStringList names;
    const zip_int64_t count = zip_get_num_entries(m_zip, 0);
    for (zip_int64_t i = 0; i < count; ++i) {
        if (const char *name = zip_get_name(m_zip, zip_uint64_t(i), 0)) {
            names.append(QString::fromUtf8(name));
        }
    }
    return names;
}

std::optional<QByteArray> Reader::read(const QString &name)
{
    if (const auto it = m_read.constFind(name); it != m_read.constEnd()) {
        return *it;
    }
    const QByteArray utf8 = name.toUtf8();
    zip_stat_t stat;
    if (zip_stat(m_zip, utf8.constData(), 0, &stat) < 0 || !(stat.valid & ZIP_STAT_SIZE)) {
        return std::nullopt;
    }
    // What else libzip can unpack differs from one build of it to another.
    if (!(stat.valid & ZIP_STAT_COMP_METHOD) || (stat.comp_method != ZIP_CM_STORE && stat.comp_method != ZIP_CM_DEFLATE)) {
        qCWarning(lcDocument) << "The entry" << name << "is neither stored nor deflated and is not read";
        return std::nullopt;
    }
    zip_file_t *file = zip_fopen(m_zip, utf8.constData(), 0);
    if (!file) {
        return std::nullopt;
    }
    auto closeFile = qScopeGuard([file] {
        zip_fclose(file);
    });
    // Its listed size, counted in what libzip unpacks, not taken from it.
    const qint64 most = qint64(stat.size);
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
    closeFile.dismiss();
    const bool closed = zip_fclose(file) == 0;
    if (tooLarge) {
        qCWarning(lcDocument) << "The entry" << name << "unpacks to more than its listed" << most << "bytes and is not read";
        return std::nullopt;
    }
    if (got < 0 || !closed) {
        qCDebug(lcDocument) << "The entry" << name << "is damaged";
        return std::nullopt;
    }
    m_read.insert(name, bytes);
    return bytes;
}

}
