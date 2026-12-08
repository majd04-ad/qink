// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Recovery copies: their files, names, descriptions and locks, the leftovers of windows gone, and
// the thread that writes them.

#include "core/formats/recovery.h"
#include "core/model/document.h"
#include "core/model/stroke.h"
#include <QDir>
#include <QFile>
#include <QLockFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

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
        doc.pages[0].appendElement(stroke.clone());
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

}

class TestRecovery : public QObject
{
    Q_OBJECT

private slots:
    void copyNameHasTimeNameAndRandomPart();
    void writtenCopyOpensAsTheSnapshot();
    void infoRoundTrips();
    void fingerprintChangesWithContent();
    void lockedCopyIsNotALeftover();
    void releasedCopyIsALeftover();
    void removeLeavesNothing();
    void discardMovesToDiscarded();
    void pruneRemovesOnlyOldDiscarded();
    void leftoverForFindsByOriginal();
};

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
    // Same size and, set back, the same time: only the hash tells.
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("abce");
    QVERIFY(file.setFileTime(before->modified, QFileDevice::FileModificationTime));
    file.close();
    const std::optional<Recovery::Fingerprint> after = Recovery::fingerprint(fileName);
    QVERIFY(after);
    QCOMPARE(after->size, before->size);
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
    QFile live(dir.path() + QStringLiteral("/live.qink"));
    QVERIFY(live.open(QIODevice::WriteOnly));
    live.close();
    QVERIFY(setAge(live.fileName(), 30));

    Recovery::pruneDiscarded(dir.path(), QDateTime::currentDateTimeUtc());
    QCOMPARE(QDir(discarded).entryList(QDir::Files, QDir::Name), QStringList({QStringLiteral("young.json"), QStringLiteral("young.qink")}));
    QVERIFY(QFile::exists(live.fileName()));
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

QTEST_GUILESS_MAIN(TestRecovery)
#include "tst_recovery.moc"
