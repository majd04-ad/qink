// A stroke with a custom dash pattern, as the .xopp importer reads Xournal++'s style="cust: ..."
// (tst_xopp tests that it does), is written to a .qink as style="solid": Stroke::toXml() knows
// four names and writes "solid" for every other pattern. The dashes are gone when the file is
// opened again, and nothing says so.
//
// Qt6::Test case for tests/tst_xopp.cpp or tst_fileformat.cpp (links QInkCore). Fails at 263abef.
#include "core/formats/gzip.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestCustomDash : public QObject
{
    Q_OBJECT
private slots:
    void aCustomDashPatternSurvivesSaving();
};

void TestCustomDash::aCustomDashPatternSurvivesSaving()
{
    QTemporaryDir dir;
    const QString xopp = dir.filePath(QStringLiteral("dashes.xopp"));
    {
        QFile file(xopp);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QInkDoc::gzipCompress(R"(<?xml version="1.0" standalone="no"?><xournal creator="Xournal++ 1.3.8" fileversion="4"><page width="595" height="842">)"
                                         R"(<background type="solid" color="#ffffffff" style="plain"/><layer>)"
                                         R"(<stroke tool="pen" color="#000000ff" width="1.41" style="cust: 2.82 2.115 0.3525 1.41">10 10 200 10 200 200</stroke>)"
                                         R"(</layer></page></xournal>)"));
    }
    QInkDoc::Document imported;
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(imported, xopp, losses));
    QCOMPARE(losses, QInkDoc::XoppLosses());
    const auto patternOf = [](const QInkDoc::Document &doc) {
        return dynamic_cast<const QInkDoc::Stroke &>(*doc.pages.front().elements().front()).pattern;
    };
    const QVector<qreal> asImported = patternOf(imported);
    qInfo() << "pattern as imported:" << asImported;
    QCOMPARE(asImported, QVector<qreal>({2.0, 1.5, 0.25, 1.0}));

    const QString saved = dir.filePath(QStringLiteral("dashes.qink"));
    QVERIFY(imported.saveQInk(saved));
    QInkDoc::Document reopened;
    QVERIFY(reopened.loadQInk(saved));
    qInfo() << "pattern after save and open:" << patternOf(reopened) << "(solid is" << QInkDoc::solidLinePattern << ")";
    QCOMPARE(patternOf(reopened), asImported);
}

QTEST_MAIN(TestCustomDash)
#include "tst_f028_custom_dash_lost.moc"
