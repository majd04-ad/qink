// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for importing and exporting Xournal++ documents (.xopp). The documents here are written
// the way Xournal++ 1.3's SaveHandler writes them.

#include "core/formats/xopp.h"
#include "core/formats/xopppictures.h"
#include "core/model/pagebackground.h"

#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/pdfreader.h"
#include "core/formats/readthreads.h"
#include "core/formats/sizelimit.h"
#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "version.h"

#include "failedwrites.h"
#include "pagesummary.h"
#include "pdffixtures.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamWriter>

#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <tuple>

using QInkDoc::Document;
using QInkDoc::Stroke;
using QInkDoc::XoppLoss;
using QInkDoc::XoppLosses;

Q_DECLARE_METATYPE(XoppLoss)
Q_DECLARE_METATYPE(XoppLosses)

namespace
{

const QByteArray solidWhite = R"(<background type="solid" color="#ffffffff" style="plain"/>)";

QByteArray page(const QByteArray &layers, const QByteArray &background = solidWhite)
{
    return R"(<page width="595.27559100" height="841.88976400">)" + background + layers + "</page>\n";
}

// A page of 200 x 300 points on a PDF page: background is its <background type="pdf" ...>.
QByteArray pdfPage(const QByteArray &background, const QByteArray &layers = "<layer/>")
{
    return R"(<page width="200" height="300">)" + background + layers + "</page>\n";
}

// A PDF of pages of 200 x 300 points, a red square at (40, 80) on each, written to fileName.
QByteArray writePdf(const QString &fileName, int pages = 2, const QByteArray &password = {})
{
    PdfFixtures::Spec spec;
    spec.redSquare = QRectF(20, 200, 40, 40);
    const QByteArray data = PdfFixtures::pages(std::vector<PdfFixtures::Spec>(size_t(pages), spec), password);
    QDir().mkpath(QFileInfo(fileName).absolutePath());
    if (!PdfFixtures::write(fileName, data)) {
        qFatal("cannot write the PDF");
    }
    return data;
}

// A document of pages showing these pages of these PDFs (opened from files).
Document documentOn(const std::vector<std::pair<QInkDoc::PdfRef, int>> &pages)
{
    Document doc;
    doc.pages.clear();
    for (const auto &[pdf, index] : pages) {
        QInkDoc::Page page;
        if (pdf) {
            page.setWidth(200);
            page.setHeight(300);
            page.setPdf(pdf, index);
        }
        doc.pages.push_back(page);
    }
    return doc;
}

QInkDoc::PdfRef openPdf(const QString &fileName)
{
    return QInkDoc::Pdf::openFile(fileName, {}).source;
}

QByteArray layer(const QByteArray &elements)
{
    return "<layer>" + elements + "</layer>";
}

QByteArray xournal(const QByteArray &pages)
{
    return R"(<?xml version="1.0" standalone="no"?>
<xournal creator="Xournal++ 1.3.8" fileversion="4">
<title>Xournal++ document - see https://xournalpp.github.io/</title>
)" + pages
        + "</xournal>\n";
}

// Writes a file into dir, gzipped as Xournal++ writes it unless told otherwise.
QString writeFile(const QTemporaryDir &dir, const QByteArray &xml, bool gzipped = true, const QString &name = QStringLiteral("note.xopp"))
{
    const QString fileName = dir.filePath(name);
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(gzipped ? QInkDoc::gzipCompress(xml) : xml);
    return fileName;
}

QByteArray pngBase64(const QImage &image)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return png.toBase64();
}

QByteArray imageOf(const QByteArray &text)
{
    return R"(<image left="0" top="0" right="10" bottom="10">)" + text + "</image>";
}

QImage twoColorImage()
{
    QImage image(4, 2, QImage::Format_ARGB32);
    image.fill(QColor(255, 0, 0));
    image.setPixelColor(3, 1, QColor(0, 0, 255));
    return image;
}

QByteArray decompressedFile(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QInkDoc::gzipDecompress(file.readAll()).value_or(QByteArray());
}

Stroke makeStroke(const QPolygonF &points, const QVector<qreal> &pressures, const QColor &color, qreal penWidth, const QVector<qreal> &pattern)
{
    Stroke stroke;
    stroke.points = points;
    stroke.pressures = pressures;
    stroke.color = color;
    stroke.penWidth = penWidth;
    stroke.pattern = pattern;
    return stroke;
}

QInkDoc::Text makeText(const QString &content, const QFont &font, const QColor &color, const QTransform &transform)
{
    QInkDoc::Text text;
    text.m_text = content;
    text.m_font = font;
    text.m_color = color;
    text.m_transform = transform;
    return text;
}

// Exports document and imports it again.
// Pages of every kind a .xopp holds, in dir as note.xopp beside the PDF lecture.pdf of three pages:
// pens, highlighters, text, pictures, two layers, an image background, PDF pages (the first not
// the file's first page, and one past the PDF's end) and audio, each kind on pages far apart.
QString manyKindsOfXoppPages(const QTemporaryDir &dir, int count)
{
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")), 3);
    const QByteArray picture = pngBase64(twoColorImage());
    QByteArray pages;
    for (int i = 0; i < count; ++i) {
        const QByteArray n = QByteArray::number(i);
        const QByteArray pen = R"(<stroke tool="pen" color="#000000ff" width="1.41 0.8 0.9">)" + n + " 10 50 60.5 " + n + ".25 80</stroke>";
        switch (i % 7) {
        case 0:
            pages += page(layer(pen + R"(<stroke tool="highlighter" color="#ffff007f" width="8.5">0 )" + n + " 100 " + n + "</stroke>"));
            break;
        case 1:
            pages += page(layer(R"(<text font="Sans Bold" size="12" x=")" + n + R"(" y="20" color="#ff0000ff">Page )" + n + " &amp; more</text>"));
            break;
        case 2:
            pages += page(layer(R"(<image left="10" top="20" right="110" bottom=")" + QByteArray::number(70 + i) + R"(">)" + picture + "</image>"));
            break;
        case 3:
            pages +=
                pdfPage(R"(<background type="pdf" domain="absolute" filename="lecture.pdf" pageno=")" + QByteArray::number(i % 4 + 1) + R"("/>)", layer(pen));
            break;
        case 4:
            pages += page(layer(pen) + layer(pen), R"(<background type="pixmap" domain="absolute" filename="/home/me/paper.png"/>)");
            break;
        case 5:
            pages += page(layer(R"(<stroke tool="pen" ts="1200" fn="rec.ogg" color="#0000ffff" width="2">0 0 )" + n + " 3</stroke>"),
                          R"(<background type="solid" color="#ffffffff" style="lined"/>)");
            break;
        default:
            pages += page("<layer/>", R"(<background type="solid" color="#f0f0f0ff" style="graph"/>)");
            break;
        }
    }
    return writeFile(dir, xournal(pages));
}

// The pages as text, with the PDF page each shows.
QStringList summaries(const Document &doc)
{
    QStringList pages;
    for (const QInkDoc::Page &page : doc.pages) {
        pages.append(pageSummary(page) + QStringLiteral(" pdf ") + QString::number(page.hasPdf() ? page.pdfPage() : -1));
    }
    return pages;
}

Document roundTrip(Document &document, XoppLosses &exportLosses, XoppLosses &importLosses)
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("exported.xopp"));
    Document reloaded;
    if (!QInkDoc::saveXopp(document, fileName, exportLosses) || !QInkDoc::loadXopp(reloaded, fileName, importLosses)) {
        reloaded.pages.clear();
    }
    return reloaded;
}

template<typename T>
const T *elementAt(Document &doc, size_t page, size_t element)
{
    return dynamic_cast<const T *>(doc.pages.at(page).elements().at(element).get());
}

}

class TestXopp : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void xoppReadReportsProgressAndStops();
    void threadedImportIsOneThreadsImport();
    void threadedImportCancels();
    void threadedImportRefusesABadPage();
    void threadedImportSkipsAPageInsideAPage();
    void longPagesAreReadWholeAndHoldNoMoreThanTheyNeed();
    void importFindsThePdfWhereNamed();
    void importFindsThePdfBeside();
    void importFindsAnAttachedPdf();
    void importAsksBeforeTakingAPdfFromElsewhere_data();
    void importAsksBeforeTakingAPdfFromElsewhere();
    void importDoesNotLookOnTheNetwork();
    void importWithoutThePdfIsBlank();
    void pagenoWithSuffixIsRead();
    void importAsksThePdfsPassword();
    void exportWritesThePdfBeside();
    void failedExportLeavesThePdfBesideAsItWas();
    void exportCancelledAfterThePdfBesideLeavesNoFile();
    void exportWithoutRoomLeavesTheFiles();
    void exportWithoutRoomStopsAtOnce();
    void exportThatCannotReplaceTheFilePutsThePdfBack();
    void secondPdfExportsAsPictures();
    void importReadsEveryPaper_data();
    void importReadsEveryPaper();
    void exportWritesEveryPaper_data();
    void exportWritesEveryPaper();
    void exportRoundTripKeepsBackgrounds();
    void importReadsPages();
    void importReadsTextWithControlCharacters_data();
    void importReadsTextWithControlCharacters();
    void importOfOtherEncodingsIsNotCleaned();
    void importReadsStrokes();
    void importReadsPressures();
    void strokeNumbersReadAsXournalppWritesThem();
    void importIgnoresPressuresThatDoNotFit();
    void importReadsLineStyles_data();
    void importReadsLineStyles();
    void dashStylesComeBackByName_data();
    void dashStylesComeBackByName();
    void importMakesHighlighterSeeThrough();
    void importReadsFillAndLineEnds_data();
    void importReadsFillAndLineEnds();
    void importKeepsWhiteout();
    void importReadsText_data();
    void importReadsText();
    void importReadsImages();
    void importReadsLatexPictures();
    void importMergesLayers();
    void importReportsWhatIsLeftOut_data();
    void importReportsWhatIsLeftOut();
    void importReadsUncompressedFiles();
    void importLeavesOutNumbersThatAreNotFinite();
    void importReadsOnAfterAnImageItLeavesOut();
    void importRejectsOtherFiles_data();
    void importRejectsOtherFiles();
    void exportWritesXournalFormat();
    void exportRoundTripKeepsStrokes();
    void exportKeepsFillAndLineEnds();
    void exportKeepsPointsWithoutPressure();
    void exportKeepsText();
    void exportKeepsFontNames_data();
    void exportKeepsFontNames();
    void exportTellsWhatItChanges_data();
    void exportTellsWhatItChanges();
    void exportTellsOfASeeThroughPage();
    void exportKeepsPixelSizedText();
    void exportSavesTurnedTextUpright();
    void exportKeepsImages();
    void exportSavesTurnedImagesAsTheyLook();
    void exportOfASqueezedTurnedPictureIsBounded_data();
    void exportOfASqueezedTurnedPictureIsBounded();
    void exportPictureShownAgainLooksAsEachShows();
    void exportTurnedPictureShownAgainIsWrittenAsIfShownOnce();
    void xoppStrokeIsWrittenAsBefore();
    void exportRoundTripKeepsSampleDocument();
    void exportFailsForUnwritableFile();

    // Very large documents (SizeLimit).
    void cleanup();
    void largeXoppAsks();
    void tooLargeXoppStopsWhileUnpacking();
    void xoppPdfBackgroundCounts_data();
    void xoppPdfBackgroundCounts();
    void largePlainXoppAsks();
    void exportStopsPastLimitWhenAsked();
    void pictureShownOftenIsHeldOnce();
    void removingOneShowingLeavesTheOthers();
    void repeatedPicturesDoNotStopTheImport();
    void picturesPixelsAreCountedOnce();
    void exportMeasuresAsImportDoes();
    void tinyPicturesCountAsObjects();
    void picturesAreReadOnThreads();
    void tokensOfAFileAreNoPictures_data();
    void tokensOfAFileAreNoPictures();
    void endlessXoppStops();
    void cutOffXoppIsRefused();
    void pictureLifterKeepsEachOnce();
    void pictureLifterTakesAnyChunks_data();
    void pictureLifterTakesAnyChunks();
    void pictureLifterPassesOn_data();
    void pictureLifterPassesOn();
    void pictureLifterBrokenBase64();
    void pictureLifterEndsInsideAPicture();
};

void TestXopp::importReadsPages()
{
    QTemporaryDir dir;
    const QString fileName =
        writeFile(dir,
                  xournal(page(layer({}), R"(<background type="solid" color="#a0e8ffff" style="plain"/>)")
                          + R"(<page width="842" height="595"><background type="solid" color="#ffffffff" style="plain"/><layer/></page>)"));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.size(), size_t(2));
    QCOMPARE(doc.pages.at(0).width(), 595.275591);
    QCOMPARE(doc.pages.at(0).height(), 841.889764);
    QCOMPARE(doc.pages.at(0).backgroundColor(), QColor(0xa0, 0xe8, 0xff));
    QCOMPARE(doc.pages.at(1).width(), 842.0);
    QCOMPARE(doc.pages.at(1).height(), 595.0);
    QCOMPARE(doc.pages.at(1).backgroundColor(), QColor(Qt::white));
    QVERIFY(losses.empty());
    // An imported document has no name and has not been saved as a QInk document yet.
    QVERIFY(doc.docName().isEmpty());
    QVERIFY(doc.documentChanged());
}

void TestXopp::importReadsTextWithControlCharacters_data()
{
    QTest::addColumn<QByteArray>("written");
    QTest::addColumn<QString>("read");
    QTest::addColumn<bool>("cleaned");
    const QString lines = QStringLiteral("a\nb");
    const QString joined = QStringLiteral("ab");
    QTest::newRow("vertical tab") << QByteArray(
        "a\x0b"
        "b") << lines << true;
    QTest::newRow("form feed") << QByteArray(
        "a\x0c"
        "b") << lines << true;
    QTest::newRow("U+0001") << QByteArray(
        "a\x01"
        "b") << joined << true;
    QTest::newRow("escape") << QByteArray(
        "a\x1b"
        "b") << joined << true;
    QTest::newRow("U+FFFE") << QByteArray(
        "a\xef\xbf\xbe"
        "b") << joined << true;
    QTest::newRow("U+FFFF") << QByteArray(
        "a\xef\xbf\xbf"
        "b") << joined << true;
    QTest::newRow("several") << QByteArray(
        "\x01"
        "a\x0b\x02"
        "b\x03") << lines << true;
    QTest::newRow("reference to a vertical tab") << QByteArray("a&#xb;b") << lines << true;
    QTest::newRow("decimal reference to a form feed") << QByteArray("a&#12;b") << lines << true;
    QTest::newRow("reference to U+0001") << QByteArray("a&#x0001;b") << joined << true;
    QTest::newRow("reference to half a pair") << QByteArray("a&#xD83D;b") << joined << true;
    QTest::newRow("reference to a line feed") << QByteArray("a&#10;b") << lines << false;
    QTest::newRow("reference to a letter") << QByteArray("a&#x62;") << joined << false;
    QTest::newRow("an escaped &#11;") << QByteArray("a&amp;#11;b") << QStringLiteral("a&#11;b") << false;
    QTest::newRow("U+FFFD") << QByteArray(
        "a\xef\xbf\xbd"
        "b") << (QStringLiteral("a") + QChar(0xfffd) + QStringLiteral("b"))
                            << false;
    QTest::newRow("U+0085") << QByteArray(
        "a\xc2\x85"
        "b") << (QStringLiteral("a") + QChar(0x85) + QStringLiteral("b"))
                            << false;
}

// Xournal++ writes a control character pasted into a text as it is, which XML does not allow: the
// document is imported without it, and the user told.
void TestXopp::importReadsTextWithControlCharacters()
{
    QFETCH(QByteArray, written);
    QFETCH(QString, read);
    QFETCH(bool, cleaned);
    QTemporaryDir dir;
    const QByteArray text = R"(<text font="Sans" size="12" x="10" y="10" color="#000000ff">)" + written + "</text>";
    const QString fileName = writeFile(dir, xournal(page(layer(text))));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
    const auto *element = dynamic_cast<const QInkDoc::Text *>(doc.pages.at(0).elements().at(0).get());
    QVERIFY(element);
    QCOMPARE(element->m_text, read);
    QCOMPARE(losses, cleaned ? XoppLosses{QInkDoc::XoppLoss::ControlCharacters} : XoppLosses{});
}

// In UTF-16 most bytes of plain text are zero: they are no control characters.
void TestXopp::importOfOtherEncodingsIsNotCleaned()
{
    const QString xml = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-16\"?><xournal><page width=\"200\" height=\"300\"><layer>"
        "<text font=\"Sans\" size=\"12\" x=\"10\" y=\"10\" color=\"#000000ff\">ab</text></layer></page></xournal>");
    QStringEncoder encoder(QStringConverter::Utf16, QStringConverter::Flag::WriteBom);
    const QByteArray bytes = encoder.encode(xml);
    QTemporaryDir dir;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, bytes), losses));
    const auto *element = dynamic_cast<const QInkDoc::Text *>(doc.pages.at(0).elements().at(0).get());
    QVERIFY(element);
    QCOMPARE(element->m_text, QStringLiteral("ab"));
    QVERIFY(losses.empty());
}

void TestXopp::importReadsStrokes()
{
    // A stroke without pressure: one width, and the points as x y pairs. Xournal++ keeps no
    // see-through pen colors (it reads colors without their alpha), so neither does QInk.
    QTemporaryDir dir;
    const QString fileName =
        writeFile(dir,
                  xournal(page(layer("<stroke tool=\"pen\" ts=\"0\" fn=\"\" color=\"#3333cc80\" width=\"1.41\">10 20\n30.5\t40.25 50 60</stroke>"
                                     R"(<stroke tool="eraser" color="#ffffffff" width="8">1 1 2 2</stroke>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(2));

    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->points, QPolygonF({QPointF(10, 20), QPointF(30.5, 40.25), QPointF(50, 60)}));
    QCOMPARE(stroke->color, QColor(0x33, 0x33, 0xcc));
    QCOMPARE(stroke->penWidth, 1.41);
    QCOMPARE(stroke->pressures, QVector<qreal>({1.0, 1.0, 1.0}));
    QCOMPARE(stroke->pattern, QInkDoc::solidLinePattern);

    // Old Xournal's whiteout eraser left white strokes in the file: they are drawn as they look.
    const Stroke *whiteout = elementAt<Stroke>(doc, 0, 1);
    QVERIFY(whiteout);
    QCOMPARE(whiteout->color, QColor(Qt::white));
    QCOMPARE(whiteout->penWidth, 8.0);
    QVERIFY(losses.empty());
}

void TestXopp::importReadsPressures()
{
    // With pressure, the width attribute is the pen width followed by the width at every point
    // but the last. QInk keeps pressures relative to the pen width; the last point gets the
    // pressure of the one before it.
    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<stroke tool="pen" color="#000000ff" width="2 1 1.5 2.5">0 0 10 0 20 0 30 0</stroke>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->penWidth, 2.0);
    QCOMPARE(stroke->pressures, QVector<qreal>({0.5, 0.75, 1.25, 1.25}));
}

// Any white space XML allows lies between a stroke's numbers; a non-breaking space is part of its
// word. A word that is no number, or not finite, costs its point: those after it stay in place.
void TestXopp::strokeNumbersReadAsXournalppWritesThem()
{
    QTemporaryDir dir;
    const QString fileName = writeFile(dir,
                                       xournal(page(layer("<stroke tool=\"pen\" color=\"#000000ff\" width=\"  2 \t 1.5\n1 \">"
                                                          "\n\t10 20  abc 30\t40 inf\r\n50 60 \r70\n80 1\xc2\xa0"
                                                          "2 90 100 110 </stroke>"))));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->points, QPolygonF({QPointF(10, 20), QPointF(50, 60), QPointF(70, 80), QPointF(100, 110)}));
    QCOMPARE(stroke->penWidth, 2.0);
    QCOMPARE(losses, XoppLosses{XoppLoss::Repaired});
}

void TestXopp::importIgnoresPressuresThatDoNotFit()
{
    // Xournal++ drops pressures that do not match the points, and draws the stroke at its width.
    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<stroke tool="pen" color="#000000ff" width="2 1 1.5">0 0 10 0 20 0 30 0</stroke>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->pressures, QVector<qreal>({1.0, 1.0, 1.0, 1.0}));
}

void TestXopp::importReadsLineStyles_data()
{
    // Xournal++'s dash lengths, those of its named styles too, are in points; QInk's patterns are in
    // multiples of the pen width, here 1.41.
    QTest::addColumn<QByteArray>("style");
    QTest::addColumn<QVector<qreal>>("pattern");
    QTest::newRow("none") << QByteArray() << QInkDoc::solidLinePattern;
    QTest::newRow("plain") << QByteArray(R"( style="plain")") << QInkDoc::solidLinePattern;
    QTest::newRow("dash") << QByteArray(R"( style="dash")") << QVector<qreal>({4.255319, 2.12766});
    QTest::newRow("dashdot") << QByteArray(R"( style="dashdot")") << QVector<qreal>({4.255319, 2.12766, 0.35461, 2.12766});
    QTest::newRow("dot") << QByteArray(R"( style="dot")") << QVector<qreal>({0.35461, 2.12766});
    QTest::newRow("custom") << QByteArray(R"( style="cust: 2.82 2.115 0.3525 1.41")") << QVector<qreal>({2.0, 1.5, 0.25, 1.0});
    QTest::newRow("custom, as QInk exports its dashes") << QByteArray(R"( style="cust: 8.46 4.23")") << QInkDoc::dashLinePattern;
    QTest::newRow("unknown") << QByteArray(R"( style="wavy")") << QInkDoc::solidLinePattern;
}

void TestXopp::importReadsLineStyles()
{
    QFETCH(QByteArray, style);
    QFETCH(QVector<qreal>, pattern);

    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<stroke tool="pen" color="#000000ff" width="1.41")" + style + ">0 0 10 10</stroke>"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->pattern, pattern);
}

void TestXopp::dashStylesComeBackByName_data()
{
    QTest::addColumn<QByteArray>("width");
    for (const char *width : {"0.42", "0.85", "1", "1.41", "2", "2.26", "5.67", "33.3"}) {
        QTest::newRow(width) << QByteArray(width);
    }
}

void TestXopp::dashStylesComeBackByName()
{
    // Whatever the pen width, a named style of Xournal++ goes through QInk, and its own file, as it is.
    QFETCH(QByteArray, width);
    QTemporaryDir dir;
    const QByteArrayList names = {"dash", "dashdot", "dot"};
    QByteArray strokes;
    for (const QByteArray &name : names) {
        strokes += "<stroke tool=\"pen\" color=\"#000000ff\" width=\"" + width + "\" style=\"" + name + "\">0 0 10 10</stroke>";
    }
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, xournal(page(layer(strokes)))), losses));
    const QString between = dir.filePath(QStringLiteral("between.qink"));
    QVERIFY(doc.saveQInk(between));
    Document saved;
    QVERIFY(saved.loadQInk(between));
    const QString exported = dir.filePath(QStringLiteral("exported.xopp"));
    QVERIFY(QInkDoc::saveXopp(saved, exported, losses));
    const QByteArray xml = decompressedFile(exported);
    for (const QByteArray &name : names) {
        QVERIFY2(xml.contains(" style=\"" + name + "\""), xml.constData());
    }
    QVERIFY(losses.empty());
}

