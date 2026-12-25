// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/safewrite.h"
#include "core/formats/recovery.h"
#include "core/logging.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>

#include <algorithm>
#include <array>
#include <cerrno>

#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

namespace QInkDoc
{

namespace
{

constexpr qint64 ChunkBytes = 64 * 1024;

// Opened without a buffer: a write that fails says so at once, not at a later one.
constexpr QIODevice::OpenMode InPlaceMode = QIODevice::ReadWrite | QIODevice::ExistingOnly | QIODevice::Unbuffered;

// What was written is on the disk. A share may tell only here that it had no room.
bool syncToDisk(const QFile &file)
{
#ifdef Q_OS_WIN
    return _commit(file.handle()) == 0;
#else
    // Some file systems cannot be asked; what they were given is all there is to know.
    return fsync(file.handle()) == 0 || errno == EINVAL || errno == ENOTSUP;
#endif
}

// Copies the bytes from from to to of content to the same place in the file. Takes no memory it
// could fail to get, with the file half written.
bool copyRange(QIODevice &content, QFile &file, qint64 from, qint64 to)
{
    if (!content.seek(from) || !file.seek(from)) {
        return false;
    }
    std::array<char, ChunkBytes> chunk;
    while (from < to) {
        const qint64 size = content.read(chunk.data(), std::min(ChunkBytes, to - from));
        if (size <= 0) {
            return false;
        }
        for (qint64 done = 0; done < size;) {
            const qint64 written = file.write(chunk.data() + done, size - done);
            if (written <= 0) {
                return false;
            }
            done += written;
        }
        from += size;
    }
    return true;
}

std::function<void()> &inPlaceBegins()
{
    static std::function<void()> begins;
    return begins;
}

}

void setInPlaceBeginsForTests(std::function<void()> begins)
{
    inPlaceBegins() = std::move(begins);
}

bool writeFileSafely(const QString &fileName, const QByteArray &data, const InPlaceTold &told)
{
    QSaveFile file(fileName);
    if (file.open(QIODevice::WriteOnly)) {
        return file.write(data) == data.size() && file.commit();
    }
    if (!canReplaceInPlace(fileName)) {
        return false;
    }
    QBuffer content;
    content.setData(data);
    return content.open(QIODevice::ReadOnly) && replaceInPlace(fileName, content, nullptr, told);
}

SafeFile::SafeFile(const QString &fileName)
    : m_fileName(fileName)
    , m_beside(std::make_unique<QSaveFile>(fileName))
{
}

SafeFile::~SafeFile() = default;

bool SafeFile::open()
{
    if (m_beside->open(QIODevice::WriteOnly)) {
        return true;
    }
    m_beside.reset();
    if (!canReplaceInPlace(m_fileName)) {
        return false;
    }
    // Not in the system's temporary folder, which is memory on many systems: a large document would
    // be held whole after all. Named as Recovery::prune deletes it, should a crash leave it.
    const QString folder = Recovery::defaultFolder();
    if (QDir().mkpath(folder)) {
        m_elsewhere = std::make_unique<QTemporaryFile>(folder + QStringLiteral("/in-place.qink.XXXXXX"));
        if (m_elsewhere->open()) {
            return true;
        }
    }
    m_elsewhere = std::make_unique<QTemporaryFile>();
    return m_elsewhere->open();
}

QIODevice &SafeFile::device()
{
    return m_beside ? static_cast<QIODevice &>(*m_beside) : *m_elsewhere;
}

bool SafeFile::commit(const InPlaceTold &told)
{
    if (m_beside) {
        return m_beside->commit(); // false too if a write before failed
    }
    if (!m_elsewhere->flush() || m_elsewhere->error() != QFileDevice::NoError) {
        qCWarning(lcDocument) << "No room to make" << m_fileName << "in" << QFileInfo(m_elsewhere->fileName()).path() << "before it is written over";
        return false;
    }
    // Asked for, the file has a name, which Linux gives it only then: a crash while the other is
    // written over leaves all of the new one here.
    const QString made = m_elsewhere->fileName();
    qCDebug(lcDocument) << "Writing over" << m_fileName << "from" << made;
    return replaceInPlace(m_fileName, *m_elsewhere, nullptr, told);
}

bool canReplaceInPlace(const QString &fileName)
{
    QFile file(fileName);
    return QFileInfo(fileName).isFile() && file.open(InPlaceMode);
}

bool replaceInPlace(const QString &fileName, QIODevice &content, QString *error, const InPlaceTold &told)
{
    QFile file(fileName);
    const auto fail = [&file, error] {
        if (error) {
            *error = file.errorString();
        }
        return false;
    };
    if (!file.open(InPlaceMode)) {
        return fail();
    }
    const qint64 oldSize = file.size();
    const qint64 newSize = content.size();
    const QByteArray old = file.readAll();
    if (old.size() != oldSize) {
        return fail(); // it could not be put back
    }
    QBuffer before; // made here: nothing below asks for memory with the file half written
    before.setData(old);
    if (!before.open(QIODevice::ReadOnly)) {
        return false;
    }
    if (told) {
        told(InPlace::Begins);
    }
    if (inPlaceBegins()) {
        inPlaceBegins()();
    }
    const qint64 shared = std::min(oldSize, newSize);
    const bool longer = copyRange(content, file, shared, newSize);
    if (longer && copyRange(content, file, 0, shared) && file.resize(newSize) && syncToDisk(file)) {
        return true;
    }
    fail();
    // What was only made longer needs only be cut.
    const bool putBack = !longer || copyRange(before, file, 0, oldSize);
    if (putBack && file.resize(oldSize) && syncToDisk(file)) {
        if (told) {
            told(InPlace::Undone);
        }
    } else {
        qCWarning(lcDocument) << "Could not write" << fileName << "nor give it back what it had";
    }
    return false;
}

}
