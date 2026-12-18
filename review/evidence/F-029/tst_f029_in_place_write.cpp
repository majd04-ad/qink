// Evidence for F-029 (QInk review, area 01 "Saving and loading", commit 263abef).
// A Qt6::Test case on QInkCore alone: it states what should hold, and FAILS at the reviewed commit.
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

using namespace QInkDoc;

namespace
{

[[maybe_unused]] Stroke line(qreal y, qreal width = 2.0)
{
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(10, y), QPointF(60, y + 5), QPointF(100, y)});
    stroke.pressures = {1.0, 1.0, 1.0};
    stroke.color = QColor(0, 0, 255);
    stroke.penWidth = width;
    stroke.pattern = solidLinePattern;
    return stroke;
}

[[maybe_unused]] QByteArray bytesOf(const QString &fileName)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

[[maybe_unused]] const Stroke *strokeOf(const Document &document, size_t index)
{
    return dynamic_cast<const Stroke *>(document.pages.at(0).elements().at(index).get());
}

// A Xournal++ document of one page with these strokes, as Xournal++ 1.2 writes it.
[[maybe_unused]] QByteArray xournalpp(const QByteArray &strokes)
{
    return "<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal creator=\"xournalpp 1.2.3\" fileversion=\"4\">\n<title>t</title>\n"
           "<page width=\"595\" height=\"842\">\n<background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>\n<layer>\n"
           + strokes + "</layer>\n</page>\n</xournal>\n";
}

}

class TestF029 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void failedSaveKeepsTheOldFile();
    void failedSaveKeepsTheOldFileWhereNoTempFileCanBeMade();
};

namespace
{
// While this lives no file of this process may grow past the limit: a write fails part way, as
// on a full disk (EFBIG instead of ENOSPC).
struct FileSizeLimit {
    rlimit old{};
    explicit FileSizeLimit(rlim_t bytes)
    {
        std::signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &old);
        rlimit limited = old;
        limited.rlim_cur = bytes;
        setrlimit(RLIMIT_FSIZE, &limited);
    }
    ~FileSizeLimit()
    {
        setrlimit(RLIMIT_FSIZE, &old);
    }
};

Document largeDocument()
{
    Document document;
    QRandomGenerator random(7);
    for (int i = 0; i < 3000; ++i) {
        Stroke stroke = line(random.bounded(800.0));
        stroke.points.translate(random.bounded(400.0), 0);
        stroke.pressures = {random.bounded(1.0), random.bounded(1.0), random.bounded(1.0)};
        document.pages.edit(0).appendElement(stroke.clone());
    }
    return document;
}

Document smallDocument(int strokes)
{
    Document document;
    for (int i = 0; i < strokes; ++i) {
        document.pages.edit(0).appendElement(line(20 + 10 * i).clone());
    }
    return document;
}
}

// Belongs in tst_fileformat, beside failedSaveKeepsTheFile. Unix only (setrlimit). Passes.
void TestF029::failedSaveKeepsTheOldFile()
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(smallDocument(5).saveQInk(file));
    const QByteArray before = bytesOf(file);
    Document large = largeDocument();
    bool saved = true;
    {
        const FileSizeLimit limit(4096);
        saved = large.saveQInk(file);
    }
    qInfo() << "saved:" << saved << "files in the folder:" << QDir(dir.path()).entryList(QDir::Files | QDir::Hidden);
    QVERIFY(!saved);
    QCOMPARE(bytesOf(file), before); // the old document is still there
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 1); // and no temporary file
}

// Fails at 263abef: the old document is destroyed.
void TestF029::failedSaveKeepsTheOldFileWhereNoTempFileCanBeMade()
{
    if (geteuid() == 0) {
        QSKIP("root may create files anywhere: run this as an ordinary user");
    }
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("shared"));
    QVERIFY(QDir().mkpath(folder));
    const QString file = folder + QStringLiteral("/notes.qink");
    QVERIFY(smallDocument(5).saveQInk(file));
    // The user may write the file, but not create files in its folder.
    QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
    Document six = smallDocument(6);
    const bool inPlace = six.saveQInk(file); // works: QSaveFile's direct write fallback
    const QByteArray before = bytesOf(file);
    Document large = largeDocument();
    bool saved = true;
    {
        const FileSizeLimit limit(4096);
        saved = large.saveQInk(file);
    }
    const QByteArray after = bytesOf(file);
    Document reopened;
    const bool readable = reopened.loadQInk(file);
    QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qInfo() << "a save in this folder works:" << inPlace << "; the failing save returned" << saved << "; the file had" << before.size()
            << "bytes and now has" << after.size() << "; it can be opened:" << readable;
    QVERIFY(!saved);
    QVERIFY2(after == before, "the save failed and the document that was on disk is gone");
}

QTEST_MAIN(TestF029)
#include "tst_f029_in_place_write.moc"