void TestXopp::importMakesHighlighterSeeThrough()
{
    // Xournal++ writes highlighter strokes with alpha 7f and draws them see-through.
    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<stroke tool="highlighter" color="#ffff007f" width="8.5">0 0 100 0</stroke>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->color, QColor(255, 255, 0, 0x7f));
    QCOMPARE(stroke->penWidth, 8.5);
    QVERIFY(losses.empty());
}

void TestXopp::importReadsFillAndLineEnds_data()
{
    QTest::addColumn<QByteArray>("stroke");
    QTest::addColumn<QColor>("color");
    QTest::addColumn<int>("fill");
    QTest::addColumn<int>("cap");

    const QColor blue(0, 0, 255);
    QTest::newRow("filled") << QByteArray(R"(<stroke tool="pen" color="#0000ffff" width="1" fill="128">0 0 10 0 10 10 0 0</stroke>)") << blue << 128
                            << int(Qt::RoundCap);
    QTest::newRow("no fill") << QByteArray(R"(<stroke tool="pen" color="#0000ffff" width="1" fill="-1">0 0 10 0</stroke>)") << blue << -1 << int(Qt::RoundCap);
    QTest::newRow("round") << QByteArray(R"(<stroke tool="pen" color="#0000ffff" width="1" capStyle="round">0 0 10 0</stroke>)") << blue << -1
                           << int(Qt::RoundCap);
    QTest::newRow("butt") << QByteArray(R"(<stroke tool="pen" color="#0000ffff" width="1" capStyle="butt">0 0 10 0</stroke>)") << blue << -1
                          << int(Qt::FlatCap);
    QTest::newRow("square") << QByteArray(R"(<stroke tool="pen" color="#0000ffff" width="1" capStyle="square">0 0 10 0</stroke>)") << blue << -1
                            << int(Qt::SquareCap);
    // Xournal++ draws a filled highlighter stroke, line and fill, as one shape as see-through as
    // its fill says.
    QTest::newRow("filled highlighter") << QByteArray(R"(<stroke tool="highlighter" color="#ffff007f" width="8" fill="100">0 0 10 0 10 10 0 0</stroke>)")
                                        << QColor(255, 255, 0, 100) << 255 << int(Qt::RoundCap);
}

void TestXopp::importReadsFillAndLineEnds()
{
    QFETCH(QByteArray, stroke);
    QFETCH(QColor, color);
    QFETCH(int, fill);
    QFETCH(int, cap);

    QTemporaryDir dir;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, xournal(page(layer(stroke)))), losses));
    QVERIFY(losses.empty());
    const Stroke *read = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(read);
    QCOMPARE(read->color, color);
    QCOMPARE(read->fill, fill);
    QCOMPARE(int(read->capStyle), cap);
}

void TestXopp::importKeepsWhiteout()
{
    // Whiteout is a stroke of Xournal++'s eraser, drawn as a stroke in its color: white.
    QTemporaryDir dir;
    const QByteArray whiteout = R"(<stroke tool="eraser" color="#ffffffff" width="5.5">0 0 40 0 40 20</stroke>)";
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, xournal(page(layer(whiteout)))), losses));
    QVERIFY(losses.empty());
    const Stroke *read = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(read);
    QCOMPARE(read->color, QColor(Qt::white));
    QCOMPARE(read->penWidth, 5.5);
    QCOMPARE(read->points.size(), 3);
}

void TestXopp::importReadsText_data()
{
    // The font is a Pango font name: the family, then style words. The size is in points, and x
    // and y are the top left corner of the text.
    QTest::addColumn<QByteArray>("font");
    QTest::addColumn<QString>("family");
    QTest::addColumn<bool>("bold");
    QTest::addColumn<bool>("italic");
    QTest::newRow("family") << QByteArray("Sans") << QStringLiteral("Sans") << false << false;
    QTest::newRow("bold") << QByteArray("Sans Bold") << QStringLiteral("Sans") << true << false;
    QTest::newRow("italic") << QByteArray("DejaVu Serif Italic") << QStringLiteral("DejaVu Serif") << false << true;
    QTest::newRow("bold italic") << QByteArray("Noto Sans Bold Italic") << QStringLiteral("Noto Sans") << true << true;
    QTest::newRow("oblique") << QByteArray("Sans Oblique") << QStringLiteral("Sans") << false << true;
}

void TestXopp::importReadsText()
{
    QFETCH(QByteArray, font);
    QFETCH(QString, family);
    QFETCH(bool, bold);
    QFETCH(bool, italic);

    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<text font=")" + font + R"(" size="14.5" x="100" y="200.5" color="#ff0000ff">Hello &amp; good
morning</text>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const QInkDoc::Text *text = elementAt<QInkDoc::Text>(doc, 0, 0);
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("Hello & good\nmorning"));
    QCOMPARE(text->m_font.family(), family);
    QCOMPARE(text->m_font.bold(), bold);
    QCOMPARE(text->m_font.italic(), italic);
    QCOMPARE(text->m_font.pointSizeF(), 14.5);
    QCOMPARE(text->m_color, QColor(255, 0, 0));
    QCOMPARE(text->m_transform, QTransform::fromTranslate(100, 200.5));
    QVERIFY(losses.empty());
}

void TestXopp::importReadsImages()
{
    // An image fills the box given by left, top, right and bottom.
    const QImage image = twoColorImage();
    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<image left="100" top="300" right="200" bottom="350">)" + pngBase64(image) + "</image>"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    const QInkDoc::Image *element = elementAt<QInkDoc::Image>(doc, 0, 0);
    QVERIFY(element);
    QCOMPARE(element->m_image.convertToFormat(QImage::Format_ARGB32), image);
    QCOMPARE(element->m_transform.mapRect(QRectF(element->m_image.rect())), QRectF(100, 300, 100, 50));
    QVERIFY(losses.empty());
}

