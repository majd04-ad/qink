// F-026: a docversion that is missing or not a whole number is read as 0 (toInt fails), MrWriter's:
// text sizes are multiplied by 96/72 and nothing warns. Links QInkCore. Fails at the reviewed commit.
#include "core/model/document.h"
#include "core/model/text.h"

#include <QtTest>

using namespace QInkDoc;

class TstF026 : public QObject
{
    Q_OBJECT
private slots:
    void textKeepsItsSize_data()
    {
        QTest::addColumn<QByteArray>("root");
        QTest::newRow("docversion 7") << QByteArray("<QInk version=\"1.0.0\" docversion=\"7\">");
        QTest::newRow("docversion 8") << QByteArray("<QInk version=\"1.1.0\" docversion=\"8\">");
        QTest::newRow("docversion 7.1") << QByteArray("<QInk version=\"1.1.0\" docversion=\"7.1\">");
        QTest::newRow("docversion 8-beta") << QByteArray("<QInk version=\"1.1.0\" docversion=\"8-beta\">");
        QTest::newRow("docversion ' 8'") << QByteArray("<QInk version=\"1.1.0\" docversion=\" 8 \">");
        QTest::newRow("no docversion, QInk 1.0 named") << QByteArray("<QInk version=\"1.0.0\">");
    }
    void textKeepsItsSize()
    {
        QFETCH(QByteArray, root);
        const QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + root
            + "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer>"
              "<text matrix=\"1 0 0 0 1 0 50 50 1\" color=\"#000000ff\" font=\"DejaVu Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1\">12 points</text>"
              "</layer></page></QInk>";
        Document document;
        QVERIFY(document.fromQInkXml(xml));
        const auto *text = dynamic_cast<Text *>(document.pages[0].elements().at(0).get());
        QVERIFY(text);
        qInfo() << root << "-> size" << text->m_font.pointSizeF() << "newer:" << document.isFromNewerVersion();
        // Either it is read as it is, or QInk says that it does not know this version.
        QVERIFY2(text->m_font.pointSizeF() == 12.0 || document.isFromNewerVersion(), "the text's size changed and nothing says so");
    }
};
QTEST_MAIN(TstF026)
#include "tst_f026_docversion.moc"
