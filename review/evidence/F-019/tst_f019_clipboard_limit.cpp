// F-019: ADR 0036: "the side panel's saved drawings and the clipboard have no one to ask, so they
// stay within 1 GiB". Saved drawings do (Document::loadQInk without a LoadProgress). The clipboard
// does not: Clipboard::elements() and Clipboard::page() give the XML to Document::fromQInkXml(),
// which has no size check, and paste runs it on the window's thread.
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore). Fails at commit 263abef.
#include "core/formats/clipboardformat.h"
#include "core/formats/sizelimit.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"

#include <QScopeGuard>
#include <QtTest>

class TestF019 : public QObject
{
    Q_OBJECT
private slots:
    void theClipboardStaysWithinTheLimit();
};

void TestF019::theClipboardStaysWithinTheLimit()
{
    QInkDoc::Selection selection;
    for (int i = 0; i < 50; ++i) {
        QInkDoc::Stroke stroke;
        stroke.pattern = QInkDoc::solidLinePattern;
        stroke.penWidth = 1.0;
        for (int j = 0; j < 20; ++j) {
            stroke.points.append(QPointF(10 + j, 10 + i));
            stroke.pressures.append(1.0);
        }
        selection.appendElement(stroke.clone());
    }
    selection.finalize();
    const QByteArray xml = QInkDoc::Clipboard::elementsXml(selection);
    QVERIFY(xml.size() > 10000);

    // "1 GiB" is 1 KiB here; the XML on the clipboard is twelve times that.
    QInkDoc::SizeLimit::setAskAboveForTests(1024);
    const auto restore = qScopeGuard([] {
        QInkDoc::SizeLimit::setAskAboveForTests(0);
    });
    const auto read = QInkDoc::Clipboard::elements(QByteArrayView(xml));
    qInfo() << "clipboard XML of" << xml.size() << "bytes, limit 1024 bytes: read =" << read.has_value();
    QVERIFY2(!read, "the clipboard was read past the limit");
}

QTEST_MAIN(TestF019)
#include "tst_f019_clipboard_limit.moc"