void TestXopp::importReadsLatexPictures()
{
    // A LaTeX formula stored as a picture comes in as that picture; one stored as a PDF, as
    // Xournal++ does today, cannot be shown and is left out.
    const QImage image = twoColorImage();
    QTemporaryDir dir;
    const QString fileName = writeFile(dir,
                                       xournal(page(layer(R"(<teximage text="e^{i\pi}+1=0" left="10" top="20" right="50" bottom="40">)" + pngBase64(image)
                                                          + "</teximage>" + R"(<teximage text="x^2" left="10" top="60" right="50" bottom="80">)"
                                                          + QByteArray("%PDF-1.5\n%fake\n").toBase64() + "</teximage>"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
    const QInkDoc::Image *element = elementAt<QInkDoc::Image>(doc, 0, 0);
    QVERIFY(element);
    QCOMPARE(element->m_transform.mapRect(QRectF(element->m_image.rect())), QRectF(10, 20, 40, 20));
    QCOMPARE(losses, XoppLosses({XoppLoss::LatexPicture, XoppLoss::LatexLeftOut}));
}

void TestXopp::importMergesLayers()
{
    // Layers are stacked bottom first: merged, the elements keep that order.
    QTemporaryDir dir;
    const QString fileName = writeFile(dir,
                                       xournal(page(layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 1 1</stroke>)")
                                                    + R"(<layer name="Top"><stroke tool="pen" color="#ff0000ff" width="2">0 0 1 1</stroke></layer>)")
                                               + page(layer(R"(<stroke tool="pen" color="#0000ffff" width="3">0 0 1 1</stroke>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(2));
    QCOMPARE(elementAt<Stroke>(doc, 0, 0)->penWidth, 1.0);
    QCOMPARE(elementAt<Stroke>(doc, 0, 1)->penWidth, 2.0);
    QCOMPARE(doc.pages.at(1).elements().size(), size_t(1));
    QCOMPARE(losses, XoppLosses({XoppLoss::MergedLayers}));
}

void TestXopp::importReportsWhatIsLeftOut_data()
{
    QTest::addColumn<QByteArray>("pages");
    QTest::addColumn<XoppLoss>("loss");

    QTest::newRow("PDF background") << page(layer({}), R"(<background type="pdf" domain="absolute" filename="/home/me/paper.pdf" pageno="1"/>)")
                                    << XoppLoss::PdfBackground;
    QTest::newRow("image background") << page(layer({}), R"(<background type="pixmap" domain="absolute" filename="/home/me/paper.png"/>)")
                                      << XoppLoss::ImageBackground;
    QTest::newRow("audio stroke") << page(layer(R"(<stroke tool="pen" ts="1200" fn="rec.ogg" color="#000000ff" width="1">0 0 10 0</stroke>)"))
                                  << XoppLoss::Audio;
    QTest::newRow("audio text") << page(layer(R"(<text font="Sans" size="12" x="0" y="0" color="#000000ff" ts="5" fn="rec.ogg">Hi</text>)")) << XoppLoss::Audio;
    QTest::newRow("unreadable image") << page(layer(R"(<image left="0" top="0" right="10" bottom="10">bm90IGFuIGltYWdl</image>)")) << XoppLoss::ImageLeftOut;
    // An image needs a box with an area to fill, or it could be neither seen nor chosen.
    const QByteArray picture = pngBase64(twoColorImage());
    QTest::newRow("image without width") << page(layer(R"(<image left="10" top="0" right="10" bottom="10">)" + picture + "</image>")) << XoppLoss::ImageLeftOut;
    QTest::newRow("image without height") << page(layer(R"(<image left="0" top="10" right="10" bottom="10">)" + picture + "</image>"))
                                          << XoppLoss::ImageLeftOut;
}

void TestXopp::importReportsWhatIsLeftOut()
{
    QFETCH(QByteArray, pages);
    QFETCH(XoppLoss, loss);

    QTemporaryDir dir;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, xournal(pages)), losses));
    QCOMPARE(losses, XoppLosses({loss}));
    // What can be shown still comes in: the page, blank where its background is left out.
    QCOMPARE(doc.pages.size(), size_t(1));
    QCOMPARE(doc.pages.at(0).backgroundColor(), QColor(Qt::white));
}

void TestXopp::importReadsUncompressedFiles()
{
    QTemporaryDir dir;
    const QString fileName = writeFile(dir, xournal(page(layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 1 1</stroke>)"))), false);

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
}

void TestXopp::importLeavesOutNumbersThatAreNotFinite()
{
    // inf and nan read as numbers, but no size, point or width can be endless: they count as
    // unreadable, as other words do. An unreadable number among a stroke's points is left out, and
    // an unreadable image corner or text position reads as 0; a page and a pen have their usual
    // size. The user is told.
    QTemporaryDir dir;
    const QString fileName = writeFile(dir,
                                       xournal(R"(<page width="inf" height="841">)" + solidWhite
                                               + layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 inf inf 10 10</stroke>)"
                                                       R"(<stroke tool="pen" color="#000000ff" width="nan">0 0 10 10</stroke>)"
                                                       R"(<text font="Sans" size="12" x="inf" y="nan" color="#000000ff">Hi</text>)"
                                                       R"(<image left="nan" top="0" right="10" bottom="10">)"
                                                       + pngBase64(twoColorImage()) + "</image>")
                                               + "</page>"));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).width(), QInkDoc::Page().width());
    QCOMPARE(losses, XoppLosses{XoppLoss::Repaired});
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(4));
    const Stroke *stroke = elementAt<Stroke>(doc, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->points, QPolygonF({QPointF(0, 0), QPointF(10, 10)}));
    stroke = elementAt<Stroke>(doc, 0, 1);
    QVERIFY(stroke);
    QCOMPARE(stroke->penWidth, 1.41);
    const QInkDoc::Text *text = elementAt<QInkDoc::Text>(doc, 0, 2);
    QVERIFY(text);
    QCOMPARE(text->m_transform, QTransform());
    const QInkDoc::Image *image = elementAt<QInkDoc::Image>(doc, 0, 3);
    QVERIFY(image);
    QCOMPARE(image->m_transform.mapRect(QRectF(image->m_image.rect())), QRectF(0, 0, 10, 10));
}

void TestXopp::importReadsOnAfterAnImageItLeavesOut()
{
    // An image left out for its empty box is still read past, so what follows it comes in.
    QTemporaryDir dir;
    const QString fileName = writeFile(dir,
                                       xournal(page(layer(R"(<image left="10" top="0" right="10" bottom="10">)" + pngBase64(twoColorImage()) + "</image>"
                                                          + R"(<stroke tool="pen" color="#000000ff" width="1">0 0 10 10</stroke>)"))));

    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
    QVERIFY(elementAt<Stroke>(doc, 0, 0));
}

void TestXopp::importRejectsOtherFiles_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::newRow("QInk document") << QByteArray(R"(<?xml version="1.0"?><QInk version="0.0.9" docversion="2"><page width="595" height="842"/></QInk>)");
    QTest::newRow("broken XML") << xournal(page(layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 1 1)")));
    QTest::newRow("no pages") << xournal({});
    QTest::newRow("not XML") << QByteArray("PK\x03\x04 a zip archive");
    QTest::newRow("empty") << QByteArray();
}

void TestXopp::importRejectsOtherFiles()
{
    QFETCH(QByteArray, content);

    QTemporaryDir dir;
    Document doc;
    doc.pages.edit(0).setWidth(100);
    XoppLosses losses;
    QVERIFY(!QInkDoc::loadXopp(doc, writeFile(dir, content), losses));
    QVERIFY(!QInkDoc::loadXopp(doc, dir.filePath(QStringLiteral("missing.xopp")), losses));
    // The document is left as it was.
    QCOMPARE(doc.pages.size(), size_t(1));
    QCOMPARE(doc.pages.at(0).width(), 100.0);
}

void TestXopp::exportWritesXournalFormat()
{
    // Gzipped XML as Xournal++ writes it: a stroke's width is the pen width, then, with pressure,
    // the width at every point but the last; colors are #rrggbbaa. A one-point stroke (a dot) is
    // written as two points: Xournal++ refuses strokes of fewer.
    Document doc;
    QInkDoc::Page &page = doc.pages.edit(0);
    page.setBackgroundColor(QColor(0xa0, 0xe8, 0xff));
    page.appendElement(makeStroke(QPolygonF({QPointF(1, 2), QPointF(3.5, 4.25), QPointF(10, 12), QPointF(20, 5)}),
                                  {1.0, 0.8, 0.6, 0.9},
                                  QColor(0, 128, 0),
                                  2.26,
                                  QInkDoc::solidLinePattern)
                           .clone());
    page.appendElement(makeStroke(QPolygonF({QPointF(0, 0), QPointF(10, 10)}), {1.0, 1.0}, QColor(0, 0, 0), 1.41, QInkDoc::dashLinePattern).clone());
    page.appendElement(makeStroke(QPolygonF({QPointF(0, 20), QPointF(10, 20)}), {1.0, 1.0}, QColor(0, 0, 0), 1.0, QInkDoc::dotLinePattern).clone());
    page.appendElement(makeStroke(QPolygonF({QPointF(30, 40)}), {1.0}, QColor(255, 0, 0), 2.0, QInkDoc::solidLinePattern).clone());
    page.appendElement(
        makeStroke(QPolygonF({QPointF(0, 50), QPointF(100, 50)}), {1.0, 1.0}, QColor(255, 255, 0, 0x7f), 8.5, QInkDoc::solidLinePattern).clone());

    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("note.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses));
    QVERIFY(losses.empty());

    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.read(2) == QByteArray("\x1f\x8b"));
    const QString xml = QString::fromUtf8(decompressedFile(fileName));
    QVERIFY2(xml.contains(QStringLiteral(R"(<xournal creator="QInk )" DISPLAY_VERSION R"(" fileversion="4">)")), qPrintable(xml));
    QVERIFY(xml.contains(QStringLiteral(R"(<page width="595" height="842">)")));
    QVERIFY(xml.contains(QStringLiteral(R"(<background type="solid" color="#a0e8ffff" style="plain"/>)")));
    QCOMPARE(xml.count(QStringLiteral("<layer>")), 1);
    QVERIFY(xml.contains(
        QStringLiteral(R"(<stroke tool="pen" color="#008000ff" width="2.26 2.26 1.808 1.356" capStyle="round">1 2 3.5 4.25 10 12 20 5</stroke>)")));
    // Xournal++'s dash lengths are in points, QInk's grow with the pen width: dashes keep their
    // length as a custom style, or, with a pen of 1 point, as Xournal++'s style of that length.
    QVERIFY(xml.contains(QStringLiteral(R"(<stroke tool="pen" color="#000000ff" width="1.41" capStyle="round" style="cust: 8.46 4.23">0 0 10 10</stroke>)")));
    QVERIFY(xml.contains(QStringLiteral(R"(<stroke tool="pen" color="#000000ff" width="1" capStyle="round" style="dot">0 20 10 20</stroke>)")));
    QVERIFY(xml.contains(QStringLiteral(R"(<stroke tool="pen" color="#ff0000ff" width="2" capStyle="round">30 40 30 40</stroke>)")));
    QVERIFY(xml.contains(QStringLiteral(R"(<stroke tool="highlighter" color="#ffff007f" width="8.5" capStyle="round">0 50 100 50</stroke>)")));
}

void TestXopp::exportRoundTripKeepsStrokes()
{
    // Pressures come back for every point but the last, which keeps the one before it. Line
    // patterns, also unnamed ones, come back.
    Document doc;
    QInkDoc::Page &page = doc.pages.edit(0);
    page.setWidth(400);
    page.setHeight(300);
    page.setBackgroundColor(QColor(255, 255, 128));
    const Stroke pressured = makeStroke(QPolygonF({QPointF(1, 2), QPointF(3.5, 4.25), QPointF(10, 12), QPointF(20, 5)}),
                                        {1.0, 0.8, 0.6, 0.9},
                                        QColor(51, 51, 204),
                                        2.26,
                                        QInkDoc::dashDotLinePattern);
    const Stroke custom = makeStroke(QPolygonF({QPointF(0, 0), QPointF(50, 0)}), {1.0, 1.0}, QColor(0, 0, 0), 1.41, {4.0, 2.5});
    page.appendElement(pressured.clone());
    page.appendElement(custom.clone());

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document imported = roundTrip(doc, exportLosses, importLosses);
    // Also saved in between: the .qink file keeps all of it.
    QTemporaryDir dir;
    const QString between = dir.filePath(QStringLiteral("between.qink"));
    QVERIFY(imported.saveQInk(between));
    Document saved;
    QVERIFY(saved.loadQInk(between));
    Document reloaded = roundTrip(saved, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(1));
    QCOMPARE(reloaded.pages.at(0).width(), 400.0);
    QCOMPARE(reloaded.pages.at(0).height(), 300.0);
    QCOMPARE(reloaded.pages.at(0).backgroundColor(), QColor(255, 255, 128));
    QCOMPARE(reloaded.pages.at(0).elements().size(), size_t(2));

    const Stroke *first = elementAt<Stroke>(reloaded, 0, 0);
    QVERIFY(first);
    QCOMPARE(first->points, pressured.points);
    QCOMPARE(first->color, pressured.color);
    QCOMPARE(first->penWidth, pressured.penWidth);
    QCOMPARE(first->pattern, pressured.pattern);
    const QVector<qreal> pressures = {1.0, 0.8, 0.6, 0.6};
    QCOMPARE(first->pressures.size(), pressures.size());
    for (qsizetype i = 0; i < pressures.size(); ++i) {
        QVERIFY2(qAbs(first->pressures.at(i) - pressures.at(i)) < 1e-9,
                 qPrintable(QStringLiteral("pressure %1: %2 != %3").arg(i).arg(first->pressures.at(i)).arg(pressures.at(i))));
    }

    const Stroke *second = elementAt<Stroke>(reloaded, 0, 1);
    QVERIFY(second);
    QCOMPARE(second->pattern, custom.pattern);
    QCOMPARE(second->pressures, custom.pressures);
    QVERIFY(exportLosses.empty());
    QVERIFY(importLosses.empty());
}

void TestXopp::exportKeepsFillAndLineEnds()
{
    // A filled see-through stroke is a filled highlighter stroke to Xournal++, whose fill is how
    // see-through all of it is.
    Document doc;
    QInkDoc::Page &page = doc.pages.edit(0);
    const QPolygonF triangle({QPointF(0, 0), QPointF(10, 0), QPointF(10, 10), QPointF(0, 0)});
    Stroke filled = makeStroke(triangle, {1, 1, 1, 1}, QColor(0, 0, 255), 1.0, QInkDoc::solidLinePattern);
    filled.fill = 128;
    filled.capStyle = Qt::FlatCap;
    Stroke square = makeStroke(QPolygonF({QPointF(0, 20), QPointF(10, 20)}), {1, 1}, QColor(0, 0, 0), 2.0, QInkDoc::solidLinePattern);
    square.capStyle = Qt::SquareCap;
    Stroke highlight = makeStroke(triangle.translated(20, 0), {1, 1, 1, 1}, QColor(255, 255, 0, 100), 8.0, QInkDoc::solidLinePattern);
    highlight.fill = 255;
    page.appendElement(filled.clone());
    page.appendElement(square.clone());
    page.appendElement(highlight.clone());

    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("filled.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses));
    QVERIFY(losses.empty());
    const QString xml = QString::fromUtf8(decompressedFile(fileName));
    QVERIFY2(xml.contains(QStringLiteral(R"(<stroke tool="pen" color="#0000ffff" width="1" capStyle="butt" fill="128">)")), qPrintable(xml));
    QVERIFY(xml.contains(QStringLiteral(R"(<stroke tool="pen" color="#000000ff" width="2" capStyle="square">)")));
    QVERIFY(xml.contains(QStringLiteral(R"(<stroke tool="highlighter" color="#ffff007f" width="8" capStyle="round" fill="100">)")));

    XoppLosses importLosses;
    Document reloaded;
    QVERIFY(QInkDoc::loadXopp(reloaded, fileName, importLosses));
    QVERIFY(importLosses.empty());
    const Stroke *stroke = elementAt<Stroke>(reloaded, 0, 0);
    QCOMPARE(stroke->fill, 128);
    QCOMPARE(stroke->capStyle, Qt::FlatCap);
    QCOMPARE(stroke->color, QColor(0, 0, 255));
    stroke = elementAt<Stroke>(reloaded, 0, 1);
    QCOMPARE(stroke->fill, -1);
    QCOMPARE(stroke->capStyle, Qt::SquareCap);
    stroke = elementAt<Stroke>(reloaded, 0, 2);
    QCOMPARE(stroke->fill, 255);
    QCOMPARE(stroke->color, QColor(255, 255, 0, 100));
}

void TestXopp::exportKeepsPointsWithoutPressure()
{
    // Xournal++ drops points of width 0, so a point without pressure, as where the pen lands, gets
    // a tiny width instead and comes back with almost no pressure.
    Document doc;
    doc.pages.edit(0).appendElement(
        makeStroke(QPolygonF({QPointF(0, 0), QPointF(10, 0), QPointF(20, 0)}), {0.0, 0.5, 1.0}, QColor(0, 0, 0), 2.0, QInkDoc::solidLinePattern).clone());
    doc.pages.edit(0).appendElement(
        makeStroke(QPolygonF({QPointF(0, 10), QPointF(10, 10)}), {0.0, 0.0}, QColor(0, 0, 0), 2.0, QInkDoc::solidLinePattern).clone());

    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("light.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses));
    const QString xml = QString::fromUtf8(decompressedFile(fileName));
    const QRegularExpression widthPattern(QStringLiteral("<stroke [^>]*width=\"([^\"]*)\""));
    auto widths = widthPattern.globalMatch(xml);
    int strokes = 0;
    while (widths.hasNext()) {
        ++strokes;
        for (const QString &width : widths.next().captured(1).split(u' ')) {
            QVERIFY2(width.toDouble() > 0, qPrintable(xml));
        }
    }
    QCOMPARE(strokes, 2);

    XoppLosses importLosses;
    Document reloaded;
    QVERIFY(QInkDoc::loadXopp(reloaded, fileName, importLosses));
    const Stroke *stroke = elementAt<Stroke>(reloaded, 0, 0);
    QVERIFY(stroke);
    QCOMPARE(stroke->points.size(), 3);
    QVERIFY(stroke->pressures.at(0) > 0 && stroke->pressures.at(0) < 0.01);
    QCOMPARE(stroke->pressures.at(1), 0.5);
}

void TestXopp::exportKeepsText()
{
    // Text keeps its font, size, color and place; text that is only enlarged keeps its look as a
    // larger font.
    QFont font(QStringLiteral("DejaVu Serif"));
    font.setPointSizeF(14.5);
    font.setBold(true);
    font.setItalic(true);
    QTransform enlarged = QTransform::fromScale(2, 2);
    enlarged *= QTransform::fromTranslate(30, 40);

    Document doc;
    doc.pages.edit(0).appendElement(
        makeText(QStringLiteral("Hello & <good>\nmorning"), font, QColor(255, 0, 0), QTransform::fromTranslate(100, 200.5)).clone());
    doc.pages.edit(0).appendElement(makeText(QStringLiteral("Big"), font, QColor(0, 0, 255), enlarged).clone());

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(1));
    QCOMPARE(reloaded.pages.at(0).elements().size(), doc.pages.at(0).elements().size());
    const QInkDoc::Text *text = elementAt<QInkDoc::Text>(reloaded, 0, 0);
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("Hello & <good>\nmorning"));
    QCOMPARE(text->m_font.family(), QStringLiteral("DejaVu Serif"));
    QVERIFY(text->m_font.bold());
    QVERIFY(text->m_font.italic());
    QCOMPARE(text->m_font.pointSizeF(), 14.5);
    QCOMPARE(text->m_color, QColor(255, 0, 0));
    QCOMPARE(text->m_transform, QTransform::fromTranslate(100, 200.5));

    const QInkDoc::Text *big = elementAt<QInkDoc::Text>(reloaded, 0, 1);
    QVERIFY(big);
    QCOMPARE(big->m_font.pointSizeF(), 29.0);
    QCOMPARE(big->m_transform, QTransform::fromTranslate(30, 40));
    QVERIFY(exportLosses.empty());
}

void TestXopp::exportKeepsFontNames_data()
{
    QTest::addColumn<QString>("family");
    QTest::addColumn<int>("weight");
    QTest::addColumn<bool>("italic");
    QTest::addColumn<QByteArray>("written");
    QTest::newRow("plain") << "DejaVu Sans" << 400 << false << QByteArray("DejaVu Sans");
    QTest::newRow("light") << "DejaVu Sans" << 300 << false << QByteArray("DejaVu Sans Light");
    QTest::newRow("semi-bold") << "DejaVu Sans" << 600 << true << QByteArray("DejaVu Sans Semi-Bold Italic");
    QTest::newRow("black") << "DejaVu Sans" << 900 << false << QByteArray("DejaVu Sans Heavy");
    // Pango reads such a word as a style, and a number as a size, unless a comma ends the family.
    QTest::newRow("a weight in the family's name") << "Arial Black" << 400 << false << QByteArray("Arial Black,");
    QTest::newRow("the same, bold") << "Arial Black" << 700 << true << QByteArray("Arial Black, Bold Italic");
    QTest::newRow("a number in the family's name") << "Latin Modern 10" << 400 << false << QByteArray("Latin Modern 10,");
}

void TestXopp::exportKeepsFontNames()
{
    QFETCH(QString, family);
    QFETCH(int, weight);
    QFETCH(bool, italic);
    QFETCH(QByteArray, written);
    QFont font(family);
    font.setPointSizeF(12);
    font.setWeight(static_cast<QFont::Weight>(weight));
    font.setItalic(italic);
    Document doc;
    doc.pages.edit(0).appendElement(makeText(QStringLiteral("Name"), font, QColor(0, 0, 0), QTransform()).clone());
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("exported.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses));
    const QByteArray xml = decompressedFile(fileName);
    QVERIFY2(xml.contains("font=\"" + written + "\""), xml.constData());
    Document reloaded;
    QVERIFY(QInkDoc::loadXopp(reloaded, fileName, losses));
    QCOMPARE(losses, XoppLosses());
    const QFont read = elementAt<QInkDoc::Text>(reloaded, 0, 0)->m_font;
    QCOMPARE(read.family(), family);
    QCOMPARE(int(read.weight()), weight);
    QCOMPARE(read.italic(), italic);
}

void TestXopp::exportTellsWhatItChanges_data()
{
    // Everything else about these texts and strokes comes back: only what is told is changed.
    QTest::addColumn<std::shared_ptr<QInkDoc::Element>>("element");
    QTest::addColumn<XoppLosses>("told");
    const auto text = [](const std::function<void(QInkDoc::Text &)> &change) {
        QFont font(QStringLiteral("DejaVu Sans"));
        font.setPointSizeF(12);
        QInkDoc::Text made = makeText(QStringLiteral("Hello"), font, QColor(0, 0, 255), QTransform());
        change(made);
        return std::shared_ptr<QInkDoc::Element>(made.clone());
    };
    const auto stroke = [](int alpha, int fill) {
        Stroke made =
            makeStroke(QPolygonF({QPointF(0, 0), QPointF(50, 0), QPointF(50, 50)}), {1.0, 1.0, 1.0}, QColor(255, 0, 0, alpha), 2.0, QInkDoc::solidLinePattern);
        made.fill = fill;
        return std::shared_ptr<QInkDoc::Element>(made.clone());
    };
    const XoppLosses style = {XoppLoss::TextStyle};
    const XoppLosses color = {XoppLoss::SeeThroughColor};
    QTest::newRow("plain text") << text([](QInkDoc::Text &) { }) << XoppLosses();
    QTest::newRow("underlined") << text([](QInkDoc::Text &t) {
        t.m_font.setUnderline(true);
    }) << style;
    QTest::newRow("struck out") << text([](QInkDoc::Text &t) {
        t.m_font.setStrikeOut(true);
    }) << style;
    QTest::newRow("stretched") << text([](QInkDoc::Text &t) {
        t.m_font.setStretch(QFont::Condensed);
    }) << style;
    QTest::newRow("a weight without a name") << text([](QInkDoc::Text &t) {
        t.m_font.setWeight(static_cast<QFont::Weight>(650));
    }) << style;
    QTest::newRow("see-through text") << text([](QInkDoc::Text &t) {
        t.m_color.setAlpha(128);
    }) << color;
    QTest::newRow("pen") << stroke(255, -1) << XoppLosses();
    QTest::newRow("pen, light fill") << stroke(255, 128) << XoppLosses();
    QTest::newRow("highlighter") << stroke(0x7f, -1) << XoppLosses();
    QTest::newRow("highlighter, filled") << stroke(0x7f, 255) << XoppLosses();
    QTest::newRow("highlighter, light fill") << stroke(0x7f, 128) << color;
    QTest::newRow("faint") << stroke(40, -1) << color;
    QTest::newRow("faint, filled") << stroke(40, 255) << XoppLosses();
}

void TestXopp::exportTellsWhatItChanges()
{
    QFETCH(std::shared_ptr<QInkDoc::Element>, element);
    QFETCH(XoppLosses, told);
    Document doc;
    doc.pages.edit(0).appendElement(element->clone());
    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(exportLosses, told);
    const auto written = [](const Document &document) {
        QByteArray xml;
        QXmlStreamWriter writer(&xml);
        document.pages.at(0).elements().at(0)->toXml(writer);
        return xml;
    };
    if (told.empty()) {
        QCOMPARE(written(reloaded), written(doc));
    } else {
        QVERIFY(written(reloaded) != written(doc));
    }
}

void TestXopp::exportTellsOfASeeThroughPage()
{
    Document doc;
    doc.pages.edit(0).setBackgroundColor(QColor(255, 255, 0, 100));
    XoppLosses exportLosses;
    XoppLosses importLosses;
    roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(exportLosses, XoppLosses({XoppLoss::SeeThroughColor}));
}

void TestXopp::exportKeepsPixelSizedText()
{
    // A font sized in pixels is drawn that many page units high, so 20 pixels are 20 points.
    QFont font(QStringLiteral("DejaVu Sans"));
    font.setPixelSize(20);
    Document doc;
    doc.pages.edit(0).appendElement(makeText(QStringLiteral("Pixels"), font, QColor(0, 0, 0), QTransform::fromTranslate(10, 20)).clone());

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(1));
    const QInkDoc::Text *text = elementAt<QInkDoc::Text>(reloaded, 0, 0);
    QVERIFY(text);
    QCOMPARE(text->m_font.pointSizeF(), 20.0);
}

void TestXopp::exportSavesTurnedTextUpright()
{
    // Xournal++ 1.3 cannot turn text: rotated text is saved upright where its first line starts.
    QFont font(QStringLiteral("Sans"));
    font.setPointSizeF(12);
    QTransform turned;
    turned.translate(50, 60);
    turned.rotate(30);

    Document doc;
    doc.pages.edit(0).appendElement(makeText(QStringLiteral("Tilted"), font, QColor(0, 0, 0), turned).clone());

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(1));
    QCOMPARE(reloaded.pages.at(0).elements().size(), doc.pages.at(0).elements().size());
    QCOMPARE(exportLosses, XoppLosses({XoppLoss::UprightText}));
    const QInkDoc::Text *text = elementAt<QInkDoc::Text>(reloaded, 0, 0);
    QVERIFY(text);
    QCOMPARE(text->m_font.pointSizeF(), 12.0);
    QCOMPARE(text->m_transform, QTransform::fromTranslate(50, 60));
}

void TestXopp::exportKeepsImages()
{
    const QImage picture = twoColorImage();
    QInkDoc::Image image(QPointF(0, 0));
    image.m_image = picture;
    image.m_transform = QTransform(25, 0, 0, 25, 100, 300); // 100 x 50 at 100, 300

    Document doc;
    doc.pages.edit(0).appendElement(image.clone());

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(1));
    QCOMPARE(reloaded.pages.at(0).elements().size(), doc.pages.at(0).elements().size());
    const QInkDoc::Image *element = elementAt<QInkDoc::Image>(reloaded, 0, 0);
    QVERIFY(element);
    QCOMPARE(element->m_image.convertToFormat(QImage::Format_ARGB32), picture);
    QCOMPARE(element->m_transform, image.m_transform);
    QVERIFY(exportLosses.empty());
}

void TestXopp::exportSavesTurnedImagesAsTheyLook()
{
    // Xournal++ 1.3 places images upright in a box: a turned image is saved as a picture of how it
    // looks, filling its bounding box, at least as sharp as the original.
    QImage picture(40, 20, QImage::Format_ARGB32);
    picture.fill(QColor(255, 0, 0));
    QInkDoc::Image image(QPointF(0, 0));
    image.m_image = picture;
    QTransform turned;
    turned.translate(200, 200);
    turned.rotate(45);
    image.m_transform = turned;

    Document doc;
    doc.pages.edit(0).appendElement(image.clone());

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(1));
    QCOMPARE(reloaded.pages.at(0).elements().size(), doc.pages.at(0).elements().size());
    QVERIFY(exportLosses.empty());
    const QInkDoc::Image *element = elementAt<QInkDoc::Image>(reloaded, 0, 0);
    QVERIFY(element);
    const QRectF box = element->m_transform.mapRect(QRectF(element->m_image.rect()));
    const QRectF expected = image.boundingRect();
    QVERIFY2(qAbs(box.left() - expected.left()) < 1e-6 && qAbs(box.top() - expected.top()) < 1e-6 && qAbs(box.width() - expected.width()) < 1e-6
                 && qAbs(box.height() - expected.height()) < 1e-6,
             qPrintable(QStringLiteral("%1 %2 %3 %4").arg(box.left()).arg(box.top()).arg(box.width()).arg(box.height())));
    QVERIFY(element->m_image.width() >= qFloor(expected.width()));
    // The middle is red, the corners of the box are clear.
    const QImage saved = element->m_image.convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(saved.pixelColor(saved.width() / 2, saved.height() / 2), QColor(255, 0, 0));
    QCOMPARE(saved.pixelColor(0, 0).alpha(), 0);
}

void TestXopp::exportOfASqueezedTurnedPictureIsBounded_data()
{
    QTest::addColumn<int>("side"); // of the picture, in pixels
    QTest::addColumn<qreal>("stretch"); // times as wide, 1/stretch as high
    QTest::addColumn<qreal>("angle");
    QTest::addColumn<int>("most"); // pixels exported
    QTest::newRow("turned") << 100 << 1.0 << 45.0 << 142 * 142;
    QTest::newRow("4:1") << 100 << 2.0 << 45.0 << 178 * 178;
    QTest::newRow("100:1") << 100 << 10.0 << 45.0 << 716 * 716; // small: as sharp as it is
    QTest::newRow("1600:1") << 100 << 40.0 << 45.0 << 1025 * 1025;
    QTest::newRow("a large one, 100:1") << 1000 << 10.0 << 45.0 << 2001 * 2001; // four times its pixels
    QTest::newRow("beyond what a number holds") << 100 << 1e6 << 45.0 << 1025 * 1025;
}

void TestXopp::exportOfASqueezedTurnedPictureIsBounded()
{
    // A narrow strip, turned, lies in a box many times its own size: it asked for hundreds of times
    // the picture's pixels, up to gigabytes.
    QFETCH(int, side);
    QFETCH(qreal, stretch);
    QFETCH(qreal, angle);
    QFETCH(int, most);
    QInkDoc::Image image(QPointF(0, 0));
    image.m_image = QImage(side, side, QImage::Format_RGB32);
    image.m_image.fill(Qt::darkGreen);
    image.m_transform = QTransform().translate(300, 300).rotate(angle).scale(stretch, 1.0 / stretch);
    Document doc;
    doc.pages.edit(0).appendElement(image.clone());
    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(exportLosses, XoppLosses());
    const QInkDoc::Image *element = elementAt<QInkDoc::Image>(reloaded, 0, 0);
    QVERIFY(element);
    const QSize size = element->m_image.size();
    QVERIFY2(size.width() * size.height() <= most, qPrintable(QStringLiteral("%1 x %2").arg(size.width()).arg(size.height())));
    QVERIFY(size.width() * size.height() >= most * 9 / 10); // and no fewer than it needs
    if (stretch < 100) {
        QVERIFY(element->m_image.pixelColor(size.width() / 2, size.height() / 2).alpha() > 0);
    }
}

void TestXopp::exportPictureShownAgainLooksAsEachShows()
{
    // One picture shown in several places is encoded once for each way it looks: moved, it looks
    // the same; turned otherwise, it has a picture of its own.
    QImage picture(40, 20, QImage::Format_ARGB32);
    picture.fill(QColor(255, 0, 0));
    picture.setPixelColor(39, 19, QColor(0, 0, 255));
    const auto shown = [&](QTransform transform) {
        QInkDoc::Image image(QPointF(0, 0));
        image.m_image = picture;
        image.m_transform = transform;
        return image.clone();
    };
    Document doc;
    doc.pages.edit(0).appendElement(shown(QTransform::fromTranslate(10, 10)));
    doc.pages.edit(0).appendElement(shown(QTransform::fromTranslate(300, 10)));
    doc.pages.edit(0).appendElement(shown(QTransform().rotate(45) * QTransform::fromTranslate(100, 300)));
    doc.pages.edit(0).appendElement(shown(QTransform().rotate(45) * QTransform::fromTranslate(300, 300)));
    doc.pages.edit(0).appendElement(shown(QTransform().rotate(90) * QTransform::fromTranslate(100, 500)));
    doc.pages.edit(0).appendElement(shown(QTransform::fromScale(-1, 1) * QTransform::fromTranslate(300, 500)));
    doc.pages.edit(0).appendElement(shown(QTransform::fromScale(1, -1) * QTransform::fromTranslate(400, 600)));

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.at(0).elements().size(), size_t(7));
    std::vector<const QInkDoc::Image *> images;
    for (size_t i = 0; i < 7; ++i) {
        images.push_back(elementAt<QInkDoc::Image>(reloaded, 0, i));
        QVERIFY(images.back());
        // Each where it was shown.
        const QRectF box = images.back()->m_transform.mapRect(QRectF(images.back()->m_image.rect()));
        QVERIFY(qAbs(box.left() - doc.pages.at(0).elements().at(i)->boundingRect().left()) < 1e-6);
    }
    QCOMPARE(images[1]->m_image, images[0]->m_image);
    QCOMPARE(images[3]->m_image, images[2]->m_image);
    QVERIFY(images[4]->m_image.size() != images[2]->m_image.size()); // turned a quarter: taller than wide
    QVERIFY(images[4]->m_image.height() > images[4]->m_image.width());
    // Mirrored, then upside down: the same size as upright, the blue corner elsewhere.
    QCOMPARE(images[0]->m_image.pixelColor(39, 19), QColor(0, 0, 255));
    QCOMPARE(images[5]->m_image.size(), images[0]->m_image.size());
    QVERIFY(images[5]->m_image.pixelColor(39, 19) != QColor(0, 0, 255));
    QVERIFY(images[5]->m_image.pixelColor(0, 19).blue() > 200);
    QCOMPARE(images[6]->m_image.size(), images[0]->m_image.size());
    QVERIFY(images[6]->m_image.pixelColor(39, 0).blue() > 200);
    QVERIFY(images[6]->m_image.pixelColor(0, 19).blue() < 50);
}

void TestXopp::exportTurnedPictureShownAgainIsWrittenAsIfShownOnce()
{
    // Where a turned picture is shown changes its drawing by rounding: a picture written once for
    // many places must be the one each place would have alone, byte for byte.
    QImage picture(173, 97, QImage::Format_ARGB32);
    QRandomGenerator random(7);
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x) {
            picture.setPixel(x, y, random.generate() | 0xff000000);
        }
    }
    const auto shown = [&](qreal x) {
        QInkDoc::Image image(QPointF(0, 0));
        image.m_image = picture;
        image.m_transform = QTransform().rotate(90).scale(0.41, 0.41) * QTransform::fromTranslate(x, 200);
        return image.clone();
    };
    const auto pictures = [](Document &document) {
        QTemporaryDir dir;
        const QString fileName = dir.filePath(QStringLiteral("out.xopp"));
        XoppLosses losses;
        if (!QInkDoc::saveXopp(document, fileName, losses)) {
            return QList<QByteArray>();
        }
        const QByteArray xml = decompressedFile(fileName);
        QList<QByteArray> found;
        for (qsizetype at = xml.indexOf("<image"); at != -1; at = xml.indexOf("<image", at + 1)) {
            const qsizetype start = xml.indexOf('>', at) + 1;
            found << xml.mid(start, xml.indexOf("</image>", start) - start);
        }
        return found;
    };
    Document all;
    QList<QByteArray> alone;
    for (int i = 0; i < 30; ++i) {
        const qreal x = 100 + i * 7.31;
        all.pages.edit(0).appendElement(shown(x));
        Document one;
        one.pages.edit(0).appendElement(shown(x));
        alone << pictures(one).value(0);
    }
    const QList<QByteArray> together = pictures(all);
    QCOMPARE(together.size(), 30);
    for (int i = 0; i < 30; ++i) {
        QVERIFY2(together.at(i) == alone.at(i), qPrintable(QStringLiteral("showing %1").arg(i)));
    }
}

// Strokes are written as they always were: long fractions, negatives and exponents included.
void TestXopp::xoppStrokeIsWrittenAsBefore()
{
    Document doc;
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(595.2756, -0.000012345), QPointF(1e7, 3.14159265), QPointF(-12.5, 0.1 + 0.2)});
    stroke.pressures = QVector<qreal>({0.333333333, 1, 0.0000123});
    stroke.penWidth = 2.26;
    stroke.color = QColor(10, 20, 30);
    stroke.pattern = QInkDoc::solidLinePattern;
    doc.pages.edit(0).appendElement(stroke.clone());
    Stroke dot = stroke;
    dot.points = QPolygonF({QPointF(1.0 / 3, 2e-9)});
    dot.pressures = QVector<qreal>({0.5});
    doc.pages.edit(0).appendElement(dot.clone());

    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("out.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses));
    const QByteArray xml = decompressedFile(fileName);
    const qsizetype start = xml.indexOf("<stroke");
    QCOMPARE(xml.mid(start, xml.lastIndexOf("</stroke>") + 9 - start),
             QByteArray("<stroke tool=\"pen\" color=\"#0a141eff\" width=\"2.26 0.7533333326 2.26\" capStyle=\"round\">"
                        "595.2756 -1.2345e-05 10000000 3.14159265 -12.5 0.3</stroke>"
                        "<stroke tool=\"pen\" color=\"#0a141eff\" width=\"1.13\" capStyle=\"round\">"
                        "0.3333333333 2e-09 0.3333333333 2e-09</stroke>"));
}

void TestXopp::exportRoundTripKeepsSampleDocument()
{
    Document doc;
    QVERIFY(doc.loadQInk(QStringLiteral(QINK_TEST_DATA_DIR "/MrWriter.moj")));

    XoppLosses exportLosses;
    XoppLosses importLosses;
    Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), doc.pages.size());
    for (size_t i = 0; i < doc.pages.size(); ++i) {
        QCOMPARE(reloaded.pages.at(i).width(), doc.pages.at(i).width());
        QCOMPARE(reloaded.pages.at(i).height(), doc.pages.at(i).height());
        QCOMPARE(reloaded.pages.at(i).elements().size(), doc.pages.at(i).elements().size());
    }
    QVERIFY(importLosses.empty());
}

void TestXopp::exportFailsForUnwritableFile()
{
    Document doc;
    XoppLosses losses;
    QVERIFY(!QInkDoc::saveXopp(doc, QStringLiteral("/nonexistent-folder/note.xopp"), losses));
}

namespace
{

// Xournal++'s background element for a paper, as it writes it: config only with settings.
QByteArray xournalBackground(const QInkDoc::PageBackground &background, const QByteArray &color = "#ffffffff")
{
    QByteArray element = R"(<background type="solid" color=")" + color + R"(" style=")" + background.styleName().toUtf8() + '"';
    if (!background.configString().isEmpty()) {
        element += R"( config=")" + background.configString().toUtf8() + '"';
    }
    return element + "/>";
}

}

void TestXopp::importReadsEveryPaper_data()
{
    QTest::addColumn<QInkDoc::PageBackground>("background");
    for (const QInkDoc::PageBackground::Entry &entry : QInkDoc::PageBackground::xournalEntries()) {
        QTest::newRow(entry.name) << entry.background;
    }
    QTest::newRow("spacing and colours") << QInkDoc::PageBackground::fromXournal(u"graph", u"r1=20,f1=0xff336699,af1=0xff99aabb");
}

void TestXopp::importReadsEveryPaper()
{
    // Each of Xournal++'s papers comes in as it is, and nothing is reported left out.
    QFETCH(QInkDoc::PageBackground, background);
    QTemporaryDir dir;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, xournal(page(layer({}), xournalBackground(background, "#202020ff")))), losses));
    QVERIFY(losses.empty());
    QCOMPARE(doc.pages.at(0).background(), background);
    QCOMPARE(doc.pages.at(0).backgroundColor(), QColor(0x20, 0x20, 0x20));
}

void TestXopp::exportWritesEveryPaper_data()
{
    importReadsEveryPaper_data();
}

void TestXopp::exportWritesEveryPaper()
{
    QFETCH(QInkDoc::PageBackground, background);
    Document doc;
    doc.pages.edit(0).setBackground(background);
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("note.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses));
    QVERIFY(losses.empty());
    const QByteArray xml = decompressedFile(fileName);
    QVERIFY2(xml.contains(xournalBackground(background)), xml.constData());
}

void TestXopp::exportRoundTripKeepsBackgrounds()
{
    Document doc;
    doc.pages.edit(0).setBackground(QInkDoc::PageBackground::fromXournal(u"isograph", u"zz=1,r1=20"));
    doc.pages.push_back(QInkDoc::Page());
    doc.pages.edit(1).setBackground(QInkDoc::PageBackground::fromXournal(u"lined", u"m1=-72"));
    XoppLosses exportLosses;
    XoppLosses importLosses;
    const Document reloaded = roundTrip(doc, exportLosses, importLosses);
    QCOMPARE(reloaded.pages.size(), size_t(2));
    QCOMPARE(reloaded.pages.at(0).background(), doc.pages.at(0).background());
    QCOMPARE(reloaded.pages.at(1).background(), doc.pages.at(1).background());
    QVERIFY(importLosses.empty());
}

// The PDF is where the .xopp names it: a path, or one relative to the .xopp's folder. Only the
// first PDF page names it; each says its page, counted from 1.
// Importing an .xopp reports how far it has come and stops when asked, changing nothing.
void TestXopp::xoppReadReportsProgressAndStops()
{
    QTemporaryDir folder;
    QInkDoc::Document saved;
    saved.pages.clear();
    for (int i = 0; i < 50; ++i) {
        QInkDoc::Page page;
        QInkDoc::Stroke stroke;
        stroke.penWidth = 1.41;
        stroke.points = QPolygonF({QPointF(10, 10), QPointF(100, 50), QPointF(200, 80)});
        stroke.pressures = {1.0, 0.8, 0.6};
        page.appendElement(stroke.clone());
        saved.pages.push_back(std::move(page));
    }
    const QString file = folder.filePath(QStringLiteral("fifty.xopp"));
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(saved, file, losses));

    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&percents](int percent) {
        percents.append(percent);
    };
    QInkDoc::Document imported;
    QVERIFY(QInkDoc::loadXopp(imported, file, losses, {}, &progress));
    QVERIFY2(percents.size() >= 10, qPrintable(QString::number(percents.size())));
    for (qsizetype i = 1; i < percents.size(); ++i) {
        QVERIFY(percents.at(i) > percents.at(i - 1));
    }
    QCOMPARE(percents.last(), 100);

    QInkDoc::LoadProgress stopping;
    stopping.onPercent = [&stopping](int percent) {
        if (percent >= 30) {
            stopping.cancel();
        }
    };
    QInkDoc::Document stopped;
    QVERIFY(!QInkDoc::loadXopp(stopped, file, losses, {}, &stopping));
    QCOMPARE(stopped.pages.size(), size_t(1));
}

// Read on threads, a page each, a file comes in as read on one thread, with the same losses.
void TestXopp::threadedImportIsOneThreadsImport()
{
    QTemporaryDir dir;
    const QString fileName = manyKindsOfXoppPages(dir, 40);

    QInkDoc::ReadThreads::setEnabled(false);
    Document one;
    XoppLosses oneLosses;
    QVERIFY(QInkDoc::loadXopp(one, fileName, oneLosses));

    QInkDoc::ReadThreads::setEnabled(true);
    QInkDoc::ReadThreads::setPieceBytes(1);
    Document many;
    XoppLosses manyLosses;
    QVERIFY(QInkDoc::loadXopp(many, fileName, manyLosses));

    QCOMPARE(many.pages.size(), size_t(40));
    QCOMPARE(summaries(many), summaries(one));
    QCOMPARE(manyLosses, oneLosses);
    QCOMPARE(manyLosses, XoppLosses({XoppLoss::PdfUnreadable, XoppLoss::ImageBackground, XoppLoss::MergedLayers, XoppLoss::Audio}));
    QVERIFY(!many.pages.at(3).hasPdf()); // its page is past the PDF's end
    QCOMPARE(many.pages.at(10).pdfPage(), 2);
    QVERIFY(many.documentChanged());
}

// Cancelled while its pages are read on threads, nothing is imported.
void TestXopp::threadedImportCancels()
{
    QTemporaryDir dir;
    const QString fileName = manyKindsOfXoppPages(dir, 3000);
    QInkDoc::ReadThreads::setPieceBytes(1);
    QInkDoc::LoadProgress progress;
    int highest = 0;
    // Cancelled once its pages are being read (30% is the file unpacked): however fast the pieces
    // are read, the import does not finish.
    progress.onPercent = [&](int percent) {
        highest = std::max(highest, percent);
        if (percent >= 30) {
            progress.cancel();
        }
    };
    Document doc;
    XoppLosses losses;
    QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
    QVERIFY(highest >= 30);
    QVERIFY(highest < 100);
    QCOMPARE(doc.pages.size(), size_t(1));
    QVERIFY(losses.empty());
}

// A broken page (a stroke left open), read on a thread of its own, refuses the file as on one thread.
void TestXopp::threadedImportRefusesABadPage()
{
    QTemporaryDir dir;
    QByteArray pages;
    for (int i = 0; i < 20; ++i) {
        pages += i == 13 ? page(layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 1 1)"))
                         : page(layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 10 10</stroke>)"));
    }
    const QString fileName = writeFile(dir, xournal(pages));
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        QInkDoc::ReadThreads::setPieceBytes(1);
        Document doc;
        XoppLosses losses;
        QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses));
        QCOMPARE(doc.pages.size(), size_t(1));
        QVERIFY(doc.pages.at(0).elements().empty());
    }
}

// A page tag inside a page's layer is passed over as on one thread, and the PDF pages after it
// lie under the pages they belong to.
void TestXopp::threadedImportSkipsAPageInsideAPage()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")), 3);
    QByteArray pages;
    for (int i = 0; i < 12; ++i) {
        if (i == 3) {
            pages += page(layer(R"(<page width="1" height="1"/><stroke tool="pen" color="#000000ff" width="1">0 0 10 10</stroke>)"));
        } else if (i >= 6) {
            pages += pdfPage(R"(<background type="pdf" domain="absolute" filename="lecture.pdf" pageno=")" + QByteArray::number(i % 3 + 1) + R"("/>)");
        } else {
            pages += page(layer(R"(<stroke tool="pen" color="#000000ff" width="1">0 0 10 10</stroke>)"));
        }
    }
    const QString fileName = writeFile(dir, xournal(pages));

    QInkDoc::ReadThreads::setEnabled(false);
    Document one;
    XoppLosses oneLosses;
    QVERIFY(QInkDoc::loadXopp(one, fileName, oneLosses));
    QInkDoc::ReadThreads::setEnabled(true);
    QInkDoc::ReadThreads::setPieceBytes(1);
    Document many;
    XoppLosses manyLosses;
    QVERIFY(QInkDoc::loadXopp(many, fileName, manyLosses));
    QCOMPARE(many.pages.size(), size_t(12));
    QCOMPARE(summaries(many), summaries(one));
    QCOMPARE(manyLosses, oneLosses);
    QCOMPARE(many.pages.at(11).pdfPage(), 2);
}

// The XML is read a few KB at a time: a stroke and a text far longer, of characters of several
// bytes, are read whole, by threads and by one. Strokes keep no room for points they do not have:
// a long document has millions.
void TestXopp::longPagesAreReadWholeAndHoldNoMoreThanTheyNeed()
{
    QTemporaryDir dir;
    constexpr int Points = 5000;
    const QString words = QStringLiteral("é漢😀x").repeated(5000);
    QByteArray widths = "2";
    QByteArray points;
    for (int i = 0; i < Points; ++i) {
        widths += i > 0 ? (i % 2 ? " 1" : " 2") : "";
        points += QByteArray::number(i % 500) + ' ' + QByteArray::number(i % 700) + ' ';
    }
    QByteArray pages;
    for (int i = 0; i < 4; ++i) {
        pages += page(layer("<stroke tool=\"pen\" color=\"#000000ff\" width=\"" + widths + "\">" + points.trimmed() + "</stroke>"
                            + "<text font=\"Sans\" size=\"12\" x=\"1\" y=\"1\" color=\"#000000ff\">" + words.toUtf8() + "</text>"));
    }
    const QString fileName = writeFile(dir, xournal(pages));
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        QInkDoc::ReadThreads::setPieceBytes(1);
        Document doc;
        XoppLosses losses;
        QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
        QCOMPARE(doc.pages.size(), size_t(4));
        for (const QInkDoc::Page &read : doc.pages) {
            QCOMPARE(read.elements().size(), size_t(2));
            const auto *stroke = dynamic_cast<const QInkDoc::Stroke *>(read.elements().at(0).get());
            const auto *text = dynamic_cast<const QInkDoc::Text *>(read.elements().at(1).get());
            QVERIFY(stroke && text);
            QCOMPARE(stroke->points.size(), Points);
            QCOMPARE(stroke->points.last(), QPointF((Points - 1) % 500, (Points - 1) % 700));
            QCOMPARE(stroke->pressures.size(), Points);
            QVERIFY2(stroke->points.capacity() <= Points + 8, qPrintable(QString::number(stroke->points.capacity())));
            QVERIFY2(stroke->pressures.capacity() <= Points + 8, qPrintable(QString::number(stroke->pressures.capacity())));
            QCOMPARE(text->m_text, words);
        }
    }
}

void TestXopp::importFindsThePdfWhereNamed()
{
    QTemporaryDir dir;
    const QString pdf = dir.filePath(QStringLiteral("papers/lecture.pdf"));
    const QByteArray data = writePdf(pdf);
    for (const QString &named : {QDir::toNativeSeparators(pdf), QStringLiteral("papers/lecture.pdf")}) {
        const QByteArray first = R"(<background type="pdf" domain="absolute" filename=")" + named.toUtf8() + R"(" pageno="2"/>)";
        const QString xopp = writeFile(dir, xournal(pdfPage(first) + pdfPage(R"(<background type="pdf" pageno="1"/>)") + page(layer({}))));
        Document doc;
        XoppLosses losses;
        QVERIFY(QInkDoc::loadXopp(doc, xopp, losses));
        QCOMPARE(losses, XoppLosses());
        QCOMPARE(doc.pages.size(), size_t(3));
        QVERIFY2(doc.pages[0].hasPdf(), qPrintable(named));
        QCOMPARE(doc.pages[0].pdfPage(), 1);
        QCOMPARE(doc.pages[1].pdfPage(), 0);
        QVERIFY(doc.pages[0].pdf() == doc.pages[1].pdf());
        QCOMPARE(doc.pages[0].pdf()->data, data);
        QVERIFY(!doc.pages[2].hasPdf());
    }
}

// Not where named, as when the files came from another computer: beside the .xopp.
void TestXopp::importFindsThePdfBeside()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    const QString xopp = writeFile(dir, xournal(pdfPage(R"(<background type="pdf" domain="absolute" filename="/home/someone/else/lecture.pdf" pageno="1"/>)")));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, xopp, losses));
    QCOMPARE(losses, XoppLosses());
    QVERIFY(doc.pages[0].hasPdf());
}

void TestXopp::importAsksBeforeTakingAPdfFromElsewhere_data()
{
    QTest::addColumn<QString>("named"); // HOME: the folder all is in
    QTest::addColumn<QString>("domain");
    QTest::newRow("by its whole path") << QStringLiteral("HOME/Documents/payroll.pdf") << QStringLiteral("absolute");
    QTest::newRow("out of the folder") << QStringLiteral("../Documents/payroll.pdf") << QStringLiteral("absolute");
    QTest::newRow("in and out of the folder") << QStringLiteral("HOME/Downloads/../Documents/payroll.pdf") << QStringLiteral("absolute");
    QTest::newRow("a folder of a like name") << QStringLiteral("HOME/Downloads2/payroll.pdf") << QStringLiteral("absolute");
    QTest::newRow("attached, out of a folder") << QStringLiteral("x/../../Documents/payroll.pdf") << QStringLiteral("attach");
#ifdef Q_OS_UNIX
    QTest::newRow("by a link") << QStringLiteral("link.pdf") << QStringLiteral("absolute");
#endif
}

// What a file from somebody else names may be any PDF of the user's, and all of it would go into
// what they save and send back: it is taken only if they say so, seeing which it is.
void TestXopp::importAsksBeforeTakingAPdfFromElsewhere()
{
    QFETCH(QString, named);
    QFETCH(QString, domain);
    QTemporaryDir home;
    for (const QString &folder : {QStringLiteral("Documents"), QStringLiteral("Downloads2"), QStringLiteral("Downloads/homework.xopp.x")}) {
        QVERIFY(QDir(home.path()).mkpath(folder));
    }
    const QString file =
        QFileInfo(home.filePath(named.contains(u"Downloads2") ? QStringLiteral("Downloads2/payroll.pdf") : QStringLiteral("Documents/payroll.pdf")))
            .absoluteFilePath();
    const QByteArray data = writePdf(file);
    const QString canonical = QFileInfo(file).canonicalFilePath();
#ifdef Q_OS_UNIX
    QVERIFY(QFile::link(file, home.filePath(QStringLiteral("Downloads/link.pdf"))));
#endif
    named.replace(QStringLiteral("HOME"), home.path());
    const QString xopp = home.filePath(QStringLiteral("Downloads/homework.xopp"));
    QFile out(xopp);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write(xournal(pdfPage("<background type=\"pdf\" domain=\"" + domain.toUtf8() + "\" filename=\"" + named.toUtf8() + "\" pageno=\"1\"/>")));
    out.close();

    const auto load = [&xopp](Document &doc, XoppLosses &losses, QInkDoc::LoadProgress *progress) {
        return QInkDoc::loadXopp(doc, xopp, losses, {}, progress);
    };
    for (const bool use : {false, true}) {
        QStringList asked;
        QInkDoc::LoadProgress progress;
        progress.askToUsePdf = [&asked, use](const QString &path) {
            asked << path;
            return use;
        };
        Document doc;
        XoppLosses losses;
        QVERIFY(load(doc, losses, &progress));
        QCOMPARE(asked, QStringList{canonical});
        QCOMPARE(doc.pages[0].hasPdf(), use);
        QCOMPARE(losses, use ? XoppLosses() : XoppLosses({XoppLoss::PdfNotTaken}));
    }
    // With nobody to ask it is not taken.
    Document doc;
    XoppLosses losses;
    QVERIFY(load(doc, losses, nullptr));
    QVERIFY(!doc.pages[0].hasPdf());
    // Not taken, the one of its name beside the .xopp is, which came with it.
    if (!named.endsWith(QStringLiteral("link.pdf"))) {
        QVERIFY(QFile::copy(file, home.filePath(QStringLiteral("Downloads/payroll.pdf"))));
        losses.clear();
        QVERIFY(load(doc, losses, nullptr));
        QVERIFY(doc.pages[0].hasPdf());
        QCOMPARE(losses, XoppLosses());
    }
}

// On Windows, only looking for a file on another computer sends that computer the user's login:
// the user is asked first, whether it is there or not.
void TestXopp::importDoesNotLookOnTheNetwork()
{
    for (const QByteArray &named : {QByteArray("//192.0.2.1/share/x.pdf"),
#ifdef Q_OS_WIN
                                    QByteArray("\\\\192.0.2.1\\share\\x.pdf")
#endif
         }) {
        QTemporaryDir dir;
        const QString xopp = writeFile(dir, xournal(pdfPage("<background type=\"pdf\" domain=\"absolute\" filename=\"" + named + "\" pageno=\"1\"/>")));
        QStringList asked;
        QInkDoc::LoadProgress progress;
        progress.askToUsePdf = [&asked](const QString &path) {
            asked << path;
            return false;
        };
        Document doc;
        XoppLosses losses;
        QVERIFY(QInkDoc::loadXopp(doc, xopp, losses, {}, &progress));
        QCOMPARE(asked, QStringList{QStringLiteral("//192.0.2.1/share/x.pdf")});
        QCOMPARE(losses, XoppLosses({XoppLoss::PdfNotTaken}));
    }
}

// Attached, as Xournal++ writes it: <file>.xopp.bg.pdf.
void TestXopp::importFindsAnAttachedPdf()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("note.xopp.bg.pdf")));
    const QString xopp = writeFile(dir, xournal(pdfPage(R"(<background type="pdf" domain="attach" filename="bg.pdf" pageno="2"/>)")));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, xopp, losses));
    QCOMPARE(losses, XoppLosses());
    QCOMPARE(doc.pages[0].pdfPage(), 1);
}

// No PDF found, or a page it does not have: blank pages, and the loss told.
void TestXopp::importWithoutThePdfIsBlank()
{
    QTemporaryDir dir;
    const QString xopp = writeFile(dir, xournal(pdfPage(R"(<background type="pdf" domain="absolute" filename="/nowhere/gone.pdf" pageno="1"/>)")));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, xopp, losses));
    QCOMPARE(losses, XoppLosses({XoppLoss::PdfBackground}));
    QVERIFY(!doc.pages[0].hasPdf());

    writePdf(dir.filePath(QStringLiteral("short.pdf")), 1);
    const QString beyond = writeFile(
        dir,
        xournal(pdfPage(R"(<background type="pdf" domain="absolute" filename="short.pdf" pageno="1"/>)") + pdfPage(R"(<background type="pdf" pageno="5"/>)")),
        true,
        QStringLiteral("beyond.xopp"));
    Document other;
    XoppLosses lost;
    QVERIFY(QInkDoc::loadXopp(other, beyond, lost));
    QCOMPARE(lost, XoppLosses({XoppLoss::PdfUnreadable})); // found, but without that page
    QVERIFY(other.pages[0].hasPdf());
    QVERIFY(!other.pages[1].hasPdf());

    // Found, but damaged.
    QVERIFY(PdfFixtures::write(dir.filePath(QStringLiteral("broken.pdf")), QByteArray("%PDF-1.7 not really")));
    const QString broken =
        writeFile(dir, xournal(pdfPage(R"(<background type="pdf" domain="absolute" filename="broken.pdf" pageno="1"/>)")), true, QStringLiteral("broken.xopp"));
    Document damaged;
    XoppLosses unread;
    QVERIFY(QInkDoc::loadXopp(damaged, broken, unread));
    QCOMPARE(unread, XoppLosses({XoppLoss::PdfUnreadable}));
    QVERIFY(!damaged.pages[0].hasPdf());
}

// Xournal++ reads the page number's leading digits: "2ll" is page 2.
void TestXopp::pagenoWithSuffixIsRead()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    const QString xopp = writeFile(dir, xournal(pdfPage(R"(<background type="pdf" domain="absolute" filename="lecture.pdf" pageno="2ll"/>)")));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, xopp, losses));
    QCOMPARE(doc.pages[0].pdfPage(), 1);
}

// A protected PDF asks for its password as Open does; cancelled, nothing is imported.
void TestXopp::importAsksThePdfsPassword()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("locked.pdf")), 1, "pa55");
    const QString xopp = writeFile(dir, xournal(pdfPage(R"(<background type="pdf" domain="absolute" filename="locked.pdf" pageno="1"/>)")));
    int asked = 0;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, xopp, losses, [&asked](const QString &name, bool) {
        ++asked;
        return name == QStringLiteral("locked.pdf") ? std::optional<QByteArray>("pa55") : std::nullopt;
    }));
    QCOMPARE(asked, 1);
    QVERIFY(doc.pages[0].hasPdf());

    Document cancelled;
    XoppLosses none;
    QVERIFY(!QInkDoc::loadXopp(cancelled, xopp, none, [](const QString &, bool) {
        return std::optional<QByteArray>();
    }));
    QCOMPARE(cancelled.pages.size(), size_t(1));
    QVERIFY(!cancelled.pages[0].hasPdf());
}

// The PDF goes beside the .xopp as Xournal++ attaches one, and comes back.
void TestXopp::exportWritesThePdfBeside()
{
    QTemporaryDir dir;
    const QByteArray data = writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    const QInkDoc::PdfRef pdf = openPdf(dir.filePath(QStringLiteral("lecture.pdf")));
    Document doc = documentOn({{pdf, 1}, {nullptr, 0}, {pdf, 0}});
    const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, xopp, losses));
    QCOMPARE(losses, XoppLosses());
    QFile beside(xopp + QStringLiteral(".bg.pdf"));
    QVERIFY(beside.open(QIODevice::ReadOnly));
    QCOMPARE(beside.readAll(), data);
    // As Xournal++ writes it: the attributes in its order, the file named on the first PDF page only.
    const QByteArray xml = decompressedFile(xopp);
    QVERIFY2(xml.contains(R"(<background type="pdf" domain="attach" filename="bg.pdf" pageno="2"/>)"), xml.constData());
    QVERIFY2(xml.contains(R"(<background type="pdf" pageno="1"/>)"), xml.constData());

    Document back;
    XoppLosses none;
    QVERIFY(QInkDoc::loadXopp(back, xopp, none));
    QCOMPARE(none, XoppLosses());
    QCOMPARE(back.pages.size(), size_t(3));
    QCOMPARE(back.pages[0].pdfPage(), 1);
    QVERIFY(!back.pages[1].hasPdf());
    QCOMPARE(back.pages[2].pdfPage(), 0);
    QCOMPARE(back.pages[0].pdf()->data, data);
}

// The .xopp not written: the PDF beside it is as it was before, or not there if it was not.
void TestXopp::failedExportLeavesThePdfBesideAsItWas()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    const QInkDoc::PdfRef pdf = openPdf(dir.filePath(QStringLiteral("lecture.pdf")));
    Document doc = documentOn({{pdf, 0}});
    const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("out.xopp"))); // a folder: refused before anything is written
    const QString beside = xopp + QStringLiteral(".bg.pdf");
    XoppLosses losses;
    QVERIFY(!QInkDoc::saveXopp(doc, xopp, losses));
    QVERIFY(!QFileInfo::exists(beside));

    QVERIFY(PdfFixtures::write(beside, QByteArray("the PDF exported before")));
    QVERIFY(!QInkDoc::saveXopp(doc, xopp, losses));
    QFile kept(beside);
    QVERIFY(kept.open(QIODevice::ReadOnly));
    QCOMPARE(kept.readAll(), QByteArray("the PDF exported before"));
}

