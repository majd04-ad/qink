// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Recovery copies: their files, names, descriptions and locks, the leftovers of windows gone, and
// the thread that writes them.

#include "core/formats/container.h"
#include "core/formats/pdfreader.h"
#include "core/formats/recovery.h"
#include "core/formats/recoverywriter.h"
#include "core/formats/safewrite.h"
#include "core/formats/sizelimit.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/stroke.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLockFile>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include "failedwrites.h"
#include "nomemory.h"
#include "pdffixtures.h"

#include <filesystem>

using namespace QInkDoc;

namespace
{

// A document with as many strokes on its page as given.
Document documentWithStrokes(int strokes)
{
    Document doc;
    for (int i = 0; i < strokes; ++i) {
        Stroke stroke;
        stroke.points = QPolygonF({QPointF(10, 10 + i), QPointF(50, 60 + i)});
        stroke.pressures = {1.0, 1.0};
        stroke.color = Qt::black;
        stroke.penWidth = 2.0;
        doc.pages.edit(0).appendElement(stroke.clone());
    }
    return doc;
}

// A document that takes a while to turn into a file: many pages of many strokes.
Document longDocument()
{
    Document doc;
    doc.pages.clear();
    for (int p = 0; p < 400; ++p) {
        QInkDoc::Page page;
        for (int i = 0; i < 300; ++i) {
            Stroke stroke;
            stroke.points = QPolygonF({QPointF(10, 10 + i), QPointF(30, 40 + i), QPointF(50, 60 + i), QPointF(70, 20 + i)});
            stroke.pressures = {1.0, 0.9, 0.8, 0.7};
            stroke.color = Qt::black;
            stroke.penWidth = 2.0;
            page.appendElement(stroke.clone());
        }
        doc.pages.push_back(std::move(page));
    }
    return doc;
}

size_t strokesIn(const QString &fileName)
{
    Document doc;
    if (!doc.loadQInk(fileName)) {
        return 0;
    }
    return doc.pages[0].elements().size();
}

QString baseOf(const QString &copyPath)
{
    return copyPath.chopped(int(QStringLiteral(".qink").size()));
}

bool setAge(const QString &fileName, int days)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadWrite) && file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-days), QFileDevice::FileModificationTime);
}

Recovery::Info infoFor(const QString &docName, const QString &original = {})
{
    Recovery::Info info;
    info.docName = docName;
    info.original = original;
    info.written = QDateTime::currentDateTimeUtc();
    return info;
}

// A document of two pages showing the two pages of one PDF (a red square at (40, 80) on each,
// 200 x 300), with strokes on the first.
Document documentWithPdf(int strokes = 1, const QByteArray &password = {})
{
    PdfFixtures::Spec spec;
    spec.redSquare = QRectF(20, 200, 40, 40);
    const Pdf::OpenedFile opened = Pdf::open(PdfFixtures::pages({spec, spec}, password), QStringLiteral("lecture.pdf"), [password](const QString &, bool) {
        return std::optional<QByteArray>(password);
    });
    if (!opened.source) {
        qFatal("cannot open the PDF");
    }
    Document doc = documentWithStrokes(strokes);
    doc.pages.push_back(Page());
    for (int i = 0; i < 2; ++i) {
        doc.pages.edit(size_t(i)).setWidth(200);
        doc.pages.edit(size_t(i)).setHeight(300);
        doc.pages.edit(size_t(i)).setPdf(opened.source, i);
    }
    return doc;
}

// Where a copy keeps the PDF of entry name pdfs/<hash>.pdf.
QString pdfBeside(const QString &copyPath, const Document &doc)
{
    return baseOf(copyPath) + QStringLiteral(".pdfs/") + QFileInfo(doc.pages[0].pdf()->entryName).fileName();
}

// Ages a folder by days.
bool setFolderAge(const QString &folder, int days)
{
    std::error_code error;
    std::filesystem::last_write_time(folder.toStdU16String(), std::filesystem::file_time_type::clock::now() - std::chrono::days(days), error);
    return !error;
}

QStringList copiesIn(const QString &folder)
{
    return QDir(folder).entryList({QStringLiteral("*.qink")}, QDir::Files);
}

// What a writer told, recorded on the main thread (a QSignalSpy records on the writer's).
struct Told {
    QObject context;
    std::vector<quint64> written;
    QStringList failed;
    explicit Told(Recovery::Writer &writer)
    {
        QObject::connect(&writer, &Recovery::Writer::written, &context, [this](quint64 stamp) {
            written.push_back(stamp);
        });
        QObject::connect(&writer, &Recovery::Writer::failed, &context, [this](const QString &message) {
            failed << message;
        });
    }
};

// Holds the writer's thread until released, so that work can be queued behind it.
struct Blocker {
    QSemaphore started;
    QSemaphore release;
    void block(Recovery::Writer &writer)
    {
        writer.runOnThread([this]() {
            started.release();
            release.acquire();
        });
        started.acquire();
    }
};

}

class TestRecovery : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void copyNameHasTimeNameAndRandomPart();
    void writtenCopyOpensAsTheSnapshot();
    void infoRoundTrips();
    void fingerprintChangesWithContent();
    void lockedCopyIsNotALeftover();
    void releasedCopyIsALeftover();
    void removeLeavesNothing();
    void discardMovesToDiscarded();
    void pruneRemovesOnlyOldDiscarded();
    void discardedCopyIsKeptAWeekFromItsDiscard_data();
    void discardedCopyIsKeptAWeekFromItsDiscard();
    void failedWriteKeepsTheCopyBefore();
    void writerGoesOnWithoutMemory();
    void savingInPlaceKeepsACopyMeanwhile();
    void failedSaveInPlaceLeavesNoCopyButTheOneBefore();
    void leftoverForFindsByOriginal();
    void claimedLeftoverIsNotOffered();
    void longNamesAreCut_data();
    void longNamesAreCut();
    void isInFolderFindsCopies();
    void writerWritesOnItsThread();
    void newestWriteWins();
    void waitingSnapshotIsReplaced();
    void removeAfterWriteLeavesNothing();
    void writeAfterRemoveIsKept();
    void writerFinishesQueuedWorkBeforeItGoes();
    void beginStartsANewCopy();
    void failedWriteIsReported();
    void writesPicturesWhileTheyAreShared();
    void newerDescriptionIsNotRead();
    void leftoverForFollowsLinks();
    void pruneTidiesOrphans();
    void pruneLeavesUnknownKinds();
    void writtenSnapshotIsFreedOnTheMainThread();
    void saveWritesTheFile();
    void saveRunsInOrderWithCopyJobs();
    void saveOutlivesRemoveAndBegin();
    void failedSaveIsReported();
    void savedSnapshotIsFreedOnTheMainThread();
    void saveResultsComeInOrder();
    void pdfWrittenOnceAcrossCopies();
    void copyContainerHasNoPdf();
    void leftoverWithPdfRestores();
    void removeDeletesThePdfFolder();
    void discardMovesThePdfFolder();
    void pruneDeletesOrphanPdfFolders();
    void unusedPdfLeavesTheCopyFolder();
    void saveKeepsThePdfInside();
    void copyUnderWayStops_data();
    void copyUnderWayStops();
    void saveReportsProgress();
    void cleanup();
    void saveStopsPastLimitUnlessConfirmed();
    void copiesNeverStopForSize();

private:
    QTemporaryDir m_recovery;
};

// A save in place makes its file in the recovery folder: never the real one, however this is run.
void TestRecovery::initTestCase()
{
    QVERIFY(m_recovery.isValid());
    Recovery::setDefaultFolder(m_recovery.path());
}

