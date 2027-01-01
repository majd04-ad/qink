// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// The .qink format as docs/file-format.md describes it: files kept from earlier versions open as
// they did, this version writes what is written down, and what a later version may add is passed
// over. The XML and the files are written out or kept here: read back from QInk's own writer, a
// mistake made on both sides would not show.

#include "core/formats/container.h"
#include "core/formats/fontattributes.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/readthreads.h"
#include "core/geometry.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "version.h"

#include <QFile>
#include <QFont>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamAttributes>
#include <QXmlStreamWriter>

#include <memory>
#include <optional>
#include <zip.h>

using QInkDoc::Document;
using QInkDoc::Stroke;

namespace
{

QString formatFile(const QString &name)
{
    return QStringLiteral(QINK_TEST_DATA_DIR "/format/") + name;
}

QByteArray entryOf(const QString &fileName, const QString &entry)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const auto reader = QInkDoc::Container::Reader::open(file.readAll());
    return reader ? reader->read(entry).value_or(QByteArray()) : QByteArray();
}

QString numbers(const QVector<qreal> &values)
{
    QStringList texts;
    for (const qreal value : values) {
        texts << QString::number(value);
    }
    return texts.join(u' ');
}

// Everything a document's file says, a line a page and an element.
QStringList described(const Document &document)
{
    QStringList lines;
    for (const QInkDoc::Page &page : document.pages) {
        lines << QStringLiteral("page %1 x %2 %3 %4 [%5] pdf %6")
                     .arg(page.width())
                     .arg(page.height())
                     .arg(page.backgroundColor().name(QColor::HexArgb), page.background().styleName(), page.background().configString())
                     .arg(page.hasPdf() ? page.pdfPage() : -1);
        for (const auto &element : page.elements()) {
            if (const auto *stroke = dynamic_cast<const Stroke *>(element.get())) {
                QVector<qreal> points;
                for (const QPointF &point : stroke->points) {
                    points << point.x() << point.y();
                }
                lines << QStringLiteral("stroke %1 pattern %2 width %3 pressures %4 cap %5 fill %6 turned %7: %8")
                             .arg(stroke->color.name(QColor::HexArgb), numbers(stroke->pattern))
                             .arg(stroke->penWidth)
                             .arg(numbers(stroke->pressures))
                             .arg(static_cast<int>(stroke->capStyle))
                             .arg(stroke->fill)
                             .arg(stroke->angle())
                             .arg(numbers(points));
            } else if (const auto *text = dynamic_cast<const QInkDoc::Text *>(element.get())) {
                const QFont &font = text->m_font;
                lines << QStringLiteral("text %1 %2 at %3, %4 %5 weight %6 style %7 stretch %8 line %9%10 face %11: %12")
                             .arg(text->m_color.name(QColor::HexArgb), QStringLiteral("font"), QInk::transformToString(text->m_transform), font.family())
                             .arg(font.pointSizeF())
                             .arg(static_cast<int>(font.weight()))
                             .arg(static_cast<int>(font.style()))
                             .arg(font.stretch())
                             .arg(font.underline())
                             .arg(font.strikeOut())
                             .arg(font.styleName(), text->m_text);
            } else if (const auto *image = dynamic_cast<const QInkDoc::Image *>(element.get())) {
                lines << QStringLiteral("image %1 x %2 at %3, first pixel %4")
                             .arg(image->m_image.width())
                             .arg(image->m_image.height())
                             .arg(QInk::transformToString(image->m_transform), image->m_image.pixelColor(0, 0).name());
            }
        }
    }
    return lines;
}

QByteArray stroke(const QByteArray &attributes = "style=\"solid\"")
{
    return "<stroke tool=\"pen\" color=\"#000000ff\" width=\"1\" pressures=\"1 1\" " + attributes + ">1 2 3 4</stroke>";
}

// A document of three pages, the second with content before its layer and in it, read on one thread
// or on several.
std::optional<Document> read(const QByteArray &root, const QByteArray &inPage, const QByteArray &inLayer, bool threads, const QByteArray &beside = {})
{
    const QByteArray page = "<page width=\"200\" height=\"300\"><background color=\"#ffffffff\" style=\"plain\"/><layer>" + stroke() + "</layer></page>";
    const QByteArray xml = root + page + beside + "<page width=\"200\" height=\"300\"><background color=\"#ffffffff\" style=\"plain\"/>" + inPage + "<layer>"
        + stroke() + inLayer + "</layer></page>" + page + "</QInk>";
    QInkDoc::ReadThreads::setPieceBytes(1); // a piece a page
    QInkDoc::ReadThreads::setEnabled(threads);
    Document document;
    if (!document.fromQInkXml(xml)) {
        return std::nullopt;
    }
    return document;
}