// Cancelled once the PDF beside is written, before the .xopp is: neither is left, as Cancel promises.
void TestXopp::exportCancelledAfterThePdfBesideLeavesNoFile()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    const QInkDoc::PdfRef pdf = openPdf(dir.filePath(QStringLiteral("lecture.pdf")));
    Document doc = documentOn({{pdf, 0}});
    const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
    const QString beside = xopp + QStringLiteral(".bg.pdf");
    QInkDoc::LoadProgress progress;
    progress.onPercent = [&progress, &beside](int) {
        if (QFileInfo::exists(beside)) {
            progress.cancel();
        }
    };
    XoppLosses losses;
    QVERIFY(!QInkDoc::saveXopp(doc, xopp, losses, &progress));
    QVERIFY(!QFileInfo::exists(xopp));
    QVERIFY(!QFileInfo::exists(beside));

    QVERIFY(PdfFixtures::write(beside, QByteArray("the PDF exported before")));
    QInkDoc::LoadProgress again;
    bool written = false;
    again.onPercent = [&again, &beside, &written](int) {
        QFile file(beside);
        if (file.open(QIODevice::ReadOnly) && file.readAll() != QByteArray("the PDF exported before")) {
            written = true;
            again.cancel();
        }
    };
    QVERIFY(!QInkDoc::saveXopp(doc, xopp, losses, &again));
    QVERIFY(written);
    QFile kept(beside);
    QVERIFY(kept.open(QIODevice::ReadOnly));
    QCOMPARE(kept.readAll(), QByteArray("the PDF exported before"));
    QVERIFY(!QFileInfo::exists(xopp));
}

