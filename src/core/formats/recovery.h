// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RECOVERY_H
#define RECOVERY_H

#include <QByteArray>
#include <QDateTime>
#include <QString>

#include <memory>
#include <optional>
#include <vector>

#include "core/model/document.h"

class QLockFile;

namespace QInkDoc
{

// Recovery copies: while a document has unsaved changes, a copy of it is kept in a folder of
// QInk's own, so that a crash loses at most the last few strokes. Each copy is a .qink file, with
// beside it a description (.json), the PDFs its pages show (.pdfs/, each written once rather than
// with every copy) and, while a window keeps it, a lock (.lock). A copy whose lock
// is free is a leftover, offered when QInk starts. Discarded copies wait in discarded/ for a week.
namespace Recovery
{

// Where windows keep their copies: the data folder's recovery/, or the folder set.
QString defaultFolder();
// Sets the folder defaultFolder() gives, as tests do so as not to share one; empty: the data
// folder's again.
void setDefaultFolder(const QString &folder);

// A file's size and time, by which a change to it is noticed without reading it.
struct FileState {
    qint64 size = -1;
    QDateTime modified; // UTC
    bool operator==(const FileState &) const = default;
};
// std::nullopt when there is no such file.
std::optional<FileState> fileState(const QString &path);

// What a file was when a copy was made of it: a copy is never restored over a file that changed.
struct Fingerprint {
    qint64 size = -1;
    QDateTime modified; // UTC
    QByteArray sha256;
    FileState state() const;
    bool operator==(const Fingerprint &) const = default;
};
// The file's fingerprint; std::nullopt when it is missing or cannot be read.
std::optional<Fingerprint> fingerprint(const QString &path);

// A copy's description. One from a newer QInk (a higher version) is not read.
struct Info {
    QString docName;
    QString original; // the absolute path of the document's file; empty if never saved
    std::optional<Fingerprint> fingerprint; // of original, when it was opened or last saved
    QDateTime written; // UTC
    // The document came from a newer QInk's file, which must not be saved over
    // (Document::isFromNewerVersion()): the copy, in this version's format, cannot say so.
    bool fromNewerVersion = false;
    QByteArray toJson() const;
    static std::optional<Info> fromJson(const QByteArray &json);
};

// A copy no window keeps.
struct Leftover {
    QString copyPath; // the .qink
    Info info;
    std::shared_ptr<QLockFile> claim = nullptr; // held by this QInk (claimLeftover), or not
};

// The leftovers in folder, the most recently written first. Copies without a readable
// description are skipped, and those a QInk holds: one a window writes, or one claimed.
std::vector<Leftover> leftovers(const QString &folder);
// The leftover of a file, if there is one.
std::optional<Leftover> leftoverFor(const QString &folder, const QString &original);
// Holds a leftover while the user is asked about it and while a window shows it, so that no other
// QInk offers it too. nullptr if it is held already, or gone. Let go of when destroyed.
std::shared_ptr<QLockFile> claimLeftover(const Leftover &leftover);
// Whether path is in folder or below: a copy's own file, kept or discarded. Such a file is QInk's
// to delete, so no document is saved there.
bool isInFolder(const QString &folder, const QString &path);
// Moves a leftover to discarded/.
void discardLeftover(const QString &folder, const Leftover &leftover);
// Deletes a leftover.
void removeLeftover(const Leftover &leftover);
// Deletes what was discarded more than days ago, and what a crash left half made as long ago: a
// copy without its description, or a description without its copy, that no window keeps, and the
// rest of an unfinished write. PDFs whose copy is gone go at once. Leftovers stay, however old, and
// so do files of kinds this QInk does not know.
void prune(const QString &folder, const QDateTime &now, int days = 7);

// One window's copy of its document. Used on one thread at a time.
class Copy
{
public:
    // Names it: <session start> <docName or Untitled> <8 random hex digits>.qink, in folder. A
    // long docName is cut: file systems take 255 bytes a name.
    // Nothing is written until write().
    Copy(QString folder, const QString &docName, const QDateTime &sessionStart);
    // Lets go of the lock and leaves the files: a copy not removed or discarded is a leftover.
    ~Copy();
    Copy(const Copy &) = delete;
    Copy &operator=(const Copy &) = delete;

    // Writes the snapshot's PDFs not yet beside the copy, then the snapshot and its description,
    // each replacing the last only once complete; then drops the PDFs it no longer shows. The
    // lock is taken at the first write. False if anything could not be written, or if progress
    // (if given) was cancelled before anything was: then the copy before stays as it was.
    bool write(const Document &snapshot, const Info &info, LoadProgress *progress = nullptr);
    // Deletes the copy and lets go of the lock.
    void remove();
    // Moves the copy to discarded/ and lets go of the lock.
    void discard();

    QString path() const;
    bool exists() const;
    // How many PDFs write() put beside the copy, for tests: each is written once.
    int pdfsWritten() const;

private:
    bool writePdfs(const PdfEntries &pdfs);
    void dropPdfsBut(const PdfEntries &pdfs);

    QString m_folder;
    QString m_base; // the path without .qink
    std::unique_ptr<QLockFile> m_lock;
    int m_pdfsWritten = 0;
};

}

}

#endif // RECOVERY_H
