// F-024, added by the verifier (v14): more of what the flat reader does. A probe: it prints what
// was read and asserts nothing. Links QInkCore.
#include "core/model/document.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include <QtTest>
using namespace QInkDoc;
static const QByteArray S = "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">1 1 2 2</stroke>";
static QByteArray doc(const QByteArray &inPage, const QByteArray &inLayer = {}, const QByteArray &rootAttr = "docversion=\"8\"")
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk version=\"1.3.0\" " + rootAttr + ">"
           "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer>" + S + inLayer + "</layer>" + inPage + "</page></QInk>";
}
class T : public QObject
{
    Q_OBJECT
private slots:
    void probe_data()
    {
        QTest::addColumn<QByteArray>("xml");
        QTest::newRow("text with a child element (rich text)") << doc({}, "<text matrix=\"1 0 0 0 1 0 5 5 1\" color=\"#000000ff\" font=\"Sans,12\">a<span weight=\"bold\">b</span></text>");
        QTest::newRow("svg text with tspan in unknown wrapper") << doc("<object><svg xmlns=\"http://www.w3.org/2000/svg\"><text x=\"1\"><tspan>l</tspan></text></svg></object>");
        QTest::newRow("stroke with a child element") << doc({}, "<stroke tool=\"pen\" pressures=\"1 1\">1 1 2 2<time>5</time></stroke>");
        QTest::newRow("background nested in unknown") << doc("<theme><background color=\"#000000ff\" style=\"graph\"/></theme>");
        QTest::newRow("second hidden layer") << doc("<layer hidden=\"true\">" + S + "</layer>");
        QTest::newRow("default namespace on root") << doc({}, {}, "docversion=\"7\" xmlns=\"https://example.org/qink/1\"");
        QTest::newRow("title holding text element") << QByteArray("<QInk docversion=\"7\"><title><text>x</text></title><page width=\"5\" height=\"5\"/></QInk>");
    }
    void probe()
    {
        QFETCH(QByteArray, xml);
        Document d;
        const bool ok = d.fromQInkXml(xml);
        QStringList kinds;
        if (ok)
            for (const auto &e : d.pages[0].elements())
                kinds << (dynamic_cast<Stroke *>(e.get()) ? "stroke" : dynamic_cast<Text *>(e.get()) ? "text" : "image");
        qInfo() << "opened" << ok << "pages" << (ok ? d.pages.size() : 0) << kinds << (ok ? d.pages[0].backgroundColor().name(QColor::HexArgb) : QString()) << (ok ? d.pages[0].background().styleName() : QString()) << "newer" << d.isFromNewerVersion();
    }
};
QTEST_MAIN(T)
#include "tst_f024_more_probes.moc"