// A disk that fills up while the .xopp is written: the .xopp and the PDF beside it stay as they were.
void TestXopp::exportWithoutRoomLeavesTheFiles()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    Document doc = documentOn({{openPdf(dir.filePath(QStringLiteral("lecture.pdf"))), 0}});
    const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
    const QString beside = xopp + QStringLiteral(".bg.pdf");
    QVERIFY(PdfFixtures::write(xopp, QByteArray("the export before")));
    QVERIFY(PdfFixtures::write(beside, QByteArray("the PDF exported before")));
    XoppLosses losses;
    bool saved = true;
    {
        const FileSizeLimit limit(100);
        QVERIFY(limit.isSet());
        saved = QInkDoc::saveXopp(doc, xopp, losses);
    }
    QVERIFY(!saved);
    const auto contentOf = [](const QString &fileName) {
        QFile file(fileName);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("not readable");
    };
    QCOMPARE(contentOf(xopp), QByteArray("the export before"));
    QCOMPARE(contentOf(beside), QByteArray("the PDF exported before"));
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden).size(), 3);
#endif
}

// Nor does it go on through all the pages first.
void TestXopp::exportWithoutRoomStopsAtOnce()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QTemporaryDir dir;
    Document doc;
    doc.pages.clear();
    std::mt19937 random(1);
    for (int i = 0; i < 100; ++i) {
        QInkDoc::Page page;
        Stroke stroke;
        for (int point = 0; point < 2000; ++point) {
            stroke.points.append(QPointF(double(random() % 100'000) / 100, double(random() % 100'000) / 100));
            stroke.pressures.append(1.0);
        }
        page.appendElement(stroke.clone());
        doc.pages.push_back(std::move(page));
    }
    QInkDoc::LoadProgress progress;
    int highest = 0;
    progress.onPercent = [&highest](int percent) {
        highest = std::max(highest, percent);
    };
    XoppLosses losses;
    const FileSizeLimit limit(50'000);
    QVERIFY(limit.isSet());
    QVERIFY(!QInkDoc::saveXopp(doc, dir.filePath(QStringLiteral("out.xopp")), losses, &progress));
    QVERIFY2(highest < 50, qPrintable(QString::number(highest)));
#endif
}