const QByteArray Root = "<QInk docversion=\"" + QByteArray::number(DOC_VERSION) + "\">";

}

class TestQInkFormat : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void keptFilesOpenAsTheyWere_data();
    void keptFilesOpenAsTheyWere();
    void writesTheKeptFile();
    void unknownContentIsPassedOver_data();
    void unknownContentIsPassedOver();
    void contentBesidePagesIsPassedOver_data();
    void contentBesidePagesIsPassedOver();
    void wordsInsideATextAreKept();
    void elementsStraightInAPageAreRead();
    void versionIsReadFromTheRoot_data();
    void versionIsReadFromTheRoot();
    void fileForANewerReaderIsRefused_data();
    void fileForANewerReaderIsRefused();
    void pdfInTheXmlIsSeenOnThreads();
    void numbersMayStandApartByAnyWhiteSpace();
    void colorsAreReadInBothForms();
    void fontIsReadFromEveryQtsString_data();
    void fontIsReadFromEveryQtsString();
    void fontOfThisQtsStringIsItsFont();
    void fontIsWrittenInAttributes_data();
    void fontIsWrittenInAttributes();
    void customDashesAreKept_data();
    void customDashesAreKept();
    void angleOfAStrokeIsKept_data();
    void angleOfAStrokeIsKept();
    void strokeNeverTurnedHasNoAngle();
    void unknownEntriesAreLeftOut();
    void entriesPackedOtherwiseAreNotRead();
    void mimetypeMayEndInALineBreak();
};

void TestQInkFormat::cleanup()
{
    QInkDoc::ReadThreads::setPieceBytes(0);
    QInkDoc::ReadThreads::setEnabled(true);
}

void TestQInkFormat::keptFilesOpenAsTheyWere_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QStringList>("expected");

    const QString line = QStringLiteral("stroke %1 pattern %2 width 1.41 pressures 0.5 1 0.75 cap %3 fill %4 turned 0: 20.25 %5 60.5 %6 100 %5");
    const auto drawn = [&line](const char *color, const char *pattern, Qt::PenCapStyle cap, int fill, int y) {
        return line.arg(QString::fromLatin1(color), QString::fromLatin1(pattern)).arg(static_cast<int>(cap)).arg(fill).arg(y).arg(y + 3);
    };
    const QString picture = QStringLiteral("image 6 x 4 at 2 0 0 0 3 0 300 360 1, first pixel #0000ff");
    const auto text = [](int stretch, bool struck, const char *face) {
        return QStringLiteral("text #ff008000 font at 1 0 0 0 1 0 150 40 1, Test Serif 16.5 weight 700 style 1 stretch %1 line 1%2 face %3: Größe <1>\n∫ x² dx")
            .arg(stretch)
            .arg(struck)
            .arg(QString::fromLatin1(face));
    };
    const QString plainPage = QStringLiteral("page 200 x 300 #ffffffff plain [] pdf -1");

    // Written by QInk 0.3.0 (docversion 3, gzipped XML) and 0.4.0 (docversion 7), as released, built
    // with Qt 6.13.
    QTest::newRow("docversion 3") << QStringLiteral("docversion-3.qink")
                                  << QStringList{QStringLiteral("page 300 x 200 #ffffffe6 plain [] pdf -1"),
                                                 drawn("#803333cc", "1 0", Qt::RoundCap, -1, 20),
                                                 drawn("#ff3333cc", "6 3", Qt::RoundCap, -1, 35),
                                                 drawn("#ff3333cc", "6 3 0.5 3", Qt::RoundCap, -1, 50),
                                                 drawn("#ff3333cc", "0.5 3", Qt::RoundCap, -1, 65),
                                                 text(0, false, ""),
                                                 picture,
                                                 plainPage};
    const QStringList first{QStringLiteral("page 300 x 200 #ffffffe6 lined [r1=18] pdf -1"),
                            drawn("#803333cc", "1 0", Qt::FlatCap, 100, 20),
                            drawn("#ff3333cc", "6 3", Qt::SquareCap, -1, 35),
                            drawn("#ff3333cc", "6 3 0.5 3", Qt::RoundCap, -1, 50),
                            drawn("#ff3333cc", "0.5 3", Qt::RoundCap, -1, 65)};
    const QString pdfPage = QStringLiteral("page 200 x 100 #ffffffff plain [] pdf 0");
    QTest::newRow("docversion 7") << QStringLiteral("docversion-7.qink") << first + QStringList{text(0, false, ""), picture, plainPage, pdfPage};
    const QStringList second{drawn("#ff3333cc", "3 1.5 0.25 1.5", Qt::RoundCap, -1, 80), text(75, true, "Condensed Bold Italic"), picture, plainPage, pdfPage};
    QTest::newRow("docversion 8") << QStringLiteral("docversion-8.qink") << first + second;
    // Its dotted stroke is turned.
    QStringList turned = first;
    turned.last().replace(QStringLiteral("turned 0"), QStringLiteral("turned -37.5"));
    QTest::newRow("docversion 9") << QStringLiteral("docversion-9.qink") << turned + second;
}

