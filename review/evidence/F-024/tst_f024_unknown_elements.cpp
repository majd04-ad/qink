// F-024: the reader takes stroke, text, image and background elements wherever they stand: inside
// elements it does not know, and in any XML namespace. Links QInkCore. Fails at the reviewed commit.
#include "core/model/document.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QtTest>

using namespace QInkDoc;

namespace
{
const QByteArray Stroke1 = "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">1 1 2 2</stroke>";
QByteArray documentWith(const QByteArray &inPage)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk version=\"1.3.0\" docversion=\"8\">"
           "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer>"
        + Stroke1 + "</layer>" + inPage + "</page></QInk>";
}
int elementsRead(const QByteArray &xml)
{
    Document document;
    if (!document.fromQInkXml(xml)) {
        return -1;
    }
    QStringList kinds;
    for (const auto &element : document.pages[0].elements()) {
        kinds << (dynamic_cast<Stroke *>(element.get()) ? "stroke" : dynamic_cast<Text *>(element.get()) ? "text" : "image");
    }
    qInfo() << "pages" << document.pages.size() << "page 1 holds" << kinds << "size" << document.pages[0].width() << "x" << document.pages[0].height();
    return int(document.pages[0].elements().size());
}
}

class TstF024 : public QObject
{
    Q_OBJECT
private slots:
    void contentOfUnknownElementsIsNotInk_data()
    {
        QTest::addColumn<QByteArray>("inPage");
        QTest::newRow("a bin of deleted strokes") << QByteArray("<deleted>" + Stroke1 + Stroke1 + "</deleted>");
        QTest::newRow("a template's page inside a page")
            << QByteArray("<template name=\"exam\"><page width=\"10\" height=\"10\"><background color=\"#000000ff\"/></page></template>");
        QTest::newRow("an embedded SVG drawing")
            << QByteArray("<object><svg xmlns=\"http://www.w3.org/2000/svg\"><text x=\"1\" y=\"2\">label</text><image href=\"a.png\"/></svg></object>");
        QTest::newRow("a stroke of another namespace") << QByteArray("<x:stroke xmlns:x=\"urn:example:other\" tool=\"pen\" pressures=\"1 1\">1 1 2 2</x:stroke>");
        QTest::newRow("a note with its own text element") << QByteArray("<comment author=\"B\"><text>see page 3</text></comment>");
    }
    void contentOfUnknownElementsIsNotInk()
    {
        QFETCH(QByteArray, inPage);
        // One stroke is the page's own. Whatever else the newer file holds is in elements this version
        // does not know: it may leave them out (and say so), or refuse the file; it must not show
        // their insides as the page's ink, nor take their settings for the page's.
        const int read = elementsRead(documentWith(inPage));
        QVERIFY2(read == 1 || read == -1, qPrintable(QStringLiteral("%1 elements on the page").arg(read)));
        Document document;
        QVERIFY(document.fromQInkXml(documentWith(inPage)));
        QCOMPARE(document.pages.size(), size_t(1));
        QCOMPARE(document.pages[0].backgroundColor(), QColor(Qt::white));
    }
};
QTEST_MAIN(TstF024)
#include "tst_f024_unknown_elements.moc"