void TestRecovery::copyNameHasTimeNameAndRandomPart()
{
    QTemporaryDir dir;
    const QDateTime start(QDate(2026, 12, 8), QTime(15, 42, 10));
    const Recovery::Copy first(dir.path(), QStringLiteral("lecture"), start);
    const Recovery::Copy second(dir.path(), QStringLiteral("lecture"), start);
    const QRegularExpression name(QStringLiteral("^2026-12-08T15-42-10 lecture [0-9a-f]{8}\\.qink$"));
    QVERIFY2(name.match(QFileInfo(first.path()).fileName()).hasMatch(), qPrintable(first.path()));
    QCOMPARE(QFileInfo(first.path()).absolutePath(), QDir(dir.path()).absolutePath());
    QVERIFY(first.path() != second.path());
    const Recovery::Copy untitled(dir.path(), QString(), start);
    QVERIFY(QFileInfo(untitled.path()).fileName().startsWith(QStringLiteral("2026-12-08T15-42-10 Untitled ")));
    // Naming it touches nothing.
    QVERIFY(!first.exists());
    QVERIFY(QDir(dir.path()).isEmpty());
}

void TestRecovery::writtenCopyOpensAsTheSnapshot()
{
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path() + QStringLiteral("/recovery"), QStringLiteral("notes"), QDateTime::currentDateTime());
    const Recovery::Info info = infoFor(QStringLiteral("notes"), QStringLiteral("/home/someone/notes.qink"));
    QVERIFY(copy.write(documentWithStrokes(3), info));
    QVERIFY(copy.exists());
    QCOMPARE(strokesIn(copy.path()), size_t(3));
    QFile json(baseOf(copy.path()) + QStringLiteral(".json"));
    QVERIFY(json.open(QIODevice::ReadOnly));
    const std::optional<Recovery::Info> read = Recovery::Info::fromJson(json.readAll());
    json.close(); // Windows replaces no file that is open
    QVERIFY(read);
    QCOMPARE(read->docName, info.docName);
    QCOMPARE(read->original, info.original);
    QVERIFY(!read->fingerprint);
    // Written again: the same files, the new content.
    QVERIFY(copy.write(documentWithStrokes(5), info));
    QCOMPARE(strokesIn(copy.path()), size_t(5));
    QCOMPARE(QDir(dir.path() + QStringLiteral("/recovery")).entryList({QStringLiteral("*.qink")}, QDir::Files).size(), 1);
}

void TestRecovery::infoRoundTrips()
{
    Recovery::Info info = infoFor(QStringLiteral("talk"), QStringLiteral("/x/talk.qink"));
    info.written = QDateTime(QDate(2026, 12, 8), QTime(15, 42, 10, 123), QTimeZone::UTC);
    std::optional<Recovery::Info> read = Recovery::Info::fromJson(info.toJson());
    QVERIFY(read);
    QCOMPARE(read->docName, info.docName);
    QCOMPARE(read->original, info.original);
    QCOMPARE(read->written, info.written);
    QVERIFY(!read->fingerprint);

    info.fingerprint = Recovery::Fingerprint{1234, QDateTime(QDate(2026, 1, 2), QTime(3, 4, 5, 6), QTimeZone::UTC), QByteArray(32, 'a')};
    read = Recovery::Info::fromJson(info.toJson());
    QVERIFY(read);
    QVERIFY(read->fingerprint);
    QCOMPARE(*read->fingerprint, *info.fingerprint);

    QVERIFY(!read->fromNewerVersion);
    info.fromNewerVersion = true;
    read = Recovery::Info::fromJson(info.toJson());
    QVERIFY(read);
    QVERIFY(read->fromNewerVersion);

    QVERIFY(!Recovery::Info::fromJson("not json"));
    QVERIFY(!Recovery::Info::fromJson("[1, 2]"));
}

void TestRecovery::fingerprintChangesWithContent()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("a.qink"));
    QVERIFY(!Recovery::fingerprint(fileName));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("abcd");
    file.close();
    const std::optional<Recovery::Fingerprint> before = Recovery::fingerprint(fileName);
    QVERIFY(before);
    QCOMPARE(before->size, 4);
    QCOMPARE(before->sha256.size(), 32);
    QCOMPARE(Recovery::fingerprint(fileName), before);
    QCOMPARE(before->sha256.toHex(), QByteArray("88d4266fd4e6338d13b845fcf289579d209c897823b9217da3e161936f031589")); // of "abcd"
    // Same size and, set back once the bytes are in the file, the same time: only the hash tells.
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("abce");
    file.close();
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(before->modified, QFileDevice::FileModificationTime));
    file.close();
    const std::optional<Recovery::Fingerprint> after = Recovery::fingerprint(fileName);
    QVERIFY(after);
    QCOMPARE(after->size, before->size);
    QCOMPARE(after->modified, before->modified);
    QVERIFY(after->sha256 != before->sha256);
    QVERIFY(after != before);
}

void TestRecovery::lockedCopyIsNotALeftover()
{
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), QStringLiteral("live"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("live"))));
    QVERIFY(Recovery::leftovers(dir.path()).empty());
    QLockFile other(baseOf(copy.path()) + QStringLiteral(".lock"));
    other.setStaleLockTime(0);
    QVERIFY(!other.tryLock(0));
    // Still not a leftover after the check.
    QVERIFY(Recovery::leftovers(dir.path()).empty());
}

void TestRecovery::releasedCopyIsALeftover()
{
    QTemporaryDir dir;
    QString path;
    {
        Recovery::Copy copy(dir.path(), QStringLiteral("crashed"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(2), infoFor(QStringLiteral("crashed"), QStringLiteral("/x/crashed.qink"))));
        path = copy.path();
    }
    const std::vector<Recovery::Leftover> leftovers = Recovery::leftovers(dir.path());
    QCOMPARE(leftovers.size(), size_t(1));
    QCOMPARE(leftovers[0].copyPath, path);
    QCOMPARE(leftovers[0].info.docName, QStringLiteral("crashed"));
    QCOMPARE(leftovers[0].info.original, QStringLiteral("/x/crashed.qink"));
    QCOMPARE(strokesIn(leftovers[0].copyPath), size_t(2));
}

void TestRecovery::removeLeavesNothing()
{
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), QStringLiteral("done"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("done"))));
    copy.remove();
    QVERIFY(!copy.exists());
    QVERIFY(QDir(dir.path()).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty());
    // Written again after removing: it comes back, locked again.
    QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("done"))));
    QVERIFY(copy.exists());
    QVERIFY(Recovery::leftovers(dir.path()).empty());
}

void TestRecovery::discardMovesToDiscarded()
{
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), QStringLiteral("oops"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithStrokes(4), infoFor(QStringLiteral("oops"))));
    const QString name = QFileInfo(copy.path()).fileName();
    copy.discard();
    QVERIFY(!copy.exists());
    QVERIFY(Recovery::leftovers(dir.path()).empty());
    QCOMPARE(strokesIn(dir.path() + QStringLiteral("/discarded/") + name), size_t(4));
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/discarded/") + baseOf(name) + QStringLiteral(".json")));

    // A leftover discarded from the list goes the same way.
    {
        Recovery::Copy left(dir.path(), QStringLiteral("left"), QDateTime::currentDateTime());
        QVERIFY(left.write(documentWithStrokes(1), infoFor(QStringLiteral("left"))));
    }
    const std::vector<Recovery::Leftover> leftovers = Recovery::leftovers(dir.path());
    QCOMPARE(leftovers.size(), size_t(1));
    Recovery::discardLeftover(dir.path(), leftovers[0]);
    QVERIFY(Recovery::leftovers(dir.path()).empty());
    QVERIFY(QFile::exists(dir.path() + QStringLiteral("/discarded/") + QFileInfo(leftovers[0].copyPath).fileName()));
}