void TestQInkFormat::keptFilesOpenAsTheyWere()
{
    QFETCH(QString, file);
    QFETCH(QStringList, expected);
    Document document;
    QVERIFY(document.loadQInk(formatFile(file)));
    QCOMPARE(described(document), expected);
    QVERIFY(!document.isFromNewerVersion());
}

// The kept file of this version, opened and saved, is the same to the byte: a change to what is
// written, QInk's or Qt's, is noticed here, and raises DOC_VERSION.
void TestQInkFormat::writesTheKeptFile()
{
    const QString kept = formatFile(QStringLiteral("docversion-%1.qink").arg(DOC_VERSION));
    Document document;
    QVERIFY2(document.loadQInk(kept), "keep a file of the new version in tests/data/format");
    QTemporaryDir dir;
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(document.saveQInk(saved));
    QByteArray expected = entryOf(kept, QStringLiteral("document.xml"));
    const QByteArray version = QByteArray::number(MAJOR_VERSION) + '.' + QByteArray::number(MINOR_VERSION) + '.' + QByteArray::number(PATCH_VERSION);
    expected.replace("version=\"0.4.0\" docversion", "version=\"" + version + "\" docversion");
    QCOMPARE(entryOf(saved, QStringLiteral("document.xml")), expected);
    QCOMPARE(entryOf(saved, QStringLiteral("mimetype")), QByteArray("application/x-qink"));
}

void TestQInkFormat::unknownContentIsPassedOver_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::newRow("a bin of deleted strokes") << "<deleted>" + stroke() + stroke() + "</deleted>";
    QTest::newRow("a page inside a template") << QByteArray("<template><page width=\"10\" height=\"10\"><background color=\"#000000ff\"/></page></template>");
    QTest::newRow("an SVG drawing") << QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\"><text x=\"1\">label</text><image href=\"a.png\"/></svg>");
    QTest::newRow("a stroke of another namespace") << QByteArray("<x:stroke xmlns:x=\"urn:x\" tool=\"pen\" pressures=\"1 1\">1 1 2 2</x:stroke>");
    QTest::newRow("a note's own text") << QByteArray("<comment><text>see page 3</text></comment>");
    QTest::newRow("a theme's background") << QByteArray("<theme><background color=\"#000000ff\" style=\"graph\"/></theme>");
    QTest::newRow("a root in a page") << QByteArray("<QInk/>");
    QTest::newRow("a PDF of another namespace") << QByteArray("<x:pdf xmlns:x=\"urn:x\" name=\"a\"/>");
    QTest::newRow("a stroke of another tool") << QByteArray("<stroke tool=\"laser\" color=\"#000000ff\">1</stroke>");
}

// What a later version, or another program, puts into a page is no ink of the page's, whatever it
// is called, and the document says that it was passed over.
void TestQInkFormat::unknownContentIsPassedOver()
{
    QFETCH(QByteArray, content);
    for (const bool threads : {false, true}) {
        for (const bool inLayer : {false, true}) {
            const std::optional<Document> document = read(Root, inLayer ? QByteArray() : content, inLayer ? content + stroke() : stroke(), threads);
            QVERIFY(document);
            QCOMPARE(document->pages.size(), size_t(3));
            QCOMPARE(document->pages.at(1).elements().size(), size_t(2)); // also what follows it
            QCOMPARE(document->pages.at(1).backgroundColor(), QColor(Qt::white));
            QCOMPARE(document->pages.at(1).background().styleName(), QStringLiteral("plain"));
            QVERIFY(document->isFromNewerVersion());
        }
        QVERIFY(!read(Root, {}, {}, threads)->isFromNewerVersion());
    }
}