// The .xopp is whole and its PDF written, and then the file cannot be replaced: the PDF there before
// is put back, or the new one taken away.
void TestXopp::exportThatCannotReplaceTheFilePutsThePdfBack()
{
    for (const QByteArray &before : {QByteArray(), QByteArray("the PDF exported before")}) {
        QTemporaryDir dir;
        writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
        Document doc = documentOn({{openPdf(dir.filePath(QStringLiteral("lecture.pdf"))), 0}});
        const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
        const QString beside = xopp + QStringLiteral(".bg.pdf");
        if (!before.isEmpty()) {
            QVERIFY(PdfFixtures::write(beside, before));
        }
        const auto contentOf = [](const QString &fileName) {
            QFile file(fileName);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QInkDoc::LoadProgress progress;
        bool blocked = false;
        progress.onPercent = [&](int) {
            if (!blocked && contentOf(beside) != before) {
                // A folder with something in it, which no file replaces.
                blocked = QDir().mkpath(xopp + QStringLiteral("/inside"));
            }
        };
        XoppLosses losses;
        QVERIFY(!QInkDoc::saveXopp(doc, xopp, losses, &progress));
        QVERIFY(blocked);
        QCOMPARE(QFileInfo::exists(beside), !before.isEmpty());
        QCOMPARE(contentOf(beside), before);
    }
}

// Xournal++ shows one PDF a document: pages of any other go out as pictures under their notes.
void TestXopp::secondPdfExportsAsPictures()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("a.pdf")));
    writePdf(dir.filePath(QStringLiteral("b.pdf")), 1);
    const QInkDoc::PdfRef first = openPdf(dir.filePath(QStringLiteral("a.pdf")));
    const QInkDoc::PdfRef second = openPdf(dir.filePath(QStringLiteral("b.pdf")));
    QVERIFY(first && second && first->entryName != second->entryName);
    Document doc = documentOn({{first, 0}, {second, 0}});
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(10, 10), QPointF(50, 50)});
    stroke.pressures = {1, 1};
    stroke.color = Qt::black;
    stroke.penWidth = 2;
    doc.pages.edit(1).appendElement(stroke.clone());
    const QString xopp = dir.filePath(QStringLiteral("out.xopp"));
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, xopp, losses));
    QCOMPARE(losses, XoppLosses({XoppLoss::PdfAsPicture}));

    Document back;
    XoppLosses none;
    QVERIFY(QInkDoc::loadXopp(back, xopp, none));
    QVERIFY(back.pages[0].hasPdf());
    QVERIFY(!back.pages[1].hasPdf());
    QCOMPARE(back.pages[1].elements().size(), size_t(2));
    // The picture first, under the notes, covering the page, the PDF's red square in it.
    const auto *picture = dynamic_cast<const QInkDoc::Image *>(back.pages[1].elements().front().get());
    QVERIFY(picture);
    QCOMPARE(picture->m_transform.mapRect(QRectF(picture->m_image.rect())), QRectF(0, 0, 200, 300));
    QVERIFY(picture->m_image.width() >= 400);
    const QPointF square = picture->m_transform.inverted().map(QPointF(40, 80));
    QCOMPARE(QColor(picture->m_image.pixel(square.toPoint())), QColor(Qt::red));
    QVERIFY(dynamic_cast<const Stroke *>(back.pages[1].elements().back().get()));
}