void TestRecovery::discardedCopyIsKeptAWeekFromItsDiscard_data()
{
    QTest::addColumn<bool>("asLeftover");
    QTest::newRow("a window's copy") << false;
    QTest::newRow("a leftover") << true;
}

// The week a discarded copy is kept starts when it is discarded, however old its work is.
void TestRecovery::discardedCopyIsKeptAWeekFromItsDiscard()
{
    QFETCH(bool, asLeftover);
    QTemporaryDir dir;
    QString name;
    {
        Recovery::Copy copy(dir.path(), QStringLiteral("old"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("old"))));
        name = QFileInfo(copy.path()).fileName();
        QVERIFY(setAge(copy.path(), 30));
        if (!asLeftover) {
            copy.discard();
        }
    }
    if (asLeftover) {
        const auto leftovers = Recovery::leftovers(dir.path());
        QCOMPARE(leftovers.size(), size_t(1));
        Recovery::discardLeftover(dir.path(), leftovers[0]);
    }
    const QString discarded = dir.path() + QStringLiteral("/discarded/") + name;
    QVERIFY(QFile::exists(discarded));
    const QDateTime now = QDateTime::currentDateTimeUtc();
    Recovery::prune(dir.path(), now);
    QVERIFY(QFile::exists(discarded));
    Recovery::prune(dir.path(), now.addDays(6));
    QVERIFY(QFile::exists(discarded));
    Recovery::prune(dir.path(), now.addDays(8));
    QVERIFY(!QFile::exists(discarded));
}

// A copy that cannot be written whole, as on a full disk, leaves the one before it.
void TestRecovery::failedWriteKeepsTheCopyBefore()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), QStringLiteral("notes"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("notes"))));
    bool written = true;
    {
        const FileSizeLimit limit(100);
        QVERIFY(limit.isSet());
        written = copy.write(documentWithStrokes(2), infoFor(QStringLiteral("notes")));
    }
    QVERIFY(!written);
    Document read;
    QVERIFY(read.loadQInk(copy.path()));
    QCOMPARE(read.pages[0].elements().size(), size_t(1));
#endif
}

// Without memory for it, a copy or a save says so and the file is as it was; the thread goes on with
// what comes after.
void TestRecovery::writerGoesOnWithoutMemory()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(documentWithStrokes(1).saveQInk(fileName));
    Document doc = documentWithStrokes(2);
    doc.pages.edit(0).appendElement(std::make_unique<NoMemory>());
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    Told told(writer);
    QStringList failures;
    connect(&writer, &Recovery::Writer::failed, this, [&failures](const QString &message) {
        failures.append(message);
    });
    writer.begin(QStringLiteral("notes"), fileName);
    const auto enough = qScopeGuard([] {
        NoMemory::fails = false;
    });
    NoMemory::fails = true;
    writer.write(doc, 1);
    writer.finish();
    writer.save(doc, fileName, 1);
    writer.runOnThread([] {
        throw std::bad_alloc();
    });
    writer.finish();
    QTRY_COMPARE(failures.size(), 1);
    QVERIFY2(failures.first().contains(QStringLiteral("not enough memory")), qPrintable(failures.first()));
    std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult();
    QVERIFY(result);
    QVERIFY(!result->ok);
    QVERIFY(result->outOfMemory);
    QCOMPARE(strokesIn(fileName), size_t(1));
    NoMemory::fails = false;
    writer.write(doc, 2);
    writer.finish();
    writer.save(doc, fileName, 2);
    writer.finish();
    QTRY_COMPARE(told.written, std::vector<quint64>{2});
    result = writer.takeSaveResult();
    QVERIFY(result);
    QVERIFY(result->ok);
    QVERIFY(!result->outOfMemory);
    QCOMPARE(strokesIn(fileName), size_t(2));
}

// A save that writes its file in place has a copy of it all beside it until the file is whole: the
// folder for copies was made for one, and none is left.
void TestRecovery::savingInPlaceKeepsACopyMeanwhile()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    const LockedFolder locked("what was there");
    QVERIFY(locked.isReady());
    if (canWriteInto(locked.path())) {
        QSKIP("folder permissions do not stop root from writing");
    }
    QTemporaryDir dir;
    const QString copies = dir.filePath(QStringLiteral("recovery"));
    Recovery::Writer writer(copies);
    writer.begin(QStringLiteral("notes"), locked.file());
    // Beside a file that can be replaced, none is needed.
    writer.save(documentWithStrokes(3), dir.filePath(QStringLiteral("elsewhere.qink")), 1);
    writer.finish();
    QVERIFY(!QFile::exists(copies));
    writer.save(documentWithStrokes(3), locked.file(), 2);
    writer.finish();
    writer.takeSaveResult();
    const std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult();
    QVERIFY(result);
    QVERIFY(result->ok);
    Document read;
    QVERIFY(read.loadQInk(locked.file()));
    QCOMPARE(read.pages[0].elements().size(), size_t(3));
    QVERIFY(QFile::exists(copies));
    QCOMPARE(QDir(copies).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList());
#endif
}

// A save in place that fails puts the file back; the copy made for it goes too, unless there was
// one before: that one now has what the file was to have.
void TestRecovery::failedSaveInPlaceLeavesNoCopyButTheOneBefore()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    const LockedFolder locked("what was there");
    QVERIFY(locked.isReady());
    if (canWriteInto(locked.path())) {
        QSKIP("folder permissions do not stop root from writing");
    }
    QTemporaryDir dir;
    Document doc = documentWithPdf();
    const QString whole = dir.filePath(QStringLiteral("whole.qink"));
    QVERIFY(doc.saveQInk(whole));
    const QString copies = dir.filePath(QStringLiteral("recovery"));
    Recovery::Writer writer(copies);
    writer.begin(QStringLiteral("notes"), locked.file());
    // The disk fills up only as the file itself is written: until then the save is made elsewhere.
    const auto saveWithoutRoom = [&] {
        std::optional<FileSizeLimit> limit;
        QInkDoc::setInPlaceBeginsForTests([&] {
            limit.emplace(static_cast<rlim_t>(QFileInfo(whole).size() - 1));
        });
        writer.save(doc, locked.file(), 1);
        writer.finish();
        QInkDoc::setInPlaceBeginsForTests({});
        const std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult();
        return limit && limit->isSet() && result && !result->ok;
    };
    const auto copiesThere = [&copies] {
        return QDir(copies).entryList({QStringLiteral("*.qink")}, QDir::Files).size();
    };
    QVERIFY(saveWithoutRoom());
    QFile file(locked.file());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("what was there"));
    QVERIFY(QFile::exists(copies));
    QCOMPARE(copiesThere(), 0);
    writer.write(doc, 1);
    writer.finish();
    QCOMPARE(copiesThere(), 1);
    QVERIFY(saveWithoutRoom());
    QCOMPARE(copiesThere(), 1);
#endif
}

void TestRecovery::pruneRemovesOnlyOldDiscarded()
{
    QTemporaryDir dir;
    const QString discarded = dir.path() + QStringLiteral("/discarded/");
    QVERIFY(QDir().mkpath(discarded));
    for (const QString &name : {QStringLiteral("old.qink"), QStringLiteral("old.json"), QStringLiteral("young.qink"), QStringLiteral("young.json")}) {
        QFile file(discarded + name);
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    QVERIFY(setAge(discarded + QStringLiteral("old.qink"), 8));
    QVERIFY(setAge(discarded + QStringLiteral("old.json"), 8));
    QVERIFY(setAge(discarded + QStringLiteral("young.qink"), 6));
    QVERIFY(setAge(discarded + QStringLiteral("young.json"), 6));
    // A copy not discarded is never pruned, however old.
    QString leftover;
    {
        Recovery::Copy copy(dir.path(), QStringLiteral("left"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("left"))));
        leftover = copy.path();
    }
    QVERIFY(setAge(leftover, 30));

    Recovery::prune(dir.path(), QDateTime::currentDateTimeUtc());
    QCOMPARE(QDir(discarded).entryList(QDir::Files, QDir::Name), QStringList({QStringLiteral("young.json"), QStringLiteral("young.qink")}));
    QVERIFY(QFile::exists(leftover));
}