void TestQInkFormat::contentBesidePagesIsPassedOver_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::addColumn<bool>("known");
    QTest::newRow("a stroke") << stroke() << false;
    QTest::newRow("a bin") << QByteArray("<deleted><page width=\"1\" height=\"1\"/></deleted>") << false;
    QTest::newRow("a background") << QByteArray("<background color=\"#000000ff\"/>") << false;
    QTest::newRow("the title of docversion 7") << QByteArray("<title>QInk document</title>") << true;
    QTest::newRow("a title holding known names") << QByteArray("<title><text>a</text></title>") << true;
}

void TestQInkFormat::contentBesidePagesIsPassedOver()
{
    QFETCH(QByteArray, content);
    QFETCH(bool, known);
    for (const bool threads : {false, true}) {
        for (const bool before : {false, true}) {
            const std::optional<Document> document = read(before ? Root + content : Root, {}, {}, threads, before ? QByteArray() : content);
            QVERIFY(document);
            QCOMPARE(document->pages.size(), size_t(3));
            for (const QInkDoc::Page &page : document->pages) {
                QCOMPARE(page.elements().size(), size_t(1));
            }
            QCOMPARE(document->isFromNewerVersion(), !known);
        }
    }
}

// A later version may mark parts of a text: its words are kept, without the marks. A child of a
// stroke is left out.
void TestQInkFormat::wordsInsideATextAreKept()
{
    const std::optional<Document> document =
        read(Root,
             {},
             "<text matrix=\"1 0 0 0 1 0 0 0 1\" color=\"#000000ff\" family=\"Sans\" size=\"12\">one <b>two</b> three</text>"
             "<stroke tool=\"pen\" color=\"#000000ff\" width=\"1\" pressures=\"1 1\">1 2 3 4<time>5 6</time></stroke>",
             false);
    QVERIFY(document);
    const auto elements = document->pages.at(1).elements();
    QCOMPARE(elements.size(), size_t(3));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(elements.at(1).get())->m_text, QStringLiteral("one two three"));
    QCOMPARE(dynamic_cast<const Stroke *>(elements.at(2).get())->points, QPolygonF({QPointF(1, 2), QPointF(3, 4)}));
}

void TestQInkFormat::elementsStraightInAPageAreRead()
{
    const std::optional<Document> document = read(Root, stroke(), {}, false);
    QVERIFY(document);
    QCOMPARE(document->pages.at(1).elements().size(), size_t(2));
    QVERIFY(!document->isFromNewerVersion());
}

void TestQInkFormat::versionIsReadFromTheRoot_data()
{
    QTest::addColumn<QByteArray>("root");
    QTest::addColumn<bool>("newer");
    QTest::addColumn<qreal>("size"); // of a text of 12: 16 in a file of docversion 2 or lower
    const QByteArray next = QByteArray::number(DOC_VERSION + 1);
    QTest::newRow("this version") << Root << false << 12.0;
    QTest::newRow("the next") << "<QInk docversion=\"" + next + "\">" << true << 12.0;
    QTest::newRow("the next, that this version may read")
        << "<QInk docversion=\"" + next + "\" readversion=\"" + QByteArray::number(DOC_VERSION) + "\">" << true << 12.0;
    QTest::newRow("with a point") << QByteArray("<QInk docversion=\"7.1\">") << true << 12.0;
    QTest::newRow("with a suffix") << QByteArray("<QInk docversion=\"8-beta\">") << true << 12.0;
    QTest::newRow("negative") << QByteArray("<QInk docversion=\"-1\">") << true << 12.0;
    QTest::newRow("none") << QByteArray("<QInk>") << true << 12.0;
    QTest::newRow("version 2") << QByteArray("<QInk docversion=\"2\">") << false << 16.0;
}

