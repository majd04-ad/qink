// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SAFEWRITE_H
#define SAFEWRITE_H

#include <QByteArray>
#include <QString>

#include <functional>

class QIODevice;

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

// Whether there is such a file, and it can be written.
bool canReplaceInPlace(const QString &fileName);

// Gives an existing file the content of a device open for reading, writing into the file itself.
// What makes the file longer is written first, so that a disk too full for it leaves the rest as
// it was; what is written over is kept in memory until all is on the disk, and put back if the
// writing fails. Only a crash or a power cut meanwhile leaves the file neither old nor new. False,
// with why in error, if it was not written; told is not called with Undone where the old content
// could not be put back either.
bool replaceInPlace(const QString &fileName, QIODevice &content, QString *error = nullptr, const InPlaceTold &told = {});

}

#endif // SAFEWRITE_H