void TestRecovery::leftoverForFindsByOriginal()
{
    QTemporaryDir dir;
    const QString original = dir.filePath(QStringLiteral("doc.qink"));
    {
        Recovery::Copy copy(dir.path() + QStringLiteral("/recovery"), QStringLiteral("doc"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("doc"), original)));
        Recovery::Copy other(dir.path() + QStringLiteral("/recovery"), QStringLiteral("other"), QDateTime::currentDateTime());
        QVERIFY(other.write(documentWithStrokes(1), infoFor(QStringLiteral("other"), dir.filePath(QStringLiteral("other.qink")))));
        other.remove();
    }
    const std::optional<Recovery::Leftover> found = Recovery::leftoverFor(dir.path() + QStringLiteral("/recovery"), original);
    QVERIFY(found);
    QCOMPARE(found->info.original, original);
    // The same file named another way.
    QVERIFY(Recovery::leftoverFor(dir.path() + QStringLiteral("/recovery"), dir.path() + QStringLiteral("/./doc.qink")));
    QVERIFY(!Recovery::leftoverFor(dir.path() + QStringLiteral("/recovery"), dir.filePath(QStringLiteral("other.qink"))));
    QVERIFY(!Recovery::leftoverFor(dir.path() + QStringLiteral("/recovery"), QString()));
}

void TestRecovery::claimedLeftoverIsNotOffered()
{
    QTemporaryDir dir;
    {
        Recovery::Copy copy(dir.path(), QStringLiteral("Lecture"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("Lecture"))));
    }
    const std::vector<Recovery::Leftover> found = Recovery::leftovers(dir.path());
    QCOMPARE(found.size(), size_t(1));
    std::shared_ptr<QLockFile> claim = Recovery::claimLeftover(found.front());
    QVERIFY(claim);
    QVERIFY(Recovery::leftovers(dir.path()).empty());
    QVERIFY(!Recovery::claimLeftover(found.front()));
    claim.reset();
    QCOMPARE(Recovery::leftovers(dir.path()).size(), size_t(1));
    // Restored and removed by another QInk since it was listed.
    Recovery::removeLeftover(found.front());
    QVERIFY(!Recovery::claimLeftover(found.front()));
    QVERIFY(QDir(dir.path()).isEmpty()); // no lock left either
}

void TestRecovery::longNamesAreCut_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("cut");
    const QString family = QStringLiteral("\U0001F468\u200D\U0001F469\u200D\U0001F467"); // one character of 18 bytes
    QTest::newRow("short") << QStringLiteral("Lecture") << QStringLiteral("Lecture");
    QTest::newRow("as long as may be") << QString(150, u'a') << QString(150, u'a');
    QTest::newRow("latin") << QString(240, u'a') << QString(150, u'a');
    QTest::newRow("three bytes each") << QString(75, QChar(0x6570)) << QString(50, QChar(0x6570));
    QTest::newRow("characters of several") << family.repeated(12) << family.repeated(8);
}

// A name a document can be saved under is one its copies can be written under.
void TestRecovery::longNamesAreCut()
{
    QFETCH(QString, name);
    QFETCH(QString, cut);
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), name, QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithPdf(), infoFor(name)));
    QCOMPARE(QFileInfo(copy.path()).completeBaseName().section(u' ', 1, -2), cut);
    copy.discard();
    QCOMPARE(QDir(dir.path() + QStringLiteral("/discarded")).entryList({QStringLiteral("*.qink")}, QDir::Files).size(), 1);
}

void TestRecovery::isInFolderFindsCopies()
{
    QTemporaryDir dir;
    const QDir top(dir.path());
    QVERIFY(top.mkpath(QStringLiteral("recovery/discarded")) && top.mkpath(QStringLiteral("recovery2")));
    for (const char *name : {"recovery/a", "recovery/discarded/b", "recovery2/c", "d"}) {
        QFile file(top.filePath(QString::fromLatin1(name)));
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    const QString folder = top.filePath(QStringLiteral("recovery"));
    QVERIFY(Recovery::isInFolder(folder, top.filePath(QStringLiteral("recovery/a"))));
    QVERIFY(Recovery::isInFolder(folder, top.filePath(QStringLiteral("recovery/discarded/b"))));
    QVERIFY(Recovery::isInFolder(folder, top.filePath(QStringLiteral("recovery2/../recovery/a"))));
    QVERIFY(!Recovery::isInFolder(folder, top.filePath(QStringLiteral("recovery2/c"))));
    QVERIFY(!Recovery::isInFolder(folder, top.filePath(QStringLiteral("d"))));
    QVERIFY(!Recovery::isInFolder(top.filePath(QStringLiteral("none")), top.filePath(QStringLiteral("d"))));
#ifdef Q_OS_UNIX
    // Through a link, as a synced or moved data folder is.
    QVERIFY(QFile::link(folder, top.filePath(QStringLiteral("link"))));
    QVERIFY(Recovery::isInFolder(folder, top.filePath(QStringLiteral("link/discarded/b"))));
    QVERIFY(Recovery::isInFolder(top.filePath(QStringLiteral("link")), top.filePath(QStringLiteral("recovery/a"))));
#endif
}

void TestRecovery::writerWritesOnItsThread()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    Told told(writer);
    QThread *ranOn = nullptr;
    writer.runOnThread([&ranOn]() {
        ranOn = QThread::currentThread();
    });
    writer.begin(QStringLiteral("notes"), QString());
    writer.write(documentWithStrokes(2), 7);
    writer.finish();
    QVERIFY(ranOn);
    QVERIFY(ranOn != QThread::currentThread());
    QCOMPARE(ranOn, writer.workThread());
    const QStringList copies = copiesIn(dir.path());
    QCOMPARE(copies.size(), 1);
    QVERIFY(copies[0].contains(QStringLiteral(" notes ")));
    QCOMPARE(strokesIn(dir.filePath(copies[0])), size_t(2));
    QTRY_COMPARE(told.written, std::vector<quint64>{7});
}

void TestRecovery::newestWriteWins()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    Told told(writer);
    writer.begin(QStringLiteral("notes"), QString());
    Blocker blocker;
    blocker.block(writer);
    writer.write(documentWithStrokes(1), 1);
    writer.write(documentWithStrokes(2), 2);
    writer.write(documentWithStrokes(3), 3);
    blocker.release.release();
    writer.finish();
    QTRY_COMPARE(told.written, std::vector<quint64>{3});
    QCOMPARE(strokesIn(dir.filePath(copiesIn(dir.path()).value(0))), size_t(3));
}

void TestRecovery::waitingSnapshotIsReplaced()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    writer.begin(QStringLiteral("notes"), QString());
    Blocker blocker;
    blocker.block(writer);
    writer.write(documentWithStrokes(1), 1);
    writer.write(documentWithStrokes(2), 2);
    writer.write(documentWithStrokes(3), 3);
    QCOMPARE(writer.waitingStamp(), quint64(3));
    QCOMPARE(writer.postedJobs(), 1);
    blocker.release.release();
    writer.finish();
    QCOMPARE(writer.waitingStamp(), quint64(0));
    QCOMPARE(writer.postedJobs(), 0);
}