void TestQInkFormat::versionIsReadFromTheRoot()
{
    QFETCH(QByteArray, root);
    QFETCH(bool, newer);
    QFETCH(qreal, size);
    // An element named as the root inside a page says nothing about the document.
    const QByteArray content = "<text matrix=\"1 0 0 0 1 0 0 0 1\" color=\"#000000ff\" font=\"Sans,12\">a</text>";
    for (const bool threads : {false, true}) {
        const std::optional<Document> document = read(root, {}, content, threads);
        QVERIFY(document);
        QCOMPARE(document->isFromNewerVersion(), newer);
        QCOMPARE(dynamic_cast<const QInkDoc::Text *>(document->pages.at(1).elements().at(1).get())->m_font.pointSizeF(), size);
        const std::optional<Document> nested = read(root, "<QInk docversion=\"0\"/>", content, threads);
        QVERIFY(nested);
        QCOMPARE(dynamic_cast<const QInkDoc::Text *>(nested->pages.at(1).elements().at(1).get())->m_font.pointSizeF(), size);
    }
}

void TestQInkFormat::fileForANewerReaderIsRefused_data()
{
    QTest::addColumn<QByteArray>("xml");
    QTest::addColumn<bool>("needsNewer");
    const QByteArray pages = QByteArray("<page width=\"200\" height=\"300\"/>").repeated(3);
    const QByteArray next = QByteArray::number(DOC_VERSION + 1);
    QTest::newRow("a newer reader") << "<QInk docversion=\"" + next + "\" readversion=\"" + next + "\">" + pages + "</QInk>" << true;
    QTest::newRow("a reader of no number") << "<QInk docversion=\"" + next + "\" readversion=\"9.1\">" + pages + "</QInk>" << true;
    QTest::newRow("another root") << "<xournal docversion=\"7\">" + pages + "</xournal>" << false;
    QTest::newRow("cut off") << Root + pages << false;
    QTest::newRow("something after the root") << Root + pages + "</QInk><page/>" << false;
}

void TestQInkFormat::fileForANewerReaderIsRefused()
{
    QFETCH(QByteArray, xml);
    QFETCH(bool, needsNewer);
    QInkDoc::ReadThreads::setPieceBytes(1);
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        Document document;
        QVERIFY(!document.fromQInkXml(xml));
        QCOMPARE(document.needsNewerVersion(), needsNewer);
        QCOMPARE(document.pages.size(), size_t(1)); // as it was
        // The next file read is not taken for one too.
        QVERIFY(!document.fromQInkXml("not XML"));
        QVERIFY(!document.needsNewerVersion());
    }
}

// A PDF written in the XML is one whichever prefix its element has, and after the first pages too:
// reading on threads leaves such a document to one thread.
void TestQInkFormat::pdfInTheXmlIsSeenOnThreads()
{
    const QByteArray pdf = "<q:pdf xmlns:q=\"urn:qink\" name=\"pdfs/a.pdf\">AAAA</q:pdf>";
    const QByteArray root = "<QInk docversion=\"8\" xmlns=\"urn:qink\">";
    for (const bool threads : {false, true}) {
        for (const bool before : {false, true}) {
            const std::optional<Document> document = read(before ? root + pdf : root, {}, {}, threads, before ? QByteArray() : pdf);
            QVERIFY(document);
            QCOMPARE(document->pages.size(), size_t(3));
            QVERIFY(!document->isFromNewerVersion());
        }
    }
}

void TestQInkFormat::numbersMayStandApartByAnyWhiteSpace()
{
    const std::optional<Document> document = read(Root,
                                                  {},
                                                  "<stroke tool=\"pen\" color=\"#000000ff\" width=\"1\" pressures=\"1 &#10;0.5\">\n1 2\n\t3\r\n4 \n</stroke>"
                                                  "<text matrix=\"1 0 0\n 0 1 0\t&#10; 5 6 1\" color=\"#000000ff\" family=\"Sans\" size=\"12\">a</text>",
                                                  false);
    QVERIFY(document);
    const auto elements = document->pages.at(1).elements();
    const auto *drawn = dynamic_cast<const Stroke *>(elements.at(1).get());
    QCOMPARE(drawn->points, QPolygonF({QPointF(1, 2), QPointF(3, 4)}));
    QCOMPARE(drawn->pressures, QVector<qreal>({1.0, 0.5}));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(elements.at(2).get())->m_transform, QTransform::fromTranslate(5, 6));
}

void TestQInkFormat::colorsAreReadInBothForms()
{
    QCOMPARE(QInkDoc::stringToColor(QStringLiteral("#11223344")), QColor(0x11, 0x22, 0x33, 0x44));
    QCOMPARE(QInkDoc::stringToColor(QStringLiteral("#112233")), QColor(0x11, 0x22, 0x33));
}

