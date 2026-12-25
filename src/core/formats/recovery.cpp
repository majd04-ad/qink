// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/recovery.h"
#include "core/formats/safewrite.h"
#include "core/logging.h"
#include "core/model/document.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBoundaryFinder>

#include <algorithm>

namespace QInkDoc::Recovery
{

namespace
{

const QString CopySuffix = QStringLiteral(".qink");
const QString InfoSuffix = QStringLiteral(".json");
const QString LockSuffix = QStringLiteral(".lock");
const QString PdfsSuffix = QStringLiteral(".pdfs"); // the folder of a copy's PDFs (Document::pdfFolderOf)
const QString Discarded = QStringLiteral("discarded");
constexpr int InfoVersion = 1;
// How many bytes of a document's name go into its copy's: with the time, the random part, the
// suffix and what QSaveFile adds, the name stays below 255 bytes. The description has it whole.
constexpr qsizetype MaxNameBytes = 150;

// A lock no age makes stale: a window keeps its copy as long as it lives. One whose process is
// gone is stale.
std::unique_ptr<QLockFile> lockFor(const QString &base)
{
    auto lock = std::make_unique<QLockFile>(base + LockSuffix);
    lock->setStaleLockTime(0);
    return lock;
}

// Moves base's copy and description into folder's discarded/, dated now so that they are pruned a
// week from now.
void moveToDiscarded(const QString &folder, const QString &base)
{
    const QString discarded = folder + QLatin1Char('/') + Discarded;
    if (!QDir().mkpath(discarded)) {
        qCWarning(lcDocument) << "Could not make" << discarded;
        return;
    }
    for (const QString &suffix : {CopySuffix, InfoSuffix}) {
        const QString from = base + suffix;
        if (!QFile::exists(from)) {
            continue;
        }
        const QString to = discarded + QLatin1Char('/') + QFileInfo(from).fileName();
        QFile::remove(to);
        if (!QFile::rename(from, to)) {
            qCWarning(lcDocument) << "Could not move" << from << "to" << discarded;
            continue;
        }
        QFile file(to);
        if (file.open(QIODevice::ReadWrite)) {
            file.setFileTime(QDateTime::currentDateTimeUtc(), QFileDevice::FileModificationTime);
        }
    }
    // Its PDFs after it: they go when the copy discarded goes (prune).
    const QString pdfs = base + PdfsSuffix;
    if (QFileInfo(pdfs).isDir()) {
        const QString to = discarded + QLatin1Char('/') + QFileInfo(pdfs).fileName();
        QDir(to).removeRecursively();
        if (!QDir().rename(pdfs, to)) {
            qCWarning(lcDocument) << "Could not move" << pdfs << "to" << discarded;
        }
    }
}

// Whether name is what QSaveFile leaves of a copy or a description whose write was cut short: the
// file's name with a dot and six random letters.
bool isUnfinishedWrite(const QString &name)
{
    static const QRegularExpression unfinished(QStringLiteral("\\.(qink|json)\\.[A-Za-z]{6}$"));
    return unfinished.match(name).hasMatch();
}

// Deletes base's copy, description and PDFs.
void removeCopy(const QString &base)
{
    QFile::remove(base + CopySuffix);
    QFile::remove(base + InfoSuffix);
    QDir(base + PdfsSuffix).removeRecursively();
}

// Whether two paths name the same file: links followed, and case ignored where the file system
// ignores it.
bool sameFile(const QString &a, const QString &b)
{
    const QFileInfo first(a);
    const QFileInfo second(b);
    if (first.exists() && second.exists()) {
        return first == second;
    }
    return QDir::cleanPath(first.absoluteFilePath()) == QDir::cleanPath(second.absoluteFilePath());
}

// Whether a copy's lock is free: no window keeps it. Taken for a moment, then let go.
bool lockFree(const QString &base)
{
    std::unique_ptr<QLockFile> lock = lockFor(base);
    if (!lock->tryLock(0)) {
        return false;
    }
    lock->unlock();
    return true;
}

// name, cut to MaxNameBytes of UTF-8 between two characters as the user sees them.
QString shortened(const QString &name)
{
    if (name.toUtf8().size() <= MaxNameBytes) {
        return name;
    }
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, name);
    qsizetype end = 0;
    for (qsizetype next = finder.toNextBoundary(); next != -1 && QStringView(name).first(next).toUtf8().size() <= MaxNameBytes;
         next = finder.toNextBoundary()) {
        end = next;
    }
    return name.first(end);
}

QString &folderSet()
{
    static QString folder;
    return folder;
}

}

QString defaultFolder()
{
    if (!folderSet().isEmpty()) {
        return folderSet();
    }
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/recovery");
}

void setDefaultFolder(const QString &folder)
{
    folderSet() = folder;
}

std::optional<FileState> fileState(const QString &path)
{
    const QFileInfo info(path);
    if (path.isEmpty() || !info.isFile()) {
        return std::nullopt;
    }
    return FileState{info.size(), info.lastModified(QTimeZone::UTC)};
}