void TestRecovery::removeAfterWriteLeavesNothing()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    Told told(writer);
    writer.begin(QStringLiteral("notes"), QString());
    writer.write(documentWithStrokes(1), 1);
    writer.finish();
    QCOMPARE(copiesIn(dir.path()).size(), 1);
    Blocker blocker;
    blocker.block(writer);
    writer.write(documentWithStrokes(2), 2);
    writer.remove();
    blocker.release.release();
    writer.finish();
    QVERIFY(copiesIn(dir.path()).isEmpty());
    QVERIFY(QDir(dir.path()).entryList(QDir::Files).isEmpty());
    QTRY_COMPARE(told.written, std::vector<quint64>{1});
}

void TestRecovery::writeAfterRemoveIsKept()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    writer.begin(QStringLiteral("notes"), QString());
    Blocker blocker;
    blocker.block(writer);
    writer.write(documentWithStrokes(1), 1);
    writer.remove();
    writer.write(documentWithStrokes(2), 2);
    blocker.release.release();
    writer.finish();
    QCOMPARE(copiesIn(dir.path()).size(), 1);
    QCOMPARE(strokesIn(dir.filePath(copiesIn(dir.path())[0])), size_t(2));
}

void TestRecovery::writerFinishesQueuedWorkBeforeItGoes()
{
    QTemporaryDir dir;
    {
        Recovery::Writer writer(dir.path());
        writer.begin(QStringLiteral("notes"), QString());
        writer.write(documentWithStrokes(40), 1);
    }
    QCOMPARE(copiesIn(dir.path()).size(), 1);
    QCOMPARE(strokesIn(dir.filePath(copiesIn(dir.path())[0])), size_t(40));
    // The window is gone: its copy is a leftover now.
    QCOMPARE(Recovery::leftovers(dir.path()).size(), size_t(1));
}

void TestRecovery::beginStartsANewCopy()
{
    QTemporaryDir dir;
    const QString original = dir.filePath(QStringLiteral("talk.qink"));
    QVERIFY(documentWithStrokes(1).saveQInk(original));
    Recovery::Writer writer(dir.path() + QStringLiteral("/recovery"));
    writer.begin(QStringLiteral("first"), QString());
    writer.write(documentWithStrokes(1), 1);
    writer.finish(); // a snapshot still waiting at begin() is dropped
    writer.begin(QStringLiteral("talk"), original);
    writer.write(documentWithStrokes(2), 2);
    writer.finish();
    const QStringList copies = copiesIn(dir.path() + QStringLiteral("/recovery"));
    QCOMPARE(copies.size(), 2);
    QVERIFY(copies[0] != copies[1]);
    // The first copy was let go of: a leftover. The second belongs to the writer.
    const std::vector<Recovery::Leftover> leftovers = Recovery::leftovers(dir.path() + QStringLiteral("/recovery"));
    QCOMPARE(leftovers.size(), size_t(1));
    QCOMPARE(leftovers[0].info.docName, QStringLiteral("first"));
    writer.remove(); // the second
    writer.finish();
    QCOMPARE(copiesIn(dir.path() + QStringLiteral("/recovery")).size(), 1);
    // The description of the second had the file's fingerprint.
    Document newer = documentWithStrokes(3);
    newer.setFromNewerVersion(true);
    writer.write(newer, 3);
    writer.finish();
    QFile json(dir.path() + QStringLiteral("/recovery/")
               + copiesIn(dir.path() + QStringLiteral("/recovery")).filter(QStringLiteral(" talk ")).value(0).chopped(5) + QStringLiteral(".json"));
    QVERIFY(json.open(QIODevice::ReadOnly));
    const std::optional<Recovery::Info> info = Recovery::Info::fromJson(json.readAll());
    QVERIFY(info);
    QVERIFY(info->fromNewerVersion);
    QCOMPARE(info->original, original);
    QCOMPARE(info->fingerprint, Recovery::fingerprint(original));
}

void TestRecovery::failedWriteIsReported()
{
    QTemporaryDir dir;
    const QString notAFolder = dir.filePath(QStringLiteral("file"));
    QFile file(notAFolder);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    Recovery::Writer writer(notAFolder);
    Told told(writer);
    writer.begin(QStringLiteral("notes"), QString());
    writer.write(documentWithStrokes(1), 1);
    writer.finish();
    QTRY_COMPARE(told.failed.size(), 1);
    QVERIFY(!told.failed[0].isEmpty());
    QVERIFY(told.written.empty());
}

void TestRecovery::writesPicturesWhileTheyAreShared()
{
    QImage pixels(400, 300, QImage::Format_ARGB32);
    for (int y = 0; y < pixels.height(); ++y) {
        for (int x = 0; x < pixels.width(); ++x) {
            pixels.setPixel(x, y, qRgba(x % 256, y % 256, (x * y) % 256, 255));
        }
    }
    Document doc;
    Image pasted(QPointF(10, 10));
    pasted.m_image = pixels;
    doc.pages.edit(0).appendElement(pasted.clone());
    const auto *original = dynamic_cast<const Image *>(doc.pages[0].elements()[0].get());
    QVERIFY(original);

    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    writer.begin(QStringLiteral("picture"), QString());
    writer.write(doc, 1);
    // Encoded here at the same time as there.
    const QByteArray png = original->fileData();
    writer.finish();

    Document reloaded;
    QVERIFY(reloaded.loadQInk(dir.filePath(copiesIn(dir.path()).value(0))));
    const auto *restored = dynamic_cast<const Image *>(reloaded.pages[0].elements()[0].get());
    QVERIFY(restored);
    QCOMPARE(restored->fileData(), png);
    QCOMPARE(restored->entryName(), original->entryName());
}

void TestRecovery::newerDescriptionIsNotRead()
{
    Recovery::Info info = infoFor(QStringLiteral("later"));
    QByteArray json = info.toJson();
    QVERIFY(Recovery::Info::fromJson(json));
    json.replace("\"version\": 1", "\"version\": 2");
    QVERIFY(json.contains("\"version\": 2"));
    QVERIFY(!Recovery::Info::fromJson(json));
}

void TestRecovery::leftoverForFollowsLinks()
{
#ifdef Q_OS_WIN
    QSKIP("QFile::link makes a shortcut on Windows, not a link the file system follows");
#endif
    QTemporaryDir dir;
    const QString original = dir.filePath(QStringLiteral("doc.qink"));
    QVERIFY(documentWithStrokes(1).saveQInk(original));
    const QString linked = dir.filePath(QStringLiteral("link.qink"));
    QVERIFY(QFile::link(original, linked));
    {
        Recovery::Copy copy(dir.path() + QStringLiteral("/recovery"), QStringLiteral("doc"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("doc"), original)));
    }
    QVERIFY(Recovery::leftoverFor(dir.path() + QStringLiteral("/recovery"), linked));
}