void TestQInkFormat::fontIsReadFromEveryQtsString_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("weight");
    QTest::addColumn<int>("stretch");
    QTest::addColumn<QString>("face");
    // As the versions of Qt named wrote a slanted, underlined font of 24 points.
    QTest::newRow("Qt 5.0") << QStringLiteral("DejaVu Serif,24,-1,5,75,1,1,0,0,0") << 700 << 0 << QString();
    QTest::newRow("Qt 5.15") << QStringLiteral("DejaVu Serif,24,-1,5,50,1,1,0,0,0,Book Italic") << 400 << 0 << QStringLiteral("Book Italic");
    QTest::newRow("Qt 5, between two weights") << QStringLiteral("DejaVu Serif,24,-1,5,99,1,1,0,0,0") << 900 << 0 << QString();
    QTest::newRow("Qt 6.8") << QStringLiteral("DejaVu Serif,24,-1,5,600,1,1,0,0,0,0,0,0,0,75,1") << 600 << 75 << QString();
    QTest::newRow("Qt 6.8, a face") << QStringLiteral("DejaVu Serif,24,-1,5,700,1,1,0,0,0,0,0,0,0,0,1,Bold Italic") << 700 << 0
                                    << QStringLiteral("Bold Italic");
    QTest::newRow("Qt 6.11") << QStringLiteral("DejaVu Serif,24,-1,5,700,1,1,0,0,0,0,0,0,0,0,1,,0,0") << 700 << 0 << QString();
    QTest::newRow("Qt 6.11, features and axes") << QStringLiteral("DejaVu Serif,24,-1,5,300,1,1,0,0,0,0,0,0,0,0,1,Light,1,smcp,1,1,wght,300") << 300 << 0
                                                << QStringLiteral("Light");
}

void TestQInkFormat::fontIsReadFromEveryQtsString()
{
    QFETCH(QString, text);
    QFETCH(int, weight);
    QFETCH(int, stretch);
    QFETCH(QString, face);
    const QFont font = QInkDoc::FontAttributes::fromQtString(text);
    QCOMPARE(font.family(), QStringLiteral("DejaVu Serif"));
    QCOMPARE(font.pointSizeF(), 24.0);
    QCOMPARE(static_cast<int>(font.weight()), weight);
    QCOMPARE(font.style(), QFont::StyleItalic);
    QVERIFY(font.underline());
    QVERIFY(!font.strikeOut());
    QCOMPARE(font.stretch(), stretch);
    QCOMPARE(font.styleName(), face);
}

// Whatever this Qt writes is read as this Qt reads it, but what QInk does not keep.
void TestQInkFormat::fontOfThisQtsStringIsItsFont()
{
    QFont font(QStringLiteral("DejaVu Serif"));
    font.setPointSizeF(10.5);
    font.setWeight(QFont::DemiBold);
    font.setStyle(QFont::StyleOblique);
    font.setStrikeOut(true);
    font.setStretch(125);
    const QFont read = QInkDoc::FontAttributes::fromQtString(font.toString());
    QCOMPARE(read.toString(), font.toString());
    QFont inPixels(QStringLiteral("DejaVu Serif"));
    inPixels.setPixelSize(20);
    QCOMPARE(QInkDoc::FontAttributes::fromQtString(inPixels.toString()).pixelSize(), 20);
}

void TestQInkFormat::fontIsWrittenInAttributes_data()
{
    QTest::addColumn<QFont>("font");
    QTest::addColumn<QByteArray>("attributes");
    QFont plain(QStringLiteral("DejaVu Serif"));
    plain.setPointSizeF(24);
    plain.setWeight(QFont::Normal);
    QTest::newRow("plain") << plain << QByteArray(R"(family="DejaVu Serif" size="24" weight="400")");
    QFont all = plain;
    all.setPointSizeF(10.5);
    all.setWeight(QFont::Black);
    all.setStyle(QFont::StyleOblique);
    all.setStretch(75);
    all.setUnderline(true);
    all.setStrikeOut(true);
    all.setStyleName(QStringLiteral("Condensed Black"));
    QTest::newRow("all")
        << all
        << QByteArray(
               R"(family="DejaVu Serif" size="10.5" weight="900" slant="oblique" stretch="75" underline="true" strikeout="true" face="Condensed Black")");
    QFont inPixels = plain;
    inPixels.setPixelSize(20);
    QTest::newRow("sized in pixels") << inPixels << QByteArray(R"(family="DejaVu Serif" size="20" weight="400")");
}

