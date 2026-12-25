// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/container.h"
#include "core/logging.h"

#include <QBuffer>
#include <QScopeGuard>

#include <zip.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <exception>
#include <limits>

namespace QInkDoc::Container
{

namespace
{

constexpr qsizetype ChunkSize = 64 * 1024;

// What one archive's writing shares. libzip is C: an exception must not pass through it, so it is
// kept here, and thrown on once libzip has returned.
struct Writing {
    QIODevice *out;
    std::exception_ptr thrown;
    LoadProgress *progress = nullptr;
    qsizetype making = 0; // entries still being made, which report how far they are themselves
};

struct EntrySource {
    const Entry *entry;
    Writing *writing;
    QByteArray piece = {};
    qsizetype at = 0;
    bool ended = false;
    zip_error_t error{};
};

zip_int64_t readPieces(void *state, void *data, zip_uint64_t length, zip_source_cmd_t command)
{
    auto *source = static_cast<EntrySource *>(state);
    switch (command) {
    case ZIP_SOURCE_OPEN:
    case ZIP_SOURCE_CLOSE:
        return 0;
    case ZIP_SOURCE_READ:
        if (source->at == source->piece.size() && !source->ended) {
            std::optional<QByteArray> next;
            try {
                next = source->entry->next();
            } catch (...) {
                source->writing->thrown = std::current_exception();
            }
            if (!next) {
                zip_error_set(&source->error, ZIP_ER_CANCELLED, 0);
                return -1;
            }
            if (next->isEmpty()) {
                source->ended = true;
                --source->writing->making;
            }
            source->piece = std::move(*next);
            source->at = 0;
        }
        {
            const auto some = std::min<zip_uint64_t>(length, zip_uint64_t(source->piece.size() - source->at));
            std::copy_n(source->piece.constData() + source->at, some, static_cast<char *>(data));
            source->at += qsizetype(some);
            return zip_int64_t(some);
        }
    case ZIP_SOURCE_STAT: // its size is not known yet: libzip counts it, and fills it in afterwards
        zip_stat_init(static_cast<zip_stat_t *>(data));
        return sizeof(zip_stat_t);
    case ZIP_SOURCE_ERROR:
        return zip_error_to_data(&source->error, data, length);
    case ZIP_SOURCE_FREE:
        zip_error_fini(&source->error);
        delete source;
        return 0;
    case ZIP_SOURCE_SUPPORTS:
        return zip_source_make_command_bitmap(ZIP_SOURCE_OPEN, ZIP_SOURCE_READ, ZIP_SOURCE_CLOSE, ZIP_SOURCE_STAT, ZIP_SOURCE_ERROR, ZIP_SOURCE_FREE, -1);
    default:
        return -1;
    }
}

zip_source_t *sourceOf(zip_t *zip, const Entry &entry, Writing &writing)
{
    if (!entry.next) {
        return zip_source_buffer(zip, entry.data.constData(), zip_uint64_t(entry.data.size()), 0);
    }
    auto state = std::make_unique<EntrySource>(EntrySource{&entry, &writing});
    zip_error_init(&state->error);
    zip_source_t *source = zip_source_function(zip, readPieces, state.get());
    if (source) {
        state.release(); // the source's: freed with it
    }
    return source;
}

// The archive as libzip writes it, to a device. libzip asks for a source that could be read as
// well; a new archive (ZIP_TRUNCATE) is never read.
zip_int64_t writeArchive(void *state, void *data, zip_uint64_t length, zip_source_cmd_t command)
{
    auto *writing = static_cast<Writing *>(state);
    switch (command) {
    case ZIP_SOURCE_OPEN:
    case ZIP_SOURCE_CLOSE:
    case ZIP_SOURCE_BEGIN_WRITE:
    case ZIP_SOURCE_COMMIT_WRITE:
    case ZIP_SOURCE_ROLLBACK_WRITE:
    case ZIP_SOURCE_FREE:
        return 0;
    case ZIP_SOURCE_WRITE:
        try {
            return writing->out->write(static_cast<const char *>(data), qint64(length));
        } catch (...) {
            writing->thrown = std::current_exception();
            return -1;
        }
    case ZIP_SOURCE_TELL_WRITE:
        return writing->out->pos();
    case ZIP_SOURCE_SEEK_WRITE: {
        const zip_int64_t to = zip_source_seek_compute_offset(zip_uint64_t(writing->out->pos()), zip_uint64_t(writing->out->size()), data, length, nullptr);
        return to >= 0 && writing->out->seek(to) ? 0 : -1;
    }
    case ZIP_SOURCE_STAT:
        zip_stat_init(static_cast<zip_stat_t *>(data));
        return sizeof(zip_stat_t);
    case ZIP_SOURCE_ERROR: {
        zip_error_t error;
        zip_error_init_with_code(&error, ZIP_ER_WRITE);
        return zip_error_to_data(&error, data, length);
    }
    case ZIP_SOURCE_SUPPORTS:
        return ZIP_SOURCE_SUPPORTS_WRITABLE;
    default:
        return -1;
    }
}

}

bool isKnown(QStringView name)
{
    return name == u"mimetype" || name == u"document.xml" || name.startsWith(u"images/") || name.startsWith(u"pdfs/");
}

std::optional<QByteArray> build(const std::vector<Entry> &entries, LoadProgress *progress)
{
    QBuffer archive;
    archive.open(QIODevice::WriteOnly);
    return write(archive, entries, progress) ? std::optional(archive.data()) : std::nullopt;
}

bool write(QIODevice &out, const std::vector<Entry> &entries, LoadProgress *progress)
{
    if (qsizetype(entries.size()) > MaxEntries) {
        qCWarning(lcDocument) << "A ZIP archive of more than" << MaxEntries << "entries is not written: it could not be read";
        return false;
    }
    Writing writing{&out, nullptr, progress, std::ranges::count_if(entries, [](const Entry &entry) {
                        return bool(entry.next);
                    })};
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t *archive = zip_source_function_create(writeArchive, &writing, &error);
    zip_t *zip = archive ? zip_open_from_source(archive, ZIP_CREATE | ZIP_TRUNCATE, &error) : nullptr;
    if (!zip) {
        qCWarning(lcDocument) << "Could not make a ZIP archive:" << zip_error_strerror(&error);
        if (archive) {
            zip_source_free(archive);
        }
        zip_error_fini(&error);
        return false;
    }
    zip_error_fini(&error);
    // zlib's normal level: libzip's default (0) is its slowest, 9, three times as slow on large
    // documents for files 1% smaller.
    constexpr zip_uint32_t DeflateLevel = 6;
    bool added = true;
    for (const Entry &entry : entries) {
        // The entry's bytes are read at zip_close: entries outlives it.
        zip_source_t *source = sourceOf(zip, entry, writing);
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
                auto *archiving = static_cast<Writing *>(state);
                if (archiving->making > 0 || archiving->thrown) {
                    return;
                }
                try {
                    archiving->progress->report(fraction);
                } catch (...) {
                    archiving->thrown = std::current_exception();
                }
            },
            nullptr,
            &writing);
        zip_register_cancel_callback_with_state(
            zip,
            [](zip_t *, void *state) {
                return static_cast<LoadProgress *>(state)->cancelled() ? 1 : 0;
            },
            nullptr,
            progress);
    }
    if (!added || zip_close(zip) < 0) {
        if (!writing.thrown && (!progress || (!progress->cancelled() && !progress->stoppedForSize))) {
            qCWarning(lcDocument) << "Could not write a ZIP archive:" << zip_strerror(zip);
        }
        zip_discard(zip);
        if (writing.thrown) {
            std::rethrow_exception(writing.thrown);
        }
        return false;
    }
    return true;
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