FileState Fingerprint::state() const
{
    return {size, modified};
}

std::optional<Fingerprint> fingerprint(const QString &path)
{
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) {
        return std::nullopt;
    }
    const QFileInfo info(file);
    return Fingerprint{info.size(), info.lastModified(QTimeZone::UTC), hash.result()};
}

QByteArray Info::toJson() const
{
    QJsonObject object{
        {QStringLiteral("version"), InfoVersion},
        {QStringLiteral("docName"), docName},
        {QStringLiteral("original"), original},
        {QStringLiteral("written"), written.toUTC().toString(Qt::ISODateWithMs)},
    };
    if (fromNewerVersion) {
        object.insert(QStringLiteral("fromNewerVersion"), true);
    }
    if (fingerprint) {
        object.insert(QStringLiteral("size"), fingerprint->size);
        object.insert(QStringLiteral("modified"), fingerprint->modified.toUTC().toString(Qt::ISODateWithMs));
        object.insert(QStringLiteral("sha256"), QString::fromLatin1(fingerprint->sha256.toHex()));
    }
    return QJsonDocument(object).toJson();
}

std::optional<Info> Info::fromJson(const QByteArray &json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = document.object();
    // A description from a newer QInk may mean something else.
    if (object.value(QStringLiteral("version")).toInt(InfoVersion) > InfoVersion) {
        return std::nullopt;
    }
    Info info;
    info.docName = object.value(QStringLiteral("docName")).toString();
    info.original = object.value(QStringLiteral("original")).toString();
    info.fromNewerVersion = object.value(QStringLiteral("fromNewerVersion")).toBool();
    info.written = QDateTime::fromString(object.value(QStringLiteral("written")).toString(), Qt::ISODateWithMs);
    if (object.contains(QStringLiteral("sha256"))) {
        info.fingerprint = Fingerprint{object.value(QStringLiteral("size")).toInteger(-1),
                                       QDateTime::fromString(object.value(QStringLiteral("modified")).toString(), Qt::ISODateWithMs),
                                       QByteArray::fromHex(object.value(QStringLiteral("sha256")).toString().toLatin1())};
    }
    return info;
}

