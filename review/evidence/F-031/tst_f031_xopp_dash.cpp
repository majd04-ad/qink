// Evidence for F-031 (QInk review, area 01 "Saving and loading", commit 263abef).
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

class TestF031 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void xournalppDashStaysDashThroughQInk();
};

// Belongs in tst_xopp.
void TestF031::xournalppDashStaysDashThroughQInk()
{
    QTemporaryDir dir;
    const QString xopp = dir.filePath(QStringLiteral("in.xopp"));
    QVERIFY(writeGzipFile(xopp, xournalpp("<stroke tool=\"pen\" color=\"#000000ff\" width=\"2\" style=\"dash\">10 20 100 20</stroke>\n"
                                          "<stroke tool=\"pen\" color=\"#000000ff\" width=\"2\" style=\"dot\">10 30 100 30</stroke>\n"
                                          "<stroke tool=\"pen\" color=\"#000000ff\" width=\"2\" style=\"cust: 6 3\">10 40 100 40</stroke>\n")));
    Document imported;
    XoppLosses losses;
    QVERIFY(loadXopp(imported, xopp, losses));
    qInfo() << "patterns in QInk (in pen widths):" << strokeOf(imported, 0)->pattern << strokeOf(imported, 1)->pattern << strokeOf(imported, 2)->pattern;
    const QString out = dir.filePath(QStringLiteral("out.xopp"));
    QVERIFY(saveXopp(imported, out, losses));
    const QByteArray xml = gzipDecompress(bytesOf(out)).value_or(QByteArray());
    qInfo().noquote() << "exported:" << xml.mid(xml.indexOf("<layer>"));
    // In Xournal++ "dash" is 6 3 and "dot" is 0.5 3, whatever the width; "cust: 6 3" is the same line as "dash".
    QVERIFY2(!xml.contains("cust: 12 6"), "a stroke that was style=\"dash\" in Xournal++ comes back with dashes twice as long");
    QVERIFY2(!xml.contains("cust: 1 6"), "a stroke that was style=\"dot\" in Xournal++ comes back with gaps twice as long");
}

QTEST_MAIN(TestF031)
#include "tst_f031_xopp_dash.moc"
