// Evidence for F-013 (QInk review, area 01 "Saving and loading", commit 263abef).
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

class TestF013 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void customPatternSurvivesQink();
    void xournalppCustomDashSurvivesQink();
};

// Both belong in tst_fileformat (the second also suits tst_xopp).
void TestF013::customPatternSurvivesQink()
{
    Document document;
    Stroke stroke = line(10);
    stroke.pattern = {3, 1.5}; // not one of solid, dash, dashdot, dot
    document.pages.edit(0).appendElement(stroke.clone());
    QTemporaryDir dir;
    QVERIFY(document.saveQInk(dir.filePath(QStringLiteral("d.qink"))));
    Document read;
    QVERIFY(read.loadQInk(dir.filePath(QStringLiteral("d.qink"))));
    QVERIFY(strokeOf(read, 0));
    qInfo() << "pattern saved:" << stroke.pattern << "read back:" << strokeOf(read, 0)->pattern;
    QCOMPARE(strokeOf(read, 0)->pattern, stroke.pattern);
}

void TestF013::xournalppCustomDashSurvivesQink()
{
    QTemporaryDir dir;
    const QString xopp = dir.filePath(QStringLiteral("d.xopp"));
    QVERIFY(writeGzipFile(xopp, xournalpp("<stroke tool=\"pen\" color=\"#000000ff\" width=\"2\" style=\"cust: 6 3\">10 10 100 10</stroke>\n")));
    Document imported;
    XoppLosses losses;
    QVERIFY(loadXopp(imported, xopp, losses));
    const QVector<qreal> shown = strokeOf(imported, 0)->pattern;
    QVERIFY(imported.saveQInk(dir.filePath(QStringLiteral("d.qink"))));
    Document read;
    QVERIFY(read.loadQInk(dir.filePath(QStringLiteral("d.qink"))));
    qInfo() << "pattern after the import:" << shown << "after saving as .qink and opening:" << strokeOf(read, 0)->pattern << "losses told:" << losses.size();
    QCOMPARE(strokeOf(read, 0)->pattern, shown);
}

QTEST_MAIN(TestF013)
#include "tst_f013_custom_dash.moc"