namespace SizeLimit = QInkDoc::SizeLimit;

void TestXopp::cleanup()
{
    SizeLimit::setMachineMemoryForTests(0);
    SizeLimit::setAskAboveForTests(0);
    QInkDoc::ReadThreads::setPieceBytes(0);
    QInkDoc::ReadThreads::setEnabled(true);
}

namespace
{

// A page of many strokes: XML of about a megabyte, many of gzip's chunks.
QByteArray manyStrokes()
{
    QByteArray strokes;
    for (int i = 0; i < 15000; ++i) {
        strokes += R"(<stroke tool="pen" color="#000000ff" width="1.41">)" + QByteArray::number(i % 500) + " 10 20 30 40 50</stroke>\n";
    }
    return xournal(page(layer(strokes)));
}

}

// Past the question's size an .xopp is asked about, and opens on a Yes: there is no fixed limit.
void TestXopp::largeXoppAsks()
{
    QTemporaryDir dir;
    const QString fileName = writeFile(dir, manyStrokes());
    SizeLimit::setAskAboveForTests(1000);
    QInkDoc::LoadProgress progress;
    int asked = 0;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        ++asked;
        return true;
    };
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
    QCOMPARE(asked, 1);
    QCOMPARE(doc.pages[0].elements().size(), size_t(15000));
}

// gzip lists no size to trust: the XML is counted while it is unpacked, and unpacking stops as
// soon as the count passes the stop, long before the end.
void TestXopp::tooLargeXoppStopsWhileUnpacking()
{
    QTemporaryDir dir;
    const QByteArray xml = manyStrokes();
    const QString fileName = writeFile(dir, xml);
    // Stops past a quarter of the XML.
    SizeLimit::setMachineMemoryForTests(2 * SizeLimit::XmlFactor * xml.size() / 4);
    QInkDoc::LoadProgress progress;
    bool asked = false;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        asked = true;
        return true;
    };
    Document doc;
    XoppLosses losses;
    QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
    QVERIFY(!asked);
    QVERIFY(progress.stoppedForSize);
    QVERIFY(progress.measured);
    QVERIFY(progress.measured->xml < xml.size() / 2);
}

void TestXopp::xoppPdfBackgroundCounts_data()
{
    QTest::addColumn<QByteArray>("background");
    QTest::newRow("as Xournal++ writes it") << QByteArray(R"(<background type="pdf" domain="attach" filename="bg.pdf" pageno="2"/>)");
    QTest::newRow("a reference in it") << QByteArray(R"(<background type="&#112;df" domain="attach" filename="bg.pdf" pageno="2"/>)");
    QTest::newRow("a > before it") << QByteArray(R"(<background name="a>b" type="pdf" domain="attach" filename="bg.pdf" pageno="2"/>)");
}

// The PDF an .xopp's pages lie on counts in its one estimate, before it is read, however the file
// spells it.
void TestXopp::xoppPdfBackgroundCounts()
{
    QFETCH(QByteArray, background);
    QTemporaryDir dir;
    const QByteArray pdf = writePdf(dir.filePath(QStringLiteral("note.xopp.bg.pdf")));
    const QByteArray xml = xournal(pdfPage(background));
    const QString fileName = writeFile(dir, xml);
    // The XML alone is within the stop; with its PDF it is past it.
    SizeLimit::setMachineMemoryForTests(2 * (SizeLimit::XmlFactor * xml.size() + pdf.size() / 2));
    QInkDoc::LoadProgress progress;
    Document doc;
    XoppLosses losses;
    QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
    QVERIFY(progress.stoppedForSize);
    QCOMPARE(progress.measured, std::optional<SizeLimit::Size>(SizeLimit::Size{xml.size(), pdf.size(), 0, SizeLimit::ObjectBytes}));
}

// An .xopp written without gzip counts at its file's size.
void TestXopp::largePlainXoppAsks()
{
    QTemporaryDir dir;
    const QByteArray xml = manyStrokes();
    const QString fileName = writeFile(dir, xml, false);
    SizeLimit::setAskAboveForTests(1000);
    QInkDoc::LoadProgress progress;
    std::optional<SizeLimit::Size> asked;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &size) {
        asked = size;
        return false;
    };
    Document doc;
    XoppLosses losses;
    QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
    // As soon as it is past the question's size, as a gzipped one.
    QVERIFY(asked);
    QVERIFY(asked->xml > 1000 && asked->xml <= xml.size());
    QCOMPARE(asked->other, qint64(0));
    QVERIFY(progress.cancelled());
}

// Asked to, export stops before writing an .xopp this machine would not import, measured as its
// import measures it; without being asked, it writes.
void TestXopp::exportStopsPastLimitWhenAsked()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.xopp"));
    Document document;
    document.pages.edit(0).appendElement(makeStroke(QPolygonF({QPointF(1, 2), QPointF(3, 4)}), {1.0, 1.0}, Qt::black, 1.41, {}).clone());
    SizeLimit::setMachineMemoryForTests(2);
    QInkDoc::LoadProgress progress;
    progress.stopIfTooLargeToOpen = true;
    XoppLosses losses;
    QVERIFY(!QInkDoc::saveXopp(document, fileName, losses, &progress));
    QVERIFY(progress.stoppedForSize);
    QVERIFY(progress.measured);
    QVERIFY(!QFile::exists(fileName));
    QVERIFY(QInkDoc::saveXopp(document, fileName, losses));
    QVERIFY(progress.measured->xml > 0);
    QVERIFY(progress.measured->xml <= decompressedFile(fileName).size()); // stopped as soon as it was past the limit
}

namespace
{

// The XML with its pictures lifted out, given in chunks of a size.
QByteArray lifted(const QByteArray &xml, QInkDoc::LiftedPictures &pictures, qsizetype chunk = 1 << 16)
{
    QInkDoc::PictureLifter lifter(pictures);
    for (qsizetype at = 0; at < xml.size(); at += chunk) {
        lifter.add(QByteArrayView(xml).sliced(at, std::min(chunk, xml.size() - at)));
    }
    return lifter.takeXml();
}

}

// A .xopp writes a picture again each time it is shown: taken out of the XML, it is there once.
void TestXopp::pictureLifterKeepsEachOnce()
{
    const QByteArray a = pngBase64(twoColorImage());
    const QByteArray b = QByteArray("another picture").toBase64();
    const QByteArray formula = R"(<teximage text="x>y" left="0" top="0" right="1" bottom="1">)";
    QInkDoc::LiftedPictures pictures("#");
    QInkDoc::PictureLifter lifter(pictures);
    const QByteArray xml = xournal(page(layer(imageOf(a) + imageOf(b) + formula + a + "</teximage>")));
    lifter.add(xml);
    QCOMPARE(pictures.bytes(), QByteArray::fromBase64(a).size() + 15);
    QCOMPARE(lifter.pictureBytes(), pictures.bytes());
    QCOMPARE(lifter.xmlBytes(), xml.size() - 2 * a.size() - b.size());
    QCOMPARE(lifter.takeXml(), xournal(page(layer(imageOf("#0") + imageOf("#1") + formula + "#0</teximage>"))));
    QCOMPARE(pictures.data(u"#0"), std::optional(QByteArray::fromBase64(a)));
    QCOMPARE(pictures.data(u"#1"), std::optional(QByteArray("another picture")));
    for (const QStringView none : {u"#2", u"#", u"#-1", u"# 1", u"1", u"", u"#99999999999999999999"}) {
        QVERIFY(!pictures.data(none));
    }
}

void TestXopp::pictureLifterTakesAnyChunks_data()
{
    QTest::addColumn<int>("chunk");
    for (const int chunk : {1, 2, 3, 7, 64, 65536}) {
        QTest::addRow("%d", chunk) << chunk;
    }
}

