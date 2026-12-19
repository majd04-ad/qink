// Verifier probe for F-008: which routes bring a control character into a text.
#include "core/editing/editor.h"
#include "core/formats/gzip.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/text.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace
{
QByteArray xournalpp(const QByteArray &inner)
{
    return "<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal creator=\"xournalpp 1.2.3\" fileversion=\"4\">\n<title>t</title>\n"
           "<page width=\"595\" height=\"842\">\n<background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>\n<layer>\n"
           + inner + "</layer>\n</page>\n</xournal>\n";
}
QString textOf(const QInkDoc::Document &d)
{
    for (auto &e : d.pages.at(0).elements()) {
        if (auto *t = dynamic_cast<const QInkDoc::Text *>(e.get())) {
            return t->m_text;
        }
    }
    return QStringLiteral("<no text>");
}
}

class TestV01F008Routes : public QObject
{
    Q_OBJECT
private slots:
    void xoppWithCharacter_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("raw VT") << QByteArray("a\vb");
        QTest::newRow("char ref VT, as g_markup_escape_text writes") << QByteArray("a&#xb;b");
        QTest::newRow("raw FF") << QByteArray("a\fb");
        QTest::newRow("raw U+0001") << QByteArray("a\x01" "b");
        QTest::newRow("C1 U+0085") << QByteArray("a\xc2\x85" "b");
        QTest::newRow("DEL") << QByteArray("a\x7f" "b");
    }
    void xoppWithCharacter()
    {
        QFETCH(QByteArray, content);
        QTemporaryDir dir;
        const QString in = dir.filePath("in.xopp");
        QVERIFY(QInkDoc::writeGzipFile(in, xournalpp("<text font=\"Sans\" size=\"12\" x=\"10\" y=\"10\" color=\"#000000ff\">" + content + "</text>\n")));
        QInkDoc::Document d;
        QInkDoc::XoppLosses losses;
        const bool loaded = QInkDoc::loadXopp(d, in, losses);
        qInfo() << "loadXopp:" << loaded;
        if (!loaded) {
            return;
        }
        qInfo() << "text:" << textOf(d) << "toQInkXml empty:" << d.toQInkXml().isEmpty() << "saveQInk:" << d.saveQInk(dir.filePath("out.qink"));
    }
    void pasteTextRoute()
    {
        // Edit > Paste Text: Widget::pasteText() -> Editor::textSelection(mimeData->text()), unfiltered.
        QInkDoc::Document d;
        const QInkDoc::Selection s = QInkDoc::Editor::textSelection(QStringLiteral("a\vb"));
        d.pages.edit(0).appendElement(s.elements().at(0)->clone());
        qInfo() << "toQInkXml empty:" << d.toQInkXml().isEmpty();
        // Deleting the text makes the document writable again.
        QInkDoc::Document e;
        qInfo() << "empty doc toQInkXml empty:" << e.toQInkXml().isEmpty();
    }
};
QTEST_MAIN(TestV01F008Routes)
#include "tst_xopp_control_character.moc"