void TestRecovery::pruneTidiesOrphans()
{
    QTemporaryDir dir;
    const QString folder = dir.path();
    // A copy whose description was never written, and what a write cut short leaves.
    for (const QString &name : {QStringLiteral("old orphan.qink"), QStringLiteral("young orphan.qink"), QStringLiteral("cut.qink.AbCdEf")}) {
        QFile file(folder + QLatin1Char('/') + name);
        QVERIFY(file.open(QIODevice::WriteOnly));
    }
    QVERIFY(setAge(folder + QStringLiteral("/old orphan.qink"), 8));
    QVERIFY(setAge(folder + QStringLiteral("/young orphan.qink"), 1));
    QVERIFY(setAge(folder + QStringLiteral("/cut.qink.AbCdEf"), 8));
    // A leftover, however old, stays: it waits to be offered.
    QString leftover;
    {
        Recovery::Copy copy(folder, QStringLiteral("left"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithStrokes(1), infoFor(QStringLiteral("left"))));
        leftover = copy.path();
    }
    QVERIFY(setAge(leftover, 30));
    // A live copy's file not yet described stays too.
    Recovery::Copy live(folder, QStringLiteral("live"), QDateTime::currentDateTime());
    QVERIFY(live.write(documentWithStrokes(1), infoFor(QStringLiteral("live"))));
    QVERIFY(QFile::remove(baseOf(live.path()) + QStringLiteral(".json")));
    QVERIFY(setAge(live.path(), 30));

    Recovery::prune(folder, QDateTime::currentDateTimeUtc());
    QVERIFY(!QFile::exists(folder + QStringLiteral("/old orphan.qink")));
    QVERIFY(!QFile::exists(folder + QStringLiteral("/cut.qink.AbCdEf")));
    QVERIFY(QFile::exists(folder + QStringLiteral("/young orphan.qink")));
    QVERIFY(QFile::exists(leftover));
    QVERIFY(QFile::exists(live.path()));
}

namespace
{
Qt::HANDLE freedOn = nullptr;
void recordFreeing(void *)
{
    freedOn = QThread::currentThreadId();
}
}

// A snapshot's pictures and fonts are freed where they were made, never on the writer's thread.
void TestRecovery::writtenSnapshotIsFreedOnTheMainThread()
{
    freedOn = nullptr;
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    writer.begin(QStringLiteral("picture"), QString());
    static uchar pixels[4 * 4 * 4] = {};
    {
        Document doc;
        Image pasted(QPointF(10, 10));
        pasted.m_image = QImage(pixels, 4, 4, QImage::Format_ARGB32, recordFreeing, nullptr);
        doc.pages.edit(0).appendElement(pasted.clone());
        writer.write(std::move(doc), 1);
    }
    QVERIFY(!freedOn); // the writer holds the last of it
    writer.finish();
    QTRY_VERIFY(freedOn);
    QCOMPARE(freedOn, QThread::currentThreadId());
}

// Save writes the document's file on the writer's thread and keeps the outcome for the main thread.
void TestRecovery::saveWritesTheFile()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    int done = 0;
    QObject context;
    QObject::connect(&writer, &Recovery::Writer::saveDone, &context, [&done]() {
        ++done;
    });
    Qt::HANDLE savedOn = nullptr;
    Blocker blocker;
    blocker.block(writer);
    writer.save(documentWithStrokes(3), fileName, 7);
    writer.runOnThread([&savedOn, fileName]() {
        if (QFile::exists(fileName)) {
            savedOn = QThread::currentThreadId();
        }
    });
    QVERIFY(!QFile::exists(fileName));
    blocker.release.release();
    writer.finish();
    QVERIFY(savedOn && savedOn != QThread::currentThreadId());
    QCOMPARE(strokesIn(fileName), size_t(3));
    const std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult();
    QVERIFY(result);
    QCOMPARE(result->fileName, fileName);
    QCOMPARE(result->id, quint64(7));
    QVERIFY(result->ok);
    QVERIFY(!writer.takeSaveResult());
    QTRY_COMPARE(done, 1);
}

// A save asked before a remove is on disk before the copy goes: the work is always somewhere.
void TestRecovery::saveRunsInOrderWithCopyJobs()
{
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("recovery"));
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Recovery::Writer writer(folder);
    writer.begin(QStringLiteral("saved"), QString());
    writer.write(documentWithStrokes(1), 1);
    writer.finish();
    QCOMPARE(copiesIn(folder).size(), 1);
    Blocker blocker;
    blocker.block(writer);
    writer.save(documentWithStrokes(2), fileName, 2);
    bool savedThen = false;
    bool copyThen = false;
    writer.runOnThread([&]() {
        savedThen = QFile::exists(fileName);
        copyThen = !copiesIn(folder).isEmpty();
    });
    writer.remove();
    blocker.release.release();
    writer.finish();
    QVERIFY(savedThen);
    QVERIFY(copyThen);
    QVERIFY(copiesIn(folder).isEmpty());
}

// Starting a new copy or removing the old one never drops a save asked for before.
void TestRecovery::saveOutlivesRemoveAndBegin()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    Blocker blocker;
    blocker.block(writer);
    writer.save(documentWithStrokes(2), fileName, 1);
    writer.remove();
    writer.begin(QStringLiteral("other"), QString());
    writer.discard();
    blocker.release.release();
    writer.finish();
    QCOMPARE(strokesIn(fileName), size_t(2));
    QVERIFY(writer.takeSaveResult());
    QVERIFY(!writer.takeSaveResult());
}

void TestRecovery::failedSaveIsReported()
{
    QTemporaryDir dir;
    const QString notAFolder = dir.filePath(QStringLiteral("file"));
    QFile file(notAFolder);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    const QString fileName = notAFolder + QStringLiteral("/saved.qink");
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    Told told(writer);
    writer.save(documentWithStrokes(1), fileName, 5);
    writer.finish();
    const std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult();
    QVERIFY(result);
    QCOMPARE(result->fileName, fileName);
    QCOMPARE(result->id, quint64(5));
    QVERIFY(!result->ok);
    QVERIFY(!QFile::exists(fileName));
    // A save is not a copy: its failure is told with its result only.
    QCoreApplication::processEvents();
    QVERIFY(told.failed.isEmpty());
}

void TestRecovery::savedSnapshotIsFreedOnTheMainThread()
{
    freedOn = nullptr;
    QTemporaryDir dir;
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    static uchar pixels[4 * 4 * 4] = {};
    {
        Document doc;
        Image pasted(QPointF(10, 10));
        pasted.m_image = QImage(pixels, 4, 4, QImage::Format_ARGB32, recordFreeing, nullptr);
        doc.pages.edit(0).appendElement(pasted.clone());
        writer.save(std::move(doc), dir.filePath(QStringLiteral("picture.qink")), 1);
    }
    QVERIFY(!freedOn); // the writer holds the last of it
    writer.finish();
    QTRY_VERIFY(freedOn);
    QCOMPARE(freedOn, QThread::currentThreadId());
}

void TestRecovery::saveResultsComeInOrder()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    writer.save(documentWithStrokes(1), dir.filePath(QStringLiteral("a.qink")), 1);
    writer.save(documentWithStrokes(1), dir.filePath(QStringLiteral("b/b.qink")), 2);
    writer.save(documentWithStrokes(1), dir.filePath(QStringLiteral("c.qink")), 3);
    writer.finish();
    std::vector<std::pair<quint64, bool>> results;
    while (const std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult()) {
        results.emplace_back(result->id, result->ok);
    }
    QCOMPARE(results, (std::vector<std::pair<quint64, bool>>{{1, true}, {2, false}, {3, true}}));
}

// A copy's PDF is written once: later copies of the same document leave it as it is.
void TestRecovery::pdfWrittenOnceAcrossCopies()
{
    QTemporaryDir dir;
    Document doc = documentWithPdf();
    Recovery::Copy copy(dir.path(), QStringLiteral("pdf"), QDateTime::currentDateTime());
    QVERIFY(copy.write(doc, infoFor(QStringLiteral("pdf"))));
    const QString pdf = pdfBeside(copy.path(), doc);
    QVERIFY(QFile::exists(pdf));
    QCOMPARE(copy.pdfsWritten(), 1);
    QVERIFY(setAge(pdf, 1));
    const QDateTime before = QFileInfo(pdf).lastModified();

    doc.pages.edit(0).appendElement(documentWithStrokes(1).pages[0].elements().front()->clone());
    QVERIFY(copy.write(doc, infoFor(QStringLiteral("pdf"))));
    QCOMPARE(copy.pdfsWritten(), 1);
    QCOMPARE(QFileInfo(pdf).lastModified(), before);
    QCOMPARE(strokesIn(copy.path()), size_t(2));
}

