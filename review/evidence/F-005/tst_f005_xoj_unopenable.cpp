// F-005: a .xoj whose stroke has more widths than points, or no points at all, is imported;
// the .qink QInk then saves is one QInk refuses to open.
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore only). Fails at commit 263abef.
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using QInkDoc::Document;
using QInkDoc::Stroke;

class TestF005 : public QObject
{
    Q_OBJECT
private slots:
    void importedXojCanBeSavedAndOpenedAgain_data();
    void importedXojCanBeSavedAndOpenedAgain();
};

void TestF005::importedXojCanBeSavedAndOpenedAgain_data()
{
    QTest::addColumn<QByteArray>("strokes");
    // Xournal writes one width per point (the nominal width, then one per segment). One more
    // than that, as another program's exporter may write, is enough.
    QTest::newRow("one width too many") << QByteArray(R"(<stroke tool="pen" color="black" width="1.41 1.00 2.00">10 10 20 20</stroke>)");
    QTest::newRow("no points") << QByteArray(R"(<stroke tool="pen" color="black" width="1.41"></stroke><stroke tool="pen" color="black" width="1.41">10 10 20 20</stroke>)");
}

void TestF005::importedXojCanBeSavedAndOpenedAgain()
{
    QFETCH(QByteArray, strokes);
    QTemporaryDir dir;
    const QString xoj = dir.filePath(QStringLiteral("notes.xoj"));
    {
        QFile file(xoj);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"(<?xml version="1.0" standalone="no"?><xournal version="0.4.8"><title>Xournal document</title>)"
                   R"(<page width="612.00" height="792.00"><background type="solid" color="white" style="plain"/><layer>)"
                   + strokes + "</layer></page></xournal>");
    }
    Document imported;
    QVERIFY(imported.loadXOJ(xoj)); // imported without a word
    for (const auto &element : imported.pages.front().elements()) {
        const auto *stroke = dynamic_cast<const Stroke *>(element.get());
        QVERIFY(stroke);
        qInfo() << "imported stroke:" << stroke->points.size() << "points," << stroke->pressures.size() << "pressures";
    }

    // The user writes on it for an hour and saves: saving succeeds.
    const QString saved = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(imported.saveQInk(saved));

    // The file just saved must open again.
    Document reopened;
    QVERIFY2(reopened.loadQInk(saved), "QInk refuses to open the .qink file it has just saved");
    QCOMPARE(reopened.pages.size(), imported.pages.size());
}

QTEST_GUILESS_MAIN(TestF005)
#include "tst_f005_xoj_unopenable.moc"
