// F-049: the same document XML is read differently on the reading threads (ADR 0039) and on one
// thread. Links QInkCore. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f049_threads_read_differently QInkCore)
#include "core/formats/readthreads.h"
#include "core/model/document.h"
#include "core/model/text.h"

#include <QtTest>

using namespace QInkDoc;

namespace
{

// The point size of the first text of the first page; -1 without one.
qreal textSize(const Document &document)
{
    for (const auto &element : document.pages.front().elements()) {
        if (const auto *text = dynamic_cast<const Text *>(element.get())) {
            return text->m_font.pointSizeF();
        }
    }
    return -1;
}

const char Text12[] = "<text font=\"Sans,12,-1,5,50,0,0,0,0,0\" matrix=\"1 0 0 0 1 0 5 5 1\" color=\"#000000ff\">a</text>";

}

class TstF049 : public QObject
{
    Q_OBJECT
private slots:
    void cleanup()
    {
        ReadThreads::setEnabled(true);
        ReadThreads::setPieceBytes(0);
    }

    // An element named as the root, inside a page: on one thread it changes the document version
    // for the elements after it (document.cpp:592), in pieces it is passed over.
    void anElementNamedAsTheRootInsideAPage()
    {
        const QByteArray xml = QByteArray("<?xml version=\"1.0\"?><QInk docversion=\"7\"><page width=\"100\" height=\"100\"><layer>"
                                          "<QInk docversion=\"1\"/>")
            + Text12 + "</layer></page><page width=\"100\" height=\"100\"/></QInk>";
        ReadThreads::setEnabled(false);
        Document one;
        QVERIFY(one.fromQInkXml(xml));
        ReadThreads::setEnabled(true);
        ReadThreads::setPieceBytes(1); // a piece a page, as the project's own threadedRead tests
        Document pieces;
        QVERIFY(pieces.fromQInkXml(xml));
        qInfo() << "text size on one thread:" << textSize(one) << "in pieces:" << textSize(pieces);
        QCOMPARE(textSize(pieces), textSize(one));
    }

    // The same with nothing set for tests: the document read as it is (small: one thread) and with
    // a long stroke before the text (9 MB: two pieces of the default 4 MiB).
    void theSameDocumentSmallAndLarge()
    {
        QByteArray points;
        points.reserve(5 << 20);
        while (points.size() < (9 << 19)) { // 4.5 MB
            points += "123.456 234.567 ";
        }
        const qsizetype count = points.count(' ') / 2;
        QByteArray pressures;
        for (qsizetype i = 0; i < count; ++i) {
            pressures += "1 ";
        }
        const QByteArray stroke = "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"" + pressures.trimmed() + "\">" + points.trimmed() + "</stroke>";
        const auto document = [&](const QByteArray &filler) {
            return QByteArray("<?xml version=\"1.0\"?><QInk docversion=\"7\"><page width=\"100\" height=\"100\"><layer><QInk docversion=\"1\"/>") + filler + Text12
                + "</layer></page><page width=\"100\" height=\"100\"><layer/></page></QInk>";
        };
        Document small;
        QVERIFY(small.fromQInkXml(document(QByteArray())));
        Document large;
        QVERIFY(large.fromQInkXml(document(stroke)));
        qInfo() << "text size in the small file:" << textSize(small) << "in the large file:" << textSize(large);
        QCOMPARE(textSize(large), textSize(small));
    }

    // A <pdf> element with a namespace prefix: read on one thread (as the clipboard's PDF), it
    // makes every piece refuse the document (document.cpp:482), so the file opens or not by its size.
    void aPrefixedPdfElement()
    {
        const QByteArray xml = "<?xml version=\"1.0\"?><QInk xmlns:x=\"u\" docversion=\"7\"><page width=\"100\" height=\"100\"><x:pdf name=\"a\">AAAA</x:pdf></page>"
                               "<page width=\"100\" height=\"100\"/></QInk>";
        ReadThreads::setEnabled(false);
        Document one;
        const bool readOnOne = one.fromQInkXml(xml);
        ReadThreads::setEnabled(true);
        ReadThreads::setPieceBytes(1);
        Document pieces;
        const bool readInPieces = pieces.fromQInkXml(xml);
        qInfo() << "read on one thread:" << readOnOne << "in pieces:" << readInPieces;
        QCOMPARE(readInPieces, readOnOne);
    }
};

QTEST_MAIN(TstF049)
#include "tst_f049_threads_read_differently.moc"
