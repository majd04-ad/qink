// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CONTAINER_H
#define CONTAINER_H

#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/sizelimit.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QIODevice;
struct zip;

// ZIP archives in memory, as .qink files are since docversion 6 (ADR 0031): built from named
// entries, and read entry by entry with limits, so that a crafted file cannot fill the memory.
namespace QInkDoc::Container
{

// The content of a .qink file's first entry, "mimetype".
inline constexpr char MimeType[] = "application/x-qink";
// The most entries an archive may have to be read, and so to be written: more than a document can
// come to have, a picture at a time.
inline constexpr qsizetype MaxEntries = 100000;

// Whether an entry is one a .qink file has: mimetype, document.xml, or in images/ or pdfs/. A later
// version's others are neither unpacked nor counted.
bool isKnown(QStringView name);

struct Entry {
    QString name;
    QByteArray data;
    // Deflated; otherwise stored as it is, as for pictures, which are compressed already.
    bool compressed = false;
    // Instead of data: called for its next bytes as the archive is written, until it returns none;
    // std::nullopt stops the writing.
    std::function<std::optional<QByteArray>()> next = {};
};

// A ZIP archive of the entries, in their order; std::nullopt if libzip fails or they are more than
// MaxEntries. An entry stored without compression has no extra field, so that the first entry's name
// and content sit at fixed offsets (30 and 30 + its name's length). Compressing is reported through
// progress, if given, and stops (std::nullopt) once it is cancelled.
std::optional<QByteArray> build(const std::vector<Entry> &entries, LoadProgress *progress = nullptr);
// The same, written to a device that can seek as it is made; false if a write failed too.
bool write(QIODevice &out, const std::vector<Entry> &entries, LoadProgress *progress = nullptr);

// True if data starts with a ZIP local file header, "PK\x03\x04".
bool isZip(QByteArrayView data);

// Reads entries out of an archive in memory. The sizes the archive lists are what QInk decides by
// before unpacking (SizeLimit), and are held to: an entry that unpacks to more than its listed size,
// counted while unpacking, is not read. So an archive that lies about its sizes gets nothing past.
class Reader
{
public:
    // nullptr if data is not an archive libzip opens, has more than MaxEntries entries, or does not
    // list an entry's size.
    static std::unique_ptr<Reader> open(QByteArray data);
    ~Reader();
    Reader(const Reader &) = delete;
    Reader &operator=(const Reader &) = delete;

    bool contains(const QString &name) const;
    // The names of the entries, in the archive's order.
    QStringList names() const;
    // What the known entries unpack to, as the archive lists it: document.xml as the page XML, the
    // others as the rest.
    SizeLimit::Size listedSize() const;
    // The entry unpacked; std::nullopt if it is missing, damaged, packed in another way than stored or
    // deflated, or unpacks past its listed size. An entry read before is returned again without being
    // unpacked again.
    std::optional<QByteArray> read(const QString &name);

private:
    explicit Reader(QByteArray data);

    QByteArray m_data; // libzip reads from these bytes: kept as long as the archive is open
    zip *m_zip = nullptr;
    SizeLimit::Size m_listed;
    QHash<QString, QByteArray> m_read;
};

}

#endif // CONTAINER_H