// The copy itself holds the notes only: its PDF is beside it.
void TestRecovery::copyContainerHasNoPdf()
{
    QTemporaryDir dir;
    const Document doc = documentWithPdf();
    Recovery::Copy copy(dir.path(), QStringLiteral("pdf"), QDateTime::currentDateTime());
    QVERIFY(copy.write(doc, infoFor(QStringLiteral("pdf"))));
    QFile file(copy.path());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const std::unique_ptr<Container::Reader> reader = Container::Reader::open(file.readAll());
    QVERIFY(reader);
    QVERIFY(reader->contains(QStringLiteral("document.xml")));
    QVERIFY(!reader->contains(doc.pages[0].pdf()->entryName));
    QVERIFY(QFileInfo(copy.path()).size() < doc.pages[0].pdf()->data.size());
}

// A leftover showing a PDF opens with it, asking its password once.
void TestRecovery::leftoverWithPdfRestores()
{
    QTemporaryDir dir;
    {
        Recovery::Copy copy(dir.path(), QStringLiteral("locked"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithPdf(3, "s3cret"), infoFor(QStringLiteral("locked"))));
    }
    const std::vector<Recovery::Leftover> leftovers = Recovery::leftovers(dir.path());
    QCOMPARE(leftovers.size(), size_t(1));
    int asked = 0;
    Document restored;
    QVERIFY(restored.loadQInk(leftovers[0].copyPath, [&asked](const QString &, bool) {
        ++asked;
        return std::optional<QByteArray>("s3cret");
    }));
    QCOMPARE(asked, 1);
    QCOMPARE(restored.pages.size(), size_t(2));
    QCOMPARE(restored.pages[0].elements().size(), size_t(3));
    QVERIFY(restored.pages[0].pdf() == restored.pages[1].pdf());
    QCOMPARE(restored.pages[1].pdfPage(), 1);
    const QImage picture = Pdf::Reader(restored.pages[1].pdf()).render(1, QSize(200, 300));
    QVERIFY(!picture.isNull());
    QCOMPARE(QColor(picture.pixel(40, 80)), QColor(Qt::red));
}

void TestRecovery::removeDeletesThePdfFolder()
{
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), QStringLiteral("done"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithPdf(), infoFor(QStringLiteral("done"))));
    QVERIFY(QDir(baseOf(copy.path()) + QStringLiteral(".pdfs")).exists());
    copy.remove();
    QVERIFY(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());

    // A leftover removed goes with its PDFs too.
    {
        Recovery::Copy left(dir.path(), QStringLiteral("left"), QDateTime::currentDateTime());
        QVERIFY(left.write(documentWithPdf(), infoFor(QStringLiteral("left"))));
    }
    const std::vector<Recovery::Leftover> leftovers = Recovery::leftovers(dir.path());
    QCOMPARE(leftovers.size(), size_t(1));
    Recovery::removeLeftover(leftovers[0]);
    QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList());
}

// Discarded, a copy takes its PDFs along, and opens from discarded/ as the manual says.
void TestRecovery::discardMovesThePdfFolder()
{
    QTemporaryDir dir;
    const QString discarded = dir.path() + QStringLiteral("/discarded/");
    Recovery::Copy copy(dir.path(), QStringLiteral("oops"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithPdf(2), infoFor(QStringLiteral("oops"))));
    const QString name = QFileInfo(copy.path()).fileName();
    copy.discard();
    QVERIFY(QDir(dir.path()).entryList({QStringLiteral("*.pdfs")}, QDir::Dirs).isEmpty());
    QVERIFY(QDir(discarded + baseOf(name) + QStringLiteral(".pdfs")).exists());
    Document opened;
    QVERIFY(opened.loadQInk(discarded + name));
    QVERIFY(opened.pages[1].hasPdf());
    QCOMPARE(opened.pages[0].elements().size(), size_t(2));

    // A leftover discarded from the list goes the same way.
    {
        Recovery::Copy left(dir.path(), QStringLiteral("left"), QDateTime::currentDateTime());
        QVERIFY(left.write(documentWithPdf(), infoFor(QStringLiteral("left"))));
    }
    const std::vector<Recovery::Leftover> leftovers = Recovery::leftovers(dir.path());
    QCOMPARE(leftovers.size(), size_t(1));
    Recovery::discardLeftover(dir.path(), leftovers[0]);
    QVERIFY(QDir(dir.path()).entryList({QStringLiteral("*.pdfs")}, QDir::Dirs).isEmpty());
    QVERIFY(QDir(discarded + baseOf(QFileInfo(leftovers[0].copyPath).fileName()) + QStringLiteral(".pdfs")).exists());
}

// What a later QInk keeps beside its copies is not this one's to delete, however old: only what a
// write of a copy or a description cut short leaves is known.
void TestRecovery::pruneLeavesUnknownKinds()
{
    QTemporaryDir dir;
    const auto oldFile = [&dir](const QString &name) {
        const QString path = dir.filePath(name);
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && setAge(path, 30);
    };
    const QStringList unknown = {QStringLiteral("a.preview"), QStringLiteral("a.qink.index"), QStringLiteral("a.qink.part01")};
    for (const QString &name : unknown) {
        QVERIFY(oldFile(name));
    }
    QVERIFY(oldFile(QStringLiteral("a.qink.AbCdEf")));
    QVERIFY(oldFile(QStringLiteral("a.json.GhIjKl")));

    Recovery::prune(dir.path(), QDateTime::currentDateTimeUtc());
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files, QDir::Name), unknown);
}

// PDFs whose copy is gone are deleted; those of a copy kept, or being written, stay.
void TestRecovery::pruneDeletesOrphanPdfFolders()
{
    QTemporaryDir dir;
    const QString folder = dir.path();
    const auto folderWithPdf = [](const QString &path) {
        QDir().mkpath(path);
        QFile file(path + QStringLiteral("/a.pdf"));
        return file.open(QIODevice::WriteOnly) && file.write("%PDF") == 4;
    };
    // Its copy gone: a crash cut the first write short, or the copy went another way.
    QVERIFY(folderWithPdf(folder + QStringLiteral("/orphan.pdfs")));
    // A leftover's, however old.
    QString leftover;
    {
        Recovery::Copy copy(folder, QStringLiteral("left"), QDateTime::currentDateTime());
        QVERIFY(copy.write(documentWithPdf(), infoFor(QStringLiteral("left"))));
        leftover = copy.path();
    }
    QVERIFY(setAge(leftover, 30));
    QVERIFY(setFolderAge(baseOf(leftover) + QStringLiteral(".pdfs"), 30));
    // A live copy's, its first .qink not yet written.
    Recovery::Copy live(folder, QStringLiteral("live"), QDateTime::currentDateTime());
    QVERIFY(live.write(documentWithPdf(), infoFor(QStringLiteral("live"))));
    QVERIFY(QFile::remove(live.path()));
    // Discarded: with an old copy, and with a young one.
    const QString discarded = folder + QStringLiteral("/discarded/");
    for (const QString &name : {QStringLiteral("old"), QStringLiteral("young")}) {
        QVERIFY(folderWithPdf(discarded + name + QStringLiteral(".pdfs")));
        QFile copy(discarded + name + QStringLiteral(".qink"));
        QVERIFY(copy.open(QIODevice::WriteOnly));
    }
    QVERIFY(setAge(discarded + QStringLiteral("old.qink"), 8));
    QVERIFY(setFolderAge(discarded + QStringLiteral("old.pdfs"), 8));
    QVERIFY(setAge(discarded + QStringLiteral("young.qink"), 6));
    QVERIFY(setFolderAge(discarded + QStringLiteral("young.pdfs"), 8));

    Recovery::prune(folder, QDateTime::currentDateTimeUtc());
    QVERIFY(!QDir(folder + QStringLiteral("/orphan.pdfs")).exists());
    QVERIFY(QDir(baseOf(leftover) + QStringLiteral(".pdfs")).exists());
    QVERIFY(QDir(baseOf(live.path()) + QStringLiteral(".pdfs")).exists());
    QVERIFY(!QDir(discarded + QStringLiteral("old.pdfs")).exists());
    QVERIFY(QDir(discarded + QStringLiteral("young.pdfs")).exists());
}