// The same characters whichever Qt writes them.
void TestQInkFormat::fontIsWrittenInAttributes()
{
    QFETCH(QFont, font);
    QFETCH(QByteArray, attributes);
    QByteArray xml;
    QXmlStreamWriter writer(&xml);
    writer.writeEmptyElement(QStringLiteral("text"));
    QInkDoc::FontAttributes::write(writer, font);
    writer.writeEndDocument();
    QCOMPARE(xml.simplified(), "<text " + attributes + "/>");
    QXmlStreamReader reader(xml);
    QVERIFY(reader.readNextStartElement());
    const QFont read = QInkDoc::FontAttributes::read(reader.attributes());
    if (font.pointSizeF() > 0) {
        QCOMPARE(read.toString(), font.toString());
    } else {
        QCOMPARE(read.pointSizeF(), 20.0); // a pixel was a page unit
    }
}

void TestQInkFormat::customDashesAreKept_data()
{
    QTest::addColumn<QByteArray>("dashes");
    QTest::addColumn<QVector<qreal>>("pattern");
    QTest::newRow("two") << QByteArray("3 1.5") << QVector<qreal>({3.0, 1.5});
    QTest::newRow("four") << QByteArray("2.0123456 1.5 0 1") << QVector<qreal>({2.0123456, 1.5, 0.0, 1.0});
    QTest::newRow("an odd number goes round twice") << QByteArray("4 2 1") << QVector<qreal>({4.0, 2.0, 1.0, 4.0, 2.0, 1.0});
    QTest::newRow("none") << QByteArray() << QInkDoc::solidLinePattern;
    QTest::newRow("nothing to see") << QByteArray("0 0") << QInkDoc::solidLinePattern;
    QTest::newRow("negative") << QByteArray("3 -1") << QInkDoc::solidLinePattern;
    QTest::newRow("no number") << QByteArray("3 nan") << QInkDoc::solidLinePattern;
    QTest::newRow("endless") << QByteArray("3 inf") << QInkDoc::solidLinePattern;
    QTest::newRow("too many") << QByteArray("1 ").repeated(1000) << QInkDoc::solidLinePattern;
}

void TestQInkFormat::customDashesAreKept()
{
    QFETCH(QByteArray, dashes);
    QFETCH(QVector<qreal>, pattern);
    const std::optional<Document> document = read(Root, {}, stroke("style=\"custom\" dashes=\"" + dashes + "\""), false);
    QVERIFY(document);
    QCOMPARE(dynamic_cast<const Stroke *>(document->pages.at(1).elements().at(1).get())->pattern, pattern);
    Document again;
    QVERIFY(again.fromQInkXml(document->toQInkXml()));
    QCOMPARE(dynamic_cast<const Stroke *>(again.pages.at(1).elements().at(1).get())->pattern, pattern);
    // A style this version does not know keeps the stroke, drawn solid.
    const std::optional<Document> later = read(Root, {}, stroke("style=\"wavy\""), false);
    QVERIFY(later);
    QCOMPARE(dynamic_cast<const Stroke *>(later->pages.at(1).elements().at(1).get())->pattern, QInkDoc::solidLinePattern);
}

void TestQInkFormat::angleOfAStrokeIsKept_data()
{
    QTest::addColumn<QByteArray>("attribute");
    QTest::addColumn<qreal>("angle");
    QTest::newRow("turned") << QByteArray("angle=\"30\"") << 30.0;
    QTest::newRow("turned the other way") << QByteArray("angle=\"-37.5\"") << -37.5;
    QTest::newRow("upside down") << QByteArray("angle=\"180\"") << 180.0;
    QTest::newRow("more than half round") << QByteArray("angle=\"270\"") << -90.0;
    QTest::newRow("many times round") << QByteArray("angle=\"-3630\"") << -30.0;
    QTest::newRow("not turned") << QByteArray() << 0.0;
    QTest::newRow("no number") << QByteArray("angle=\"left\"") << 0.0;
}