// Whatever the chunks, the same comes out: with line breaks in the text and without padding, too,
// decoded as Qt decodes it whole.
void TestXopp::pictureLifterTakesAnyChunks()
{
    QFETCH(int, chunk);
    const QByteArray a = pngBase64(twoColorImage());
    QByteArray broken = a;
    for (qsizetype at = 5; at < broken.size(); at += 11) {
        broken.insert(at, "\r\n");
    }
    const QList<QByteArray> texts{a, broken, "QUI", "QUJD\n", "QUI=QUI=", ""};
    QByteArray images;
    for (const QByteArray &text : texts) {
        images += imageOf(text) + "<image/><image left='>' />";
    }
    QInkDoc::LiftedPictures pictures("#");
    QCOMPARE(lifted(xournal(page(layer(images))), pictures, chunk), xournal(page(layer([] {
                 QByteArray expected;
                 for (const char *token : {"#0", "#0", "#1", "#2", "#3", ""}) {
                     expected += imageOf(token) + "<image/><image left='>' />";
                 }
                 return expected;
             }()))));
    QCOMPARE(pictures.data(u"#0"), std::optional(QByteArray::fromBase64(a)));
    QCOMPARE(pictures.data(u"#1"), std::optional(QByteArray::fromBase64("QUI")));
    QCOMPARE(pictures.data(u"#2"), std::optional(QByteArray::fromBase64("QUJD\n")));
    QCOMPARE(pictures.data(u"#3"), std::optional(QByteArray::fromBase64("QUI=QUI=")));
}

void TestXopp::pictureLifterPassesOn_data()
{
    QTest::addColumn<QByteArray>("xml");
    QTest::addColumn<QByteArray>("expected");
    const QByteArray picture = imageOf("QUJDRA==");
    const QByteArray token = imageOf("#0");
    const auto same = [](const char *name, const QByteArray &xml) {
        QTest::newRow(name) << xml << xml;
    };
    same("a comment before it", xournal("<!-- <image> -->" + picture));
    same("CDATA before it", xournal("<![CDATA[<image>]]>" + picture));
    same("an instruction before it", xournal("<?php ?>" + picture));
    same("other tags", xournal("<images>QUJD</images><imag>QUJD</imag><x:image>QUJD</x:image><image2>QUJD</image2>"));
    same("text in CDATA", xournal("<image><![CDATA[QUJDRA==]]></image>"));
    same("a reference in it", xournal("<image>QUJ&#68;RA</image>"));
    same("a tag in it", xournal("<image>QUJDR<b/>A</image>"));
    QTest::newRow("a comment after it") << xournal(picture + "<!-- -->" + picture) << xournal(token + "<!-- -->" + picture);
    QTest::newRow("a > in a value") << xournal("<image a='>\"/' b=\"<image>\">QUJDRA==</image>") << xournal("<image a='>\"/' b=\"<image>\">#0</image>");
    QTest::newRow("a line break in the tag") << xournal("<image\n left='0'>QUJDRA==</image >") << xournal("<image\n left='0'>#0</image >");
}

// What is no plain picture, or may not be one, stays in the XML for the reader, its letters as they
// were.
void TestXopp::pictureLifterPassesOn()
{
    QFETCH(QByteArray, xml);
    QFETCH(QByteArray, expected);
    for (const qsizetype chunk : {1, 5, 1 << 16}) {
        QInkDoc::LiftedPictures pictures("#");
        QCOMPARE(lifted(xml, pictures, chunk), expected);
    }
}

// Not base64: whatever its letters give is kept, as Qt decodes it, and is no picture later.
void TestXopp::pictureLifterBrokenBase64()
{
    QInkDoc::LiftedPictures pictures("#");
    QCOMPARE(lifted(xournal(imageOf("%% no base64 \xc3\xa4 !")), pictures), xournal(imageOf("#0")));
    QCOMPARE(pictures.data(u"#0"), std::optional(QByteArray::fromBase64("%% no base64 \xc3\xa4 !")));
}

// A file cut off inside a picture: what there is comes out, without an end, and no picture.
void TestXopp::pictureLifterEndsInsideAPicture()
{
    QInkDoc::LiftedPictures pictures("#");
    const QByteArray whole = xournal(imageOf("QUJDRA=="));
    const qsizetype text = whole.indexOf("QUJD");
    for (qsizetype end = text; end <= text + 9; ++end) {
        const QByteArray xml = lifted(whole.first(end), pictures);
        QVERIFY(whole.startsWith(xml));
        QCOMPARE(xml.size() >= text, true);
    }
    QCOMPARE(pictures.bytes(), 0);
}

namespace
{

// Pages each showing the same picture, in a box of its own.
QByteArray showings(const QByteArray &picture, int count)
{
    QByteArray pages;
    for (int i = 0; i < count; ++i) {
        pages += page(layer(R"(<image left="0" top="0" right="10" bottom=")" + QByteArray::number(i + 1) + R"(">)" + picture + "</image>"));
    }
    return xournal(pages);
}

// A picture that does not compress: random pixels.
QByteArray noisyPicture(int side)
{
    QImage image(side, side, QImage::Format_RGB32);
    std::mt19937 random(3);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            image.setPixel(x, y, QRgb(random() | 0xff000000));
        }
    }
    return pngBase64(image);
}

}

// All showings of a picture are one picture in memory, read on one thread or many.
void TestXopp::pictureShownOftenIsHeldOnce()
{
    QTemporaryDir dir;
    const QByteArray picture = noisyPicture(20);
    const QString fileName = writeFile(dir, showings(picture, 50));
    QInkDoc::ReadThreads::setPieceBytes(1);
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        QInkDoc::LoadProgress progress;
        Document doc;
        XoppLosses losses;
        QVERIFY(QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
        QVERIFY(losses.empty());
        QCOMPARE(doc.pages.size(), size_t(50));
        const auto *first = elementAt<QInkDoc::Image>(doc, 0, 0);
        QVERIFY(first && !first->m_image.isNull());
        for (size_t i = 0; i < doc.pages.size(); ++i) {
            const auto *image = elementAt<QInkDoc::Image>(doc, i, 0);
            QVERIFY(image);
            QCOMPARE(image->m_image.cacheKey(), first->m_image.cacheKey());
            QCOMPARE(image->entryName(), first->entryName());
            QCOMPARE(image->m_transform.mapRect(QRectF(image->m_image.rect())), QRectF(0, 0, 10, double(i + 1)));
        }
        QVERIFY(progress.measured);
        QCOMPARE(progress.measured->pixels, qint64(20 * 20 * 4));
        QCOMPARE(progress.measured->other, qint64(QByteArray::fromBase64(picture).size()));
        QCOMPARE(progress.measured->xml, qint64(showings({}, 50).size()));
    }
}

void TestXopp::removingOneShowingLeavesTheOthers()
{
    QTemporaryDir dir;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, showings(noisyPicture(20), 3)), losses));
    const QImage before = elementAt<QInkDoc::Image>(doc, 1, 0)->m_image.copy();
    doc.pages.erase(0);
    // And saved as a .qink, the two left are there again.
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(doc.saveQInk(saved));
    Document again;
    QVERIFY(again.loadQInk(saved));
    QCOMPARE(again.pages.size(), size_t(2));
    for (size_t i = 0; i < 2; ++i) {
        QCOMPARE(elementAt<QInkDoc::Image>(doc, i, 0)->m_image, before);
        QCOMPARE(elementAt<QInkDoc::Image>(again, i, 0)->m_image, before);
    }
}

// A document whose .xopp is large only for its repeated pictures opens: what counts is what it
// takes, not how often the file says it.
void TestXopp::repeatedPicturesDoNotStopTheImport()
{
    QTemporaryDir dir;
    const QByteArray xml = showings(noisyPicture(100), 60);
    QVERIFY(xml.size() > 2'000'000);
    SizeLimit::setMachineMemoryForTests(2 * xml.size()); // the stop: half of it, a seventh of 7 x the XML
    QInkDoc::LoadProgress progress;
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, writeFile(dir, xml), losses, {}, &progress));
    QVERIFY(!progress.stoppedForSize);
    QCOMPARE(doc.pages.size(), size_t(60));
}

// A picture's pixels count, and count once: enough room for one and a half lets it in.
void TestXopp::picturesPixelsAreCountedOnce()
{
    QTemporaryDir dir;
    QImage plain(1000, 1000, QImage::Format_RGB32);
    plain.fill(Qt::blue);
    const QString fileName = writeFile(dir, showings(pngBase64(plain), 5));
    QInkDoc::ReadThreads::setPieceBytes(1);
    for (const auto &[room, opens, threads] :
         {std::tuple(6'000'000, true, false), std::tuple(6'000'000, true, true), std::tuple(3'900'000, false, false), std::tuple(3'900'000, false, true)}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        SizeLimit::setMachineMemoryForTests(2 * room);
        QInkDoc::LoadProgress progress;
        Document doc;
        XoppLosses losses;
        QCOMPARE(QInkDoc::loadXopp(doc, fileName, losses, {}, &progress), opens);
        QCOMPARE(progress.stoppedForSize, !opens);
    }
}

// What export says a document will need is what importing it finds: each picture once, however often
// it is shown and whether it is kept meanwhile or not, a turned one drawn, and the PDF.
void TestXopp::exportMeasuresAsImportDoes()
{
    QTemporaryDir dir;
    writePdf(dir.filePath(QStringLiteral("lecture.pdf")));
    Document doc = documentOn({{openPdf(dir.filePath(QStringLiteral("lecture.pdf"))), 0}});
    QInkDoc::Image image(QPointF(0, 0));
    QVERIFY(image.loadFromData(QByteArray::fromBase64(noisyPicture(60))));
    QInkDoc::Image same(QPointF(0, 0)); // the same bytes, but not known to be: decoded by itself
    QVERIFY(same.loadFromData(QByteArray::fromBase64(noisyPicture(60))));
    QInkDoc::Image turned = image;
    turned.m_transform.rotate(30);
    for (int i = 0; i < 20; ++i) {
        QInkDoc::Page page;
        page.appendElement(image.clone());
        page.appendElement(turned.clone());
        doc.pages.push_back(std::move(page));
    }
    doc.pages.edit(0).appendElement(same.clone());
    // Of other depths, which a turned one's drawing does not have.
    for (const QImage::Format format : {QImage::Format_Grayscale8, QImage::Format_Mono, QImage::Format_RGB888, QImage::Format_RGBA64}) {
        QInkDoc::Image other(QPointF(0, 0));
        other.m_image = QImage(101, 50, format);
        other.m_image.fill(1);
        doc.pages.edit(1).appendElement(other.clone());
        other.m_transform.rotate(30);
        doc.pages.edit(1).appendElement(other.clone());
    }
    const QString fileName = dir.filePath(QStringLiteral("out.xopp"));
    QInkDoc::LoadProgress writing;
    XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, fileName, losses, &writing));
    QInkDoc::LoadProgress reading;
    Document back;
    QVERIFY(QInkDoc::loadXopp(back, fileName, losses, {}, &reading));
    QVERIFY(writing.measured && reading.measured);
    QCOMPARE(writing.measured->xml, reading.measured->xml);
    QCOMPARE(writing.measured->other, reading.measured->other);
    QCOMPARE(writing.measured->pixels, reading.measured->pixels);
    QCOMPARE(writing.measured->objects, reading.measured->objects);
}

// Each picture kept takes memory of its own, however few bytes it has: a file of nothing but tiny
// ones counts for that.
void TestXopp::tinyPicturesCountAsObjects()
{
    QTemporaryDir dir;
    QByteArray images;
    constexpr int Count = 5000;
    for (int i = 0; i < Count; ++i) {
        images += "<image>" + QByteArray::number(i).toBase64() + "</image>";
    }
    const QString fileName = writeFile(dir, xournal(images)); // on no page: nothing else counts them
    SizeLimit::setMachineMemoryForTests(2 * SizeLimit::ObjectBytes * Count / 2);
    QInkDoc::LoadProgress progress;
    Document doc;
    XoppLosses losses;
    QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
    QVERIFY(progress.stoppedForSize);
}

// Decoding pictures is most of the work of a file of photos, whose XML without them is small: it is
// cut into pieces for the threads as if they were in it.
void TestXopp::picturesAreReadOnThreads()
{
    constexpr qsizetype Piece = 4'000'000;
    QCOMPARE(QInkDoc::pieceBytesWithoutPictures(Piece, 50'000'000, 0), Piece);
    QCOMPARE(QInkDoc::pieceBytesWithoutPictures(Piece, 10'000, 39'990'000), qsizetype(1000)); // ten pieces of 4 MB
    QCOMPARE(QInkDoc::pieceBytesWithoutPictures(Piece, 100, 40'000'000'000), qsizetype(1));
    QCOMPARE(QInkDoc::pieceBytesWithoutPictures(1, 1000, 0), qsizetype(1));
    QCOMPARE(QInkDoc::pieceBytesWithoutPictures(Piece, 0, 0), Piece);
}

void TestXopp::tokensOfAFileAreNoPictures_data()
{
    QTest::addColumn<QByteArray>("image");
    QTest::newRow("a reference") << QByteArray("&#35;0</image>");
    QTest::newRow("CDATA") << QByteArray("<![CDATA[#0]]></image>");
    QTest::newRow("after a comment") << QByteArray("#0</image><!-- -->");
}

// A file cannot name one of its pictures as QInk does while it reads them.
void TestXopp::tokensOfAFileAreNoPictures()
{
    QFETCH(QByteArray, image);
    QTemporaryDir dir;
    const QByteArray box = R"(<image left="0" top="0" right="10" bottom="10">)";
    const QString fileName = writeFile(dir, xournal(page(layer(imageOf(pngBase64(twoColorImage())) + "<!-- -->" + box + image))));
    Document doc;
    XoppLosses losses;
    QVERIFY(QInkDoc::loadXopp(doc, fileName, losses));
    QCOMPARE(doc.pages[0].elements().size(), size_t(1));
    QCOMPARE(losses, XoppLosses({XoppLoss::ImageLeftOut}));
}

// A small file that unpacks to a gigabyte, of nothing or inside a picture, stops at the limit.
void TestXopp::endlessXoppStops()
{
    for (const char *start : {"<xournal>", "<xournal><page><layer><image>"}) {
        QBuffer packed;
        QVERIFY(packed.open(QIODevice::WriteOnly));
        QInkDoc::GzipDevice device(packed);
        device.write(start);
        const QByteArray block(1 << 20, QByteArrayView(start).endsWith("<image>") ? 'A' : ' ');
        for (int i = 0; i < 1024; ++i) {
            QCOMPARE(device.write(block), qint64(block.size()));
        }
        QVERIFY(device.finish());
        QTemporaryDir dir;
        const QString fileName = dir.filePath(QStringLiteral("endless.xopp"));
        QVERIFY(PdfFixtures::write(fileName, packed.data()));
        SizeLimit::setMachineMemoryForTests(qint64(1) << 26);
        QInkDoc::LoadProgress progress;
        Document doc;
        XoppLosses losses;
        QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses, {}, &progress));
        QVERIFY(progress.stoppedForSize);
        QVERIFY(progress.measured->unpacked() < (1 << 26));
    }
}

// A file cut off inside a picture's text is refused, gzipped or plain, and nothing changes.
void TestXopp::cutOffXoppIsRefused()
{
    QTemporaryDir dir;
    const QByteArray xml = showings(noisyPicture(40), 3);
    const QByteArray cut = xml.first(xml.size() * 2 / 3);
    const QByteArray packed = QInkDoc::gzipCompress(xml);
    for (const QByteArray &content : {cut, QInkDoc::gzipCompress(cut), packed.first(packed.size() / 2)}) {
        const QString fileName = dir.filePath(QStringLiteral("cut.xopp"));
        QVERIFY(PdfFixtures::write(fileName, content));
        Document doc;
        XoppLosses losses;
        QVERIFY(!QInkDoc::loadXopp(doc, fileName, losses));
        QCOMPARE(doc.pages.size(), size_t(1));
        QVERIFY(losses.empty());
    }
}

QTEST_MAIN(TestXopp)

#include "tst_xopp.moc"