std::vector<Leftover> leftovers(const QString &folder)
{
    std::vector<Leftover> found;
    const QDir dir(folder);
    for (const QFileInfo &json : dir.entryInfoList({QLatin1Char('*') + InfoSuffix}, QDir::Files)) {
        const QString base = json.absolutePath() + QLatin1Char('/') + json.completeBaseName();
        if (!QFile::exists(base + CopySuffix)) {
            continue;
        }
        if (!lockFree(base)) {
            continue;
        }
        QFile file(json.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        if (std::optional<Info> info = Info::fromJson(file.readAll())) {
            found.push_back({base + CopySuffix, *info});
        }
    }
    std::sort(found.begin(), found.end(), [](const Leftover &a, const Leftover &b) {
        return a.info.written > b.info.written;
    });
    return found;
}

std::optional<Leftover> leftoverFor(const QString &folder, const QString &original)
{
    if (original.isEmpty()) {
        return std::nullopt;
    }
    for (Leftover &leftover : leftovers(folder)) {
        if (!leftover.info.original.isEmpty() && sameFile(leftover.info.original, original)) {
            return std::move(leftover);
        }
    }
    return std::nullopt;
}

std::shared_ptr<QLockFile> claimLeftover(const Leftover &leftover)
{
    std::shared_ptr<QLockFile> lock = lockFor(leftover.copyPath.chopped(CopySuffix.size()));
    // Looked for once held: another QInk may have restored it, and removed it, since it was listed.
    if (!lock->tryLock(0) || !QFile::exists(leftover.copyPath)) {
        return nullptr;
    }
    return lock;
}

bool isInFolder(const QString &folder, const QString &path)
{
    const QString inside = QFileInfo(folder).canonicalFilePath();
    QString above = QFileInfo(path).canonicalFilePath();
    while (!inside.isEmpty() && !above.isEmpty()) {
        const QString parent = QFileInfo(above).path();
        if (parent == above) {
            return false;
        }
        if (sameFile(parent, inside)) {
            return true;
        }
        above = parent;
    }
    return false;
}

void discardLeftover(const QString &folder, const Leftover &leftover)
{
    moveToDiscarded(folder, leftover.copyPath.chopped(CopySuffix.size()));
}

void removeLeftover(const Leftover &leftover)
{
    removeCopy(leftover.copyPath.chopped(CopySuffix.size()));
}

void prune(const QString &folder, const QDateTime &now, int days)
{
    const QDateTime oldest = now.addDays(-days);
    const QDir discarded(folder + QLatin1Char('/') + Discarded);
    for (const QFileInfo &file : discarded.entryInfoList(QDir::Files)) {
        if (file.lastModified() < oldest) {
            QFile::remove(file.absoluteFilePath());
        }
    }
    // The PDFs of a copy discarded go with it.
    for (const QFileInfo &pdfs : discarded.entryInfoList({QLatin1Char('*') + PdfsSuffix}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!QFile::exists(pdfs.absolutePath() + QLatin1Char('/') + pdfs.completeBaseName() + CopySuffix)) {
            QDir(pdfs.absoluteFilePath()).removeRecursively();
        }
    }
    // What a crash left half made: a copy without its description or a description without its
    // copy, no window keeping it, and what an unfinished write leaves. Anything else stays: a later
    // QInk may keep it beside its copies.
    const QDir dir(folder);
    for (const QFileInfo &file : dir.entryInfoList(QDir::Files)) {
        if (file.lastModified() >= oldest) {
            continue;
        }
        const QString name = file.fileName();
        const QString base = file.absolutePath() + QLatin1Char('/') + file.completeBaseName();
        bool orphan = false;
        if (name.endsWith(CopySuffix)) {
            orphan = !QFile::exists(base + InfoSuffix) && lockFree(base);
        } else if (name.endsWith(InfoSuffix)) {
            orphan = !QFile::exists(base + CopySuffix) && lockFree(base);
        } else {
            orphan = isUnfinishedWrite(name);
        }
        if (orphan) {
            QFile::remove(file.absoluteFilePath());
        }
    }
    // PDFs whose copy is gone: nothing names them. A window writing its first copy holds the lock.
    for (const QFileInfo &pdfs : dir.entryInfoList({QLatin1Char('*') + PdfsSuffix}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = pdfs.absolutePath() + QLatin1Char('/') + pdfs.completeBaseName();
        if (!QFile::exists(base + CopySuffix) && lockFree(base)) {
            QDir(pdfs.absoluteFilePath()).removeRecursively();
        }
    }
}

Copy::Copy(QString folder, const QString &docName, const QDateTime &sessionStart)
    : m_folder(std::move(folder))
{
    const QString name = docName.isEmpty() ? QStringLiteral("Untitled") : shortened(docName);
    const QString random = QStringLiteral("%1").arg(QRandomGenerator::system()->generate(), 8, 16, QLatin1Char('0'));
    m_base = m_folder + QLatin1Char('/') + sessionStart.toString(QStringLiteral("yyyy-MM-ddTHH-mm-ss")) + QLatin1Char(' ') + name + QLatin1Char(' ') + random;
}

Copy::~Copy() = default;

bool Copy::write(const Document &snapshot, const Info &info, LoadProgress *progress)
{
    if (!m_lock) {
        if (!QDir().mkpath(m_folder)) {
            qCWarning(lcDocument) << "Could not make" << m_folder;
            return false;
        }
        std::unique_ptr<QLockFile> lock = lockFor(m_base);
        if (!lock->tryLock(0)) {
            qCWarning(lcDocument) << "Could not lock" << m_base + LockSuffix;
            return false;
        }
        m_lock = std::move(lock);
    }
    // The PDFs beside it, each written once, before the copy naming them.
    PdfEntries pdfs;
    SafeFile copy(m_base + CopySuffix);
    if (!copy.open() || !snapshot.writeQInkFile(copy.device(), PdfStorage::Beside, &pdfs, progress) || !writePdfs(pdfs) || !copy.commit()
        || !writeFileSafely(m_base + InfoSuffix, info.toJson())) {
        return false;
    }
    dropPdfsBut(pdfs);
    return true;
}

bool Copy::writePdfs(const PdfEntries &pdfs)
{
    const QString folder = m_base + PdfsSuffix;
    if (!pdfs.empty() && !QDir().mkpath(folder)) {
        qCWarning(lcDocument) << "Could not make" << folder;
        return false;
    }
    for (const auto &[name, pdf] : pdfs) {
        // Named by its hash: one there of the same size is this one.
        const QString path = folder + QLatin1Char('/') + QFileInfo(name).fileName();
        if (QFileInfo(path).size() == pdf->data.size()) {
            continue;
        }
        if (!writeFileSafely(path, pdf->data)) {
            return false;
        }
        ++m_pdfsWritten;
    }
    return true;
}

void Copy::dropPdfsBut(const PdfEntries &pdfs)
{
    QDir folder(m_base + PdfsSuffix);
    if (!folder.exists()) {
        return;
    }
    for (const QString &file : folder.entryList(QDir::Files)) {
        if (!pdfs.contains(QStringLiteral("pdfs/") + file)) {
            folder.remove(file);
        }
    }
    if (pdfs.empty()) {
        folder.removeRecursively();
    }
}

void Copy::remove()
{
    removeCopy(m_base);
    m_lock.reset();
}

void Copy::discard()
{
    moveToDiscarded(m_folder, m_base);
    m_lock.reset();
}

QString Copy::path() const
{
    return m_base + CopySuffix;
}

bool Copy::exists() const
{
    return QFile::exists(m_base + CopySuffix);
}

int Copy::pdfsWritten() const
{
    return m_pdfsWritten;
}

}
