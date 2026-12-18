// F-023: the font of a <text> is QFont::toString(). Qt 6.11 writes 19 fields or more; Qt 6.8 to
// 6.10 refuse more than 17 (QFont::fromString), and QInk then keeps the default font.
// Links QInkCore. Fails on Qt 6.8-6.10 at the reviewed commit; the second test fails on every Qt.
#include "core/model/document.h"
#include "core/model/text.h"

#include <QtTest>

using namespace QInkDoc;

class TstF023 : public QObject
{
    Q_OBJECT
private slots:
    // The same 24 point bold italic serif text, its font as Qt 6.8 writes it and as Qt 6.11 writes it
    // (qtbase v6.11.0 src/gui/text/qfont.cpp, QFont::toString: styleName always, then the number of
    // font features and of variable axes).
    void textFromQInkOnQt611KeepsItsFont()
    {
        const QByteArray xml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk version=\"1.0.0\" docversion=\"7\">"
            "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer>"
            "<text matrix=\"1 0 0 0 1 0 50 50 1\" color=\"#000000ff\" font=\"DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1\">Title</text>"
            "<text matrix=\"1 0 0 0 1 0 50 90 1\" color=\"#000000ff\" font=\"DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0\">Title</text>"
            "</layer></page></QInk>";
        Document document;
        QVERIFY(document.fromQInkXml(xml));
        QVERIFY(!document.isFromNewerVersion()); // nothing warns: both are docversion 7
        const auto *qt68 = dynamic_cast<Text *>(document.pages[0].elements().at(0).get());
        const auto *qt611 = dynamic_cast<Text *>(document.pages[0].elements().at(1).get());
        QVERIFY(qt68 && qt611);
        qInfo() << "Qt" << qVersion() << "reads the 6.8 form as" << qt68->m_font.toString();
        qInfo() << "Qt" << qVersion() << "reads the 6.11 form as" << qt611->m_font.toString();
        QCOMPARE(qt68->m_font.pointSizeF(), 24.0);
        QCOMPARE(qt611->m_font.family(), qt68->m_font.family());
        QCOMPARE(qt611->m_font.pointSizeF(), 24.0);
        QCOMPARE(qt611->m_font.bold(), true);
        QCOMPARE(qt611->boundingRect().size(), qt68->boundingRect().size());
    }
    // What a .qink holds for a font must not depend on the Qt that wrote it.
    void fontIsWrittenInAFormOfQInksOwn()
    {
        Document document;
        Text text;
        text.m_text = QStringLiteral("Title");
        text.m_color = QColor(Qt::black);
        text.m_font = QFont(QStringLiteral("DejaVu Serif"), 24, QFont::Bold, true);
        document.pages.edit(0).appendElement(std::make_unique<Text>(text));
        const QByteArray xml = document.toQInkXml();
        const qsizetype at = xml.indexOf(" font=\"");
        qInfo().noquote() << "written:" << xml.mid(at, xml.indexOf('"', at + 7) - at + 1);
        QVERIFY2(!xml.contains(text.m_font.toString().toUtf8()), "the font attribute is QFont::toString() of the Qt that QInk was built with");
    }
};
QTEST_MAIN(TstF023)
#include "tst_f023_font_string.moc"
