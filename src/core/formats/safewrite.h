// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SAFEWRITE_H
#define SAFEWRITE_H

#include <QByteArray>
#include <QString>

#include <functional>
#include <memory>

class QIODevice;
class QSaveFile;
class QTemporaryFile;

namespace QInkDoc
{

// What becomes of a file written in place, told as it happens (see replaceInPlace).
enum class InPlace {
    Begins, // the file still has what it had; until the writing ends, a crash would lose it
    Undone // the writing failed, and the file has what it had again
};
using InPlaceTold = std::function<void(InPlace)>;

// Writes data to a file. The file is replaced only once all of it is written beside it, so that a
// save that fails, as on a full disk, leaves the file as it was. Where no file can be made beside
// it, as in a folder that is read-only for all but this file, it is written in place, as
// replaceInPlace does. False if it could not be written.
bool writeFileSafely(const QString &fileName, const QByteArray &data, const InPlaceTold &told = {});

// The same for a file written as it is made, never held whole in memory: what is written to
// device() lies beside the file, or in the recovery folder where no file can be made beside it, and
// the file is touched by commit() alone. Without it, the file stays as it was.
class SafeFile
{
public:
    explicit SafeFile(const QString &fileName);
    ~SafeFile();
    SafeFile(const SafeFile &) = delete;
    SafeFile &operator=(const SafeFile &) = delete;

    bool open(); // false if the file could not be written in either way
    QIODevice &device(); // once opened: it can seek
    // False too if a write to device() failed. One cut short tells so by its return value alone, as with
    // any QIODevice: whoever writes looks at it.
    bool commit(const InPlaceTold &told = {});

private:
    QString m_fileName;
    std::unique_ptr<QSaveFile> m_beside;
    std::unique_ptr<QTemporaryFile> m_elsewhere;
};

// Whether there is such a file, and it can be written.
bool canReplaceInPlace(const QString &fileName);

// Gives an existing file the content of a device open for reading, writing into the file itself.
// What makes the file longer is written first, so that a disk too full for it leaves the rest as
// it was; what is written over is kept in memory until all is on the disk, and put back if the
// writing fails. Only a crash or a power cut meanwhile leaves the file neither old nor new. False,
// with why in error, if it was not written; told is not called with Undone where the old content
// could not be put back either.
bool replaceInPlace(const QString &fileName, QIODevice &content, QString *error = nullptr, const InPlaceTold &told = {});
// Called as a file begins to be written in place, for tests: to fill the disk just then.
void setInPlaceBeginsForTests(std::function<void()> begins);

}

#endif // SAFEWRITE_H