// A PDF the document no longer shows leaves the copy's folder once the copy no longer names it.
void TestRecovery::unusedPdfLeavesTheCopyFolder()
{
    QTemporaryDir dir;
    Recovery::Copy copy(dir.path(), QStringLiteral("pdf"), QDateTime::currentDateTime());
    QVERIFY(copy.write(documentWithPdf(), infoFor(QStringLiteral("pdf"))));
    QVERIFY(QDir(baseOf(copy.path()) + QStringLiteral(".pdfs")).exists());
    QVERIFY(copy.write(documentWithStrokes(2), infoFor(QStringLiteral("pdf"))));
    QVERIFY(!QDir(baseOf(copy.path()) + QStringLiteral(".pdfs")).exists());
    QCOMPARE(strokesIn(copy.path()), size_t(2));
}

// Saving in the background writes the whole document, its PDFs inside.
void TestRecovery::saveKeepsThePdfInside()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    const Document doc = documentWithPdf();
    const QString entry = doc.pages[0].pdf()->entryName;
    writer.save(documentWithPdf(), fileName, 1);
    writer.finish();
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const std::unique_ptr<Container::Reader> reader = Container::Reader::open(file.readAll());
    QVERIFY(reader);
    QVERIFY(reader->contains(entry));
    QVERIFY(!QDir(dir.filePath(QStringLiteral("saved.pdfs"))).exists());
}

void TestRecovery::copyUnderWayStops_data()
{
    QTest::addColumn<QString>("then");
    QTest::newRow("discard") << QStringLiteral("discard");
    QTest::newRow("remove") << QStringLiteral("remove");
    QTest::newRow("begin") << QStringLiteral("begin");
    QTest::newRow("save") << QStringLiteral("save");
}

// A copy being written stops when it is no longer wanted: the document is saved, discarded, let go
// of or replaced. Nothing waits for it, the copy before stays as it was, and stopping it is no
// failure.
void TestRecovery::copyUnderWayStops()
{
    QFETCH(QString, then);
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("recovery"));
    Recovery::Writer writer(folder);
    Told told(writer);
    writer.begin(QStringLiteral("notes"), QString());
    writer.write(documentWithStrokes(1), 1);
    writer.finish();
    // How long a whole copy of the long document takes.
    QElapsedTimer whole;
    whole.start();
    writer.write(longDocument(), 2);
    writer.finish();
    const qint64 wholeMs = whole.elapsed();
    QTRY_COMPARE(told.written, (std::vector<quint64>{1, 2}));
    writer.write(documentWithStrokes(1), 3);
    writer.finish();

    writer.write(longDocument(), 4);
    while (writer.waitingStamp() != 0 || writer.postedJobs() != 0) {
        QThread::yieldCurrentThread(); // until the thread has taken it
    }
    QElapsedTimer stopping;
    stopping.start();
    if (then == QLatin1String("discard")) {
        writer.discard();
    } else if (then == QLatin1String("remove")) {
        writer.remove();
    } else if (then == QLatin1String("begin")) {
        writer.begin(QStringLiteral("other"), QString());
    } else {
        writer.save(documentWithStrokes(5), dir.filePath(QStringLiteral("saved.qink")), 1);
    }
    writer.finish();
    QVERIFY2(stopping.elapsed() < wholeMs / 2, qPrintable(QStringLiteral("%1 of %2 ms").arg(stopping.elapsed()).arg(wholeMs)));
    QCoreApplication::processEvents();
    QCOMPARE(told.written, (std::vector<quint64>{1, 2, 3}));
    QVERIFY(told.failed.isEmpty());
    if (then == QLatin1String("discard")) {
        const QString discarded = folder + QStringLiteral("/discarded");
        QCOMPARE(strokesIn(discarded + QLatin1Char('/') + copiesIn(discarded).value(0)), size_t(1)); // stamp 3's
    } else if (then == QLatin1String("save")) {
        QCOMPARE(strokesIn(dir.filePath(QStringLiteral("saved.qink"))), size_t(5));
        QCOMPARE(strokesIn(folder + QLatin1Char('/') + copiesIn(folder).value(0)), size_t(1)); // stamp 3's
    }
}

// A save tells how far it has come, up to 100, by its id.
void TestRecovery::saveReportsProgress()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    QList<int> percents;
    QObject context;
    QObject::connect(&writer, &Recovery::Writer::saveProgress, &context, [&percents](quint64 id, int percent) {
        QCOMPARE(id, quint64(7));
        percents.append(percent);
    });
    writer.save(longDocument(), dir.filePath(QStringLiteral("saved.qink")), 7);
    writer.finish();
    QTRY_VERIFY(!percents.isEmpty() && percents.last() == 100);
    QVERIFY2(percents.size() >= 10, qPrintable(QString::number(percents.size())));
}

void TestRecovery::cleanup()
{
    QInkDoc::SizeLimit::setMachineMemoryForTests(0);
}

// A save not yet confirmed stops before writing a file this machine would not open, and says how
// large it is; confirmed, it is written. The thread never waits for an answer.
void TestRecovery::saveStopsPastLimitUnlessConfirmed()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("saved.qink"));
    Recovery::Writer writer(dir.filePath(QStringLiteral("recovery")));
    QInkDoc::SizeLimit::setMachineMemoryForTests(2);
    writer.save(documentWithStrokes(3), fileName, 1, false);
    writer.finish();
    std::optional<Recovery::Writer::SaveResult> result = writer.takeSaveResult();
    QVERIFY(result);
    QVERIFY(!result->ok);
    QVERIFY(result->tooLarge);
    QVERIFY(result->measured);
    QVERIFY(result->measured->xml > 0);
    QVERIFY(!QFile::exists(fileName));

    writer.save(documentWithStrokes(3), fileName, 2, true);
    writer.finish();
    result = writer.takeSaveResult();
    QVERIFY(result);
    QVERIFY(result->ok);
    QVERIFY(!result->tooLarge);
    QVERIFY(result->measured);
    QInkDoc::SizeLimit::setMachineMemoryForTests(0); // to read it back
    QCOMPARE(strokesIn(fileName), size_t(3));
}

// Copies of unsaved work are written whatever their size: they never ask.
void TestRecovery::copiesNeverStopForSize()
{
    QTemporaryDir dir;
    Recovery::Writer writer(dir.path());
    QInkDoc::SizeLimit::setMachineMemoryForTests(2);
    writer.begin(QStringLiteral("notes"), QString());
    writer.write(documentWithStrokes(2), 7);
    writer.finish();
    QInkDoc::SizeLimit::setMachineMemoryForTests(0); // to read it back
    const QStringList copies = copiesIn(dir.path());
    QCOMPARE(copies.size(), 1);
    QCOMPARE(strokesIn(dir.filePath(copies[0])), size_t(2));
}

QTEST_GUILESS_MAIN(TestRecovery)
#include "tst_recovery.moc"