// The stroke's points lie as they were turned: the angle moves none of them.
void TestQInkFormat::angleOfAStrokeIsKept()
{
    QFETCH(QByteArray, attribute);
    QFETCH(qreal, angle);
    const auto second = [](const Document &document) {
        return dynamic_cast<const Stroke *>(document.pages.at(1).elements().at(1).get());
    };
    const std::optional<Document> document = read(Root, {}, stroke("style=\"solid\" " + attribute), false);
    QVERIFY(document);
    QCOMPARE(second(*document)->angle(), angle);
    QCOMPARE(second(*document)->points, QPolygonF({QPointF(1, 2), QPointF(3, 4)}));
    QCOMPARE(document->wasRepaired(), attribute.contains("left"));
    Document again;
    QVERIFY(again.fromQInkXml(document->toQInkXml()));
    QCOMPARE(second(again)->angle(), angle);
    QVERIFY(!again.wasRepaired());
}

// Also one turned and turned back, whose angle is not quite 0.
void TestQInkFormat::strokeNeverTurnedHasNoAngle()
{
    std::optional<Document> document = read(Root, {}, {}, false);
    QVERIFY(document);
    QVERIFY(!document->toQInkXml().contains("angle="));
    Stroke turnedBack = *dynamic_cast<const Stroke *>(document->pages.at(0).elements().at(0).get());
    for (const qreal angle : {33.3, 71.1, -104.4}) {
        turnedBack.transform(QTransform().rotate(angle));
    }
    document->pages.edit(0).appendElement(turnedBack.clone());
    QVERIFY(!document->toQInkXml().contains("angle="));
    turnedBack.transform(QTransform().rotate(1));
    document->pages.edit(0).appendElement(turnedBack.clone());
    QVERIFY(document->toQInkXml().contains(" angle=\"1\""));
}

// Entries a later version keeps beside the pages are neither counted nor read; the document says so.
void TestQInkFormat::unknownEntriesAreLeftOut()
{
    const QByteArray xml = Root + "<page width=\"200\" height=\"300\"/></QInk>";
    std::vector<QInkDoc::Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray("application/x-qink"), false},
                                                   {QStringLiteral("document.xml"), xml, true}};
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("later.qink"));
    for (const bool later : {false, true}) {
        if (later) {
            entries.push_back({QStringLiteral("recordings/a.opus"), QByteArray(5000, 'a'), false});
        }
        const std::optional<QByteArray> archive = QInkDoc::Container::build(entries);
        QVERIFY(archive);
        const auto reader = QInkDoc::Container::Reader::open(*archive);
        QVERIFY(reader);
        QCOMPARE(reader->listedSize().other, qint64(18));
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(*archive), archive->size());
        file.close();
        Document document;
        QVERIFY(document.loadQInk(fileName));
        QCOMPARE(document.isFromNewerVersion(), later);
    }
}

// Stored and deflated entries only: what else a libzip can unpack depends on how it was built, and a
// file is to open in every QInk or in none.
void TestQInkFormat::entriesPackedOtherwiseAreNotRead()
{
    if (!zip_compression_method_supported(ZIP_CM_BZIP2, 1) || !zip_compression_method_supported(ZIP_CM_BZIP2, 0)) {
        QSKIP("this libzip has no bzip2");
    }
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("other.zip"));
    const QByteArray content = QByteArray(1000, 'a');
    zip_t *zip = zip_open(QFile::encodeName(fileName).constData(), ZIP_CREATE, nullptr);
    QVERIFY(zip);
    zip_source_t *source = zip_source_buffer(zip, content.constData(), zip_uint64_t(content.size()), 0);
    const zip_int64_t index = zip_file_add(zip, "document.xml", source, 0);
    QVERIFY(index >= 0);
    QCOMPARE(zip_set_file_compression(zip, zip_uint64_t(index), ZIP_CM_BZIP2, 0), 0);
    QCOMPARE(zip_close(zip), 0);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto reader = QInkDoc::Container::Reader::open(file.readAll());
    QVERIFY(reader);
    QCOMPARE(reader->read(QStringLiteral("document.xml")), std::nullopt);
}

void TestQInkFormat::mimetypeMayEndInALineBreak()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("byhand.qink"));
    for (const auto &[mimetype, opens] : {std::pair(QByteArray("application/x-qink\n"), true), std::pair(QByteArray("application/epub+zip"), false)}) {
        const std::optional<QByteArray> archive = QInkDoc::Container::build(
            {{QStringLiteral("mimetype"), mimetype, false}, {QStringLiteral("document.xml"), Root + "<page width=\"200\" height=\"300\"/></QInk>", true}});
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(*archive), archive->size());
        file.close();
        Document document;
        QCOMPARE(document.loadQInk(fileName), opens);
    }
}

QTEST_MAIN(TestQInkFormat)
#include "tst_qinkformat.moc"
