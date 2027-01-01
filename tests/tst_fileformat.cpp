// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the document file formats as they behave today: loading the sample
// documents, save/load round trips for .qink, and loading .xoj. They pin the current
// behavior so that later changes cannot silently break existing documents.

#include "core/editing/editor.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/numbertext.h"
#include "core/formats/pdfexport.h"
#include "core/formats/pdfexport_p.h"
#include "core/formats/pdfreader.h"
#include "core/formats/readthreads.h"
#include "core/formats/recovery.h"
#include "core/formats/safewrite.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xmlpieces.h"
#include "core/formats/xopp.h"
#include "core/geometry.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/pagebackground.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "failedwrites.h"
#include "pagesummary.h"
#include "pdffixtures.h"
#include "qinkfiledata.h"
#include "version.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLocale>
#include <QMimeData>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QThreadPool>
#include <QtEndian>

#include <poppler-qt6.h>
#include <qpdf/Buffer.hh>
#include <qpdf/Pl_Flate.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <zip.h>
#include <zlib.h>

#include <atomic>
#include <clocale>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <random>
#include <vector>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

using QInkDoc::Document;
using QInkDoc::Stroke;

namespace
{

QString dataFile(const QString &name)
{
    return QStringLiteral(QINK_TEST_DATA_DIR "/") + name;
}

const Stroke *strokeAt(Document &doc, size_t page, size_t element)
{
    return dynamic_cast<const Stroke *>(doc.pages.at(page).elements().at(element).get());
}

// The XML of a saved .qink: its container's document.xml, or, for an older file, the file unzipped.
QByteArray savedXml(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray content = file.readAll();
    if (QInkDoc::Container::isZip(content)) {
        const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(content);
        return reader ? reader->read(QStringLiteral("document.xml")).value_or(QByteArray()) : QByteArray();
    }
    return QInkDoc::gzipDecompress(content).value_or(QByteArray());
}

// The entries of a saved .qink's container, by name.
std::map<QString, QByteArray> savedEntries(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray content = file.readAll();
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t *source = zip_source_buffer_create(content.constData(), zip_uint64_t(content.size()), 0, &error);
    zip_t *zip = source ? zip_open_from_source(source, ZIP_RDONLY, &error) : nullptr;
    zip_error_fini(&error);
    std::map<QString, QByteArray> entries;
    if (!zip) {
        if (source) {
            zip_source_free(source);
        }
        return entries;
    }
    const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(content);
    for (zip_int64_t i = 0; i < zip_get_num_entries(zip, 0); ++i) {
        const QString name = QString::fromUtf8(zip_get_name(zip, zip_uint64_t(i), 0));
        entries[name] = reader->read(name).value_or(QByteArray());
    }
    zip_discard(zip);
    return entries;
}

bool writeFile(const QString &fileName, const QByteArray &content)
{
    QFile file(fileName);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

Stroke makeStroke(QPolygonF points, QVector<qreal> pressures, QColor color, qreal penWidth, QVector<qreal> pattern)
{
    Stroke stroke;
    stroke.points = points;
    stroke.pressures = pressures;
    stroke.color = color;
    stroke.penWidth = penWidth;
    stroke.pattern = pattern;
    return stroke;
}

struct PdfPage {
    QSizeF mediaBox;
    QByteArray content;
};

// Reads the pages of a PDF written by Qt's PDF engine. This is not a general PDF
// parser: it relies on Qt writing one uncompressed page dictionary per page, in
// page order, and one Flate-compressed content stream per page that starts by
// flipping the y axis ("1 0 0 -1 0 <height> cm").
QList<PdfPage> readQtPdfPages(const QString &fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray pdf = file.readAll();

    QList<PdfPage> pages;
    // As Qt writes it, or as qpdf does, with spaces inside the brackets.
    static const QRegularExpression mediaBox(QStringLiteral(R"(/MediaBox \[ ?0 0 ([0-9.]+) ([0-9.]+) ?\])"));
    for (const QRegularExpressionMatch &match : mediaBox.globalMatch(QString::fromLatin1(pdf))) {
        pages.append({QSizeF(match.captured(1).toDouble(), match.captured(2).toDouble()), {}});
    }

    static const QRegularExpression pageFlip(QStringLiteral(R"(^/GSa gs[^\n]*\n1 0 0 -1 0 [0-9.]+ cm\n)"));
    qsizetype contentIndex = 0;
    qsizetype pos = 0;
    while ((pos = pdf.indexOf("stream", pos)) >= 0) {
        const qsizetype start = pdf.indexOf('\n', pos) + 1;
        const qsizetype end = pdf.indexOf("endstream", start);
        if (start <= 0 || end < 0) {
            break;
        }
        const qsizetype dictionary = pdf.lastIndexOf("<<", pos);
        if (dictionary < 0 || !pdf.mid(dictionary, pos - dictionary).contains("/FlateDecode")) {
            pos = end + 9;
            continue;
        }
        // qUncompress expects zlib data behind a 4-byte big-endian size hint; it grows its buffer if the hint is too small.
        QByteArray zlibData("\x00\x01\x00\x00", 4);
        zlibData.append(pdf.mid(start, end - start));
        const QByteArray content = qUncompress(zlibData);
        if (pageFlip.match(QString::fromLatin1(content)).hasMatch() && contentIndex < pages.size()) {
            pages[contentIndex++].content = content;
        }
        pos = end + 9;
    }
    return pages;
}

// QCOMPARE returns from this helper only: callers check QTest::currentTestFailed().
void compareStrokes(const Stroke &actual, const Stroke &expected)
{
    QCOMPARE(actual.points, expected.points);
    QCOMPARE(actual.pressures, expected.pressures);
    QCOMPARE(actual.color, expected.color);
    QCOMPARE(actual.penWidth, expected.penWidth);
    QCOMPARE(actual.pattern, expected.pattern);
    QCOMPARE(actual.capStyle, expected.capStyle);
    QCOMPARE(actual.fill, expected.fill);
}

}

class TestFileFormat : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void qinkXmlRoundTrip();
    void strokeNumbersSeparatedByMoreSpacesRead();
    void pointWithoutPressuresStillOpens();
    void strokeNumbersOnLinesOfTheirOwnRead();
    void clipboardPageRoundTrip();
    void clipboardPagePictureIsCapped();
    void clipboardElementsRoundTrip();
    void clipboardElementsKeepTheirTurn();
    void loadSampleDocuments_data();
    void loadSampleDocuments();
    void qinkRoundTripPreservesSampleDocuments_data();
    void qinkRoundTripPreservesSampleDocuments();
    void qinkSaveIsStable();
    void qinkDocumentVersion_data();
    void qinkDocumentVersion();
    void newerVersionIsSeenHoweverItIsRead_data();
    void newerVersionIsSeenHoweverItIsRead();
    void styleIsReadAsItsPattern_data();
    void styleIsReadAsItsPattern();
    void qinkSaveWritesDocumentVersion();
    void qinkLoadScalesTextOfOlderVersions_data();
    void qinkLoadScalesTextOfOlderVersions();
    void qinkSaveWritesAppVersion();
    void qinkRoundTripPreservesAllElementTypes();
    void textIsKeptAsXmlCanHoldIt_data();
    void textIsKeptAsXmlCanHoldIt();
    void qinkKeepsFillAndLineEnds();
    void qinkKeepsBackgrounds_data();
    void qinkKeepsBackgrounds();
    void qinkWritesBackgroundsAsXournal();
    void qinkOlderFilesArePlain_data();
    void qinkOlderFilesArePlain();
    void qinkDamagedBackgroundsOpen_data();
    void qinkDamagedBackgroundsOpen();
    void xojLoadReadsStrokes();
    void loadFailsForMissingFile();
    void qinkReadReportsProgress();
    void qinkReadStops();
    void qinkWriteReportsProgress();
    void qinkWriteStops();
    void savingHoldsOnePageOfXml();
    void cancelledSaveLeavesNoFile();
    void saveIsCancelledBetweenPictures();
    void tooLargeSaveStopsAtOnce();
    void containerBuildReportsProgressAndStops();
    void archiveOfPiecesReadsBack();
    void archiveStopsWhenAPieceFails();
    void archivePassesAnExceptionOn();
    void archiveSaysAFailedWrite();
    void xojWithControlCharactersIsRead();
    void xojReadStops();
    void malformedFilesAreRefused_data();
    void malformedFilesAreRefused();
    void copyKeepsDocumentState();
    void picturesStayAsTheyWere_data();
    void picturesStayAsTheyWere();
    void picturesKeepTheirFileData();
    void failedSaveKeepsTheFile();
    void readThreadsGiveOnWhatIsThrown();
    void readThreadsStopOnCancel();
    void saveInPlace_data();
    void saveInPlace();
    void failedSaveInPlaceKeepsTheFile_data();
    void failedSaveInPlaceKeepsTheFile();
    void nothingIsWrittenInPlaceOverWhatIsNoFile();
    void safeFileReplacesOnlyOnCommit();
    void safeFileFullDiskLeavesTheFile();
    void safeFileInPlaceWhereNoneCanBeMade();
    void safeFileInPlaceFullDiskKeepsTheFile();
    void safeFileHeldOpenLeavesTheFile();
    void failedExportInPlaceKeepsTheFile();
    void saveReplacesTheFileInOneStep();
    void exportPdfWritesEveryPage();
    void pdfStrokesKeepTheirSegments();
    void exportedNotesAreCompressedOnce();
    void exportedPdfPagesLookTheSame();
    void pdfExportOnThreadsMatchesOneThread();
    void pdfExportCancelsWithoutAFile();
    void pdfExportReportsProgress();
    void pdfExportFailureLeavesNoFile();
    void exportWhoseLastWriteFailsSaysSo();
    void exportedPicturesAreStoredOnce();
    void pdfExportWithoutThreadsIsOnePiece();
    void pdfExportIsCompleteAtItsEnd();
    void cancelledExportLeavesTheFileAsItWas();
    void textSharedByManyPagesExportsOnThreads();
    void exportPdfDrawsBackgrounds();
    void gzipRoundTrip();
    void gzipKeepsEmptyDataEmpty();
    void gzipRejectsInvalidData();
    void gzipStopsAtTheSizeLimit();
    void gzipDeviceWritesTheBytesItAlwaysDid_data();
    void gzipDeviceWritesTheBytesItAlwaysDid();
    void gzipDeviceSaysAFailedWrite();
    void gzipDeviceTakesMoreThan4GiB();
    void gunzipFileUnpacksInChunks();
    void gunzipFileRefusesDamagedFiles();
    void containerRoundTrip();
    void containerLayout();
    void containerDeflatesAtNormalLevel();
    void piecesStartAtPages();
    void piecesIgnoreLookalikes();
    void piecesRefuseCommentsAndCdata();
    void piecesRefuseNestedPages();
    void piecesGroupSmallPages();
    void threadedReadIsOneThreadsRead();
    void threadedReadRefusesABadPage();
    void threadedReadAsksThePasswordOnce();
    void threadedReadCancels();
    void threadedReadOpensCommentedFiles();
    void threadedReadKeepsNamespaces();
    void numberTextIsQtsText();
    void strokeXmlIsWrittenAsBefore();
    void numberTextIgnoresTheSystemLanguage();
    void numberTextIgnoresTheCLibrarysLanguage();
    void containerIsZip();
    void readerRefusesNonZip_data();
    void readerRefusesNonZip();
    void readerRefusesTooManyEntries();
    void listedSizeSplitsXmlAndOther();
    void entryPastItsListedSizeIsRefused();
    void pastedPictureKeepsItsName();
    void pastedPictureSavedTwiceKeepsItsEntry();
    void photoKeepsItsBytesAndName();
    void emptyPictureHasNoName();
    void qinkSavesAContainer();
    void picturesAreEntries();
    void damagedContainersAreRefused_data();
    void damagedContainersAreRefused();
    void rezippedContainerOpens();
    void sameEntryNamedTwiceIsReadOnce();
    void emptyPictureIsLeftOut();
    void clipboardKeepsPicturesInline();
    void fileDataMatchesSavedFile();
    void setFileNameSetsPathAndName();
    void pdfPagesRoundTrip();
    void severalPdfsRoundTrip();
    void missingPdfEntryFails();
    void pdfPageOutOfRangeFails();
    void damagedPdfEntryFails();
    void besidePdfMustMatchItsName();
    void exportKeepsThePdfsText();
    void exportPutsNotesWhereWritten();
    void exportKeepsPageSizesAndOrder();
    void exportKeepsAnnotations();
    void exportOfAProtectedPdfIsProtected();
    void exportOverTheOriginalPdf();
    void failedExportReturnsAnError();
    void passwordAskedOncePerPdf();
    void passwordPromptNamesThePage();
    void pasteReusesAnOpenPdfWithoutReadingIt();
    void unusedPdfIsNotSaved();
    void copiedPagePictureShowsThePdf();
    void copiedPagePictureShowsTheNotes();

    // Very large documents (SizeLimit).
    void cleanup();
    void estimateIsSevenTimesXmlPlusOther();
    void verdictOpenAskStop();
    void stopBeforeAsk();
    void machineMemoryIsReal();
    void gateAsksOnce();
    void gateNoCallbackRefusesAsk();
    void gateStopSetsStoppedForSize();
    void smallQinkOpensWithoutAsking();
    void largeQinkAsksAndOpensOnYes();
    void largeQinkNotOpenedOnNo();
    void largeQinkNoCallbackNotOpened();
    void tooLargeQinkStopsWithoutAsking();
    void besidePdfsCount();
    void largeOldGzipQinkAsks();
    void largePlainXmlQinkAsks();
    void fileTooLargeStopsBeforeReading();
};

void TestFileFormat::loadSampleDocuments_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("pageCount");
    QTest::addColumn<int>("strokeCount");

    QTest::newRow("MrWriter.moj") << QStringLiteral("MrWriter.moj") << 1 << 8;
    QTest::newRow("pen_button_menu.moj") << QStringLiteral("pen_button_menu.moj") << 1 << 112;
}

void TestFileFormat::loadSampleDocuments()
{
    QFETCH(QString, file);
    QFETCH(int, pageCount);
    QFETCH(int, strokeCount);

    Document doc;
    QVERIFY(doc.loadQInk(dataFile(file)));
    QVERIFY(!doc.isFromNewerVersion());

    QCOMPARE(doc.pages.size(), size_t(pageCount));
    QCOMPARE(doc.pages.at(0).width(), 595.0);
    QCOMPARE(doc.pages.at(0).height(), 842.0);
    QCOMPARE(doc.pages.at(0).backgroundColor(), QColor(Qt::white));

    const auto elements = doc.pages.at(0).elements();
    QCOMPARE(elements.size(), size_t(strokeCount));
    for (const auto &element : elements) {
        auto stroke = dynamic_cast<const Stroke *>(element.get());
        QVERIFY(stroke);
        QVERIFY(!stroke->points.isEmpty());
        QCOMPARE(stroke->pressures.size(), stroke->points.size());
    }
}

void TestFileFormat::qinkRoundTripPreservesSampleDocuments_data()
{
    loadSampleDocuments_data();
}

void TestFileFormat::qinkRoundTripPreservesSampleDocuments()
{
    QFETCH(QString, file);

    Document original;
    QVERIFY(original.loadQInk(dataFile(file)));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("saved.moj"));
    QVERIFY(original.saveQInk(saved));

    Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));

    QCOMPARE(reloaded.pages.size(), original.pages.size());
    for (size_t p = 0; p < original.pages.size(); ++p) {
        QCOMPARE(reloaded.pages.at(p).width(), original.pages.at(p).width());
        QCOMPARE(reloaded.pages.at(p).height(), original.pages.at(p).height());
        QCOMPARE(reloaded.pages.at(p).backgroundColor(), original.pages.at(p).backgroundColor());
        QCOMPARE(reloaded.pages.at(p).elements().size(), original.pages.at(p).elements().size());
        for (size_t e = 0; e < original.pages.at(p).elements().size(); ++e) {
            const Stroke *expected = strokeAt(original, p, e);
            const Stroke *actual = strokeAt(reloaded, p, e);
            QVERIFY(expected);
            QVERIFY(actual);
            compareStrokes(*actual, *expected);
            if (QTest::currentTestFailed()) {
                return;
            }
        }
    }

    QCOMPARE(reloaded.docName(), QStringLiteral("saved"));
    QCOMPARE(reloaded.path(), dir.path());
}

void TestFileFormat::qinkSaveIsStable()
{
    // Saving a reloaded document must produce byte-identical XML.
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString first = dir.filePath(QStringLiteral("first.moj"));
    const QString second = dir.filePath(QStringLiteral("second.moj"));
    QVERIFY(doc.saveQInk(first));

    Document reloaded;
    QVERIFY(reloaded.loadQInk(first));
    QVERIFY(reloaded.saveQInk(second));

    const QByteArray firstXml = savedXml(first);
    QVERIFY(!firstXml.isEmpty());
    QCOMPARE(savedXml(second), firstXml);
}

void TestFileFormat::qinkDocumentVersion_data()
{
    QTest::addColumn<QString>("root");
    QTest::addColumn<QString>("attribute");
    QTest::addColumn<bool>("newer");

    // Upstream MrWriter wrote docversion 1 in 2015 and 0 from 2016 on, for the same format. QInk
    // wrote 2, with the root element named QInk instead of MrWriter, then 3, with text sizes in
    // page points, then 4, with fills and line ends, 5, with Xournal++'s papers, 6, a ZIP container,
    // 7, with PDF pages, and writes 8, with fonts in attributes; it reads them all.
    const QString mrWriter = QStringLiteral("MrWriter");
    const QString qink = QStringLiteral("QInk");
    QTest::newRow("MrWriter, no docversion") << mrWriter << QString() << false;
    QTest::newRow("MrWriter, docversion 0, 2016 on") << mrWriter << QStringLiteral(" docversion=\"0\"") << false;
    QTest::newRow("MrWriter, docversion 1, 2015 on") << mrWriter << QStringLiteral(" docversion=\"1\"") << false;
    QTest::newRow("QInk, docversion 2, renamed") << qink << QStringLiteral(" docversion=\"2\"") << false;
    QTest::newRow("QInk, docversion 3, text in points") << qink << QStringLiteral(" docversion=\"3\"") << false;
    QTest::newRow("QInk, docversion 4, fills") << qink << QStringLiteral(" docversion=\"4\"") << false;
    QTest::newRow("QInk, docversion 5, papers") << qink << QStringLiteral(" docversion=\"5\"") << false;
    QTest::newRow("QInk, docversion 6, container") << qink << QStringLiteral(" docversion=\"6\"") << false;
    QTest::newRow("QInk, docversion 7, PDF pages") << qink << QStringLiteral(" docversion=\"7\"") << false;
    QTest::newRow("QInk, docversion 8, fonts") << qink << QStringLiteral(" docversion=\"8\"") << false;
    QTest::newRow("QInk, docversion 9, now") << qink << QStringLiteral(" docversion=\"9\"") << false;
    QTest::newRow("QInk, docversion 10, newer") << qink << QStringLiteral(" docversion=\"10\"") << true;
    QTest::newRow("MrWriter, docversion 10, newer") << mrWriter << QStringLiteral(" docversion=\"10\"") << true;
}

void TestFileFormat::qinkDocumentVersion()
{
    QFETCH(QString, root);
    QFETCH(QString, attribute);
    QFETCH(bool, newer);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("version.moj"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                              "<%1 version=\"9.9.9\"%2>\n"
                              "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>"
                              "<layer/></page>\n"
                              "</%1>\n")
                   .arg(root, attribute)
                   .toUtf8());
    file.close();

    // A document that loaded a newer file before must not keep the flag.
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    QVERIFY(doc.loadQInk(fileName));
    QCOMPARE(doc.isFromNewerVersion(), newer);
    QCOMPARE(doc.pages.size(), size_t(1)); // a newer file still loads what this version knows
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    QVERIFY(!doc.isFromNewerVersion());
}

void TestFileFormat::newerVersionIsSeenHoweverItIsRead_data()
{
    QTest::addColumn<int>("docVersion");
    QTest::addColumn<bool>("threads");
    QTest::addColumn<bool>("newer");
    QTest::newRow("this version, one thread") << DOC_VERSION << false << false;
    QTest::newRow("this version, threads") << DOC_VERSION << true << false;
    QTest::newRow("a newer version, one thread") << DOC_VERSION + 1 << false << true;
    QTest::newRow("a newer version, threads") << DOC_VERSION + 1 << true << true;
}

// A document of a newer version is known as one whichever way its pages are read.
void TestFileFormat::newerVersionIsSeenHoweverItIsRead()
{
    QFETCH(int, docVersion);
    QFETCH(bool, threads);
    QFETCH(bool, newer);
    QByteArray xml = "<QInk docversion=\"" + QByteArray::number(docVersion) + "\">\n";
    for (int i = 0; i < 40; ++i) {
        xml +=
            "<page width=\"200\" height=\"300\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer>"
            "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">0 0 10 10</stroke></layer></page>\n";
    }
    xml += "</QInk>\n";
    QInkDoc::ReadThreads::setEnabled(threads);
    QInkDoc::ReadThreads::setPieceBytes(1); // a piece a page
    Document doc;
    QVERIFY(doc.fromQInkXml(xml));
    QCOMPARE(doc.pages.size(), size_t(40));
    QCOMPARE(doc.isFromNewerVersion(), newer);
}

void TestFileFormat::styleIsReadAsItsPattern_data()
{
    QTest::addColumn<QByteArray>("style");
    QTest::addColumn<QVector<qreal>>("pattern");
    QTest::newRow("solid") << QByteArray("solid") << QInkDoc::solidLinePattern;
    QTest::newRow("dash") << QByteArray("dash") << QInkDoc::dashLinePattern;
    QTest::newRow("dashdot") << QByteArray("dashdot") << QInkDoc::dashDotLinePattern;
    QTest::newRow("dot") << QByteArray("dot") << QInkDoc::dotLinePattern;
}

// The line pattern a file names is the one its stroke gets. The XML is written out here: read back
// from QInk's own writer, a mistake made in both would not show.
void TestFileFormat::styleIsReadAsItsPattern()
{
    QFETCH(QByteArray, style);
    QFETCH(QVector<qreal>, pattern);
    const QByteArray xml = "<QInk docversion=\"7\"><page width=\"200\" height=\"300\"><layer><stroke tool=\"pen\" color=\"#000000ff\" style=\"" + style
        + "\" width=\"1\" pressures=\"1 1\">0 0 10 10</stroke></layer></page></QInk>";
    Document doc;
    QVERIFY(doc.fromQInkXml(xml));
    QCOMPARE(doc.pages.size(), size_t(1));
    QCOMPARE(doc.pages[0].elements().size(), size_t(1));
    const auto *stroke = dynamic_cast<const Stroke *>(doc.pages[0].elements()[0].get());
    QVERIFY(stroke);
    QCOMPARE(stroke->pattern, pattern);
}

void TestFileFormat::qinkSaveWritesDocumentVersion()
{
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("pen_button_menu.moj"))));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("saved.moj"));
    QVERIFY(doc.saveQInk(saved));

    const QByteArray xml = savedXml(saved);
    QVERIFY(xml.contains("<QInk version="));
    QVERIFY(xml.contains("docversion=\"9\" readversion=\"8\""));
    QVERIFY(xml.contains("</QInk>"));
    QVERIFY(!xml.contains("MrWriter"));
    Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));
    QVERIFY(!reloaded.isFromNewerVersion());
}

void TestFileFormat::qinkLoadScalesTextOfOlderVersions_data()
{
    QTest::addColumn<QString>("root");
    QTest::addColumn<QString>("attribute");
    QTest::addColumn<qreal>("pointSize");

    // Before docversion 3, a text of 12 points was drawn on screens of 96 DPI (Linux and Windows)
    // 16 page units high, as a font of 12 points is 16 pixels there. Opened now, it keeps that
    // size: its point size becomes 16.
    const QString mrWriter = QStringLiteral("MrWriter");
    const QString qink = QStringLiteral("QInk");
    QTest::newRow("MrWriter, no docversion") << mrWriter << QString() << 16.0;
    QTest::newRow("MrWriter, docversion 0") << mrWriter << QStringLiteral(" docversion=\"0\"") << 16.0;
    QTest::newRow("MrWriter, docversion 1") << mrWriter << QStringLiteral(" docversion=\"1\"") << 16.0;
    QTest::newRow("QInk, docversion 2") << qink << QStringLiteral(" docversion=\"2\"") << 16.0;
    QTest::newRow("QInk, docversion 3") << qink << QStringLiteral(" docversion=\"3\"") << 12.0;
}

void TestFileFormat::qinkLoadScalesTextOfOlderVersions()
{
    QFETCH(QString, root);
    QFETCH(QString, attribute);
    QFETCH(qreal, pointSize);

    QFont font(QStringLiteral("Sans Serif"));
    font.setPointSizeF(12);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("text.qink"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                              "<%1 version=\"0.0.9\"%2>\n"
                              "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>"
                              "<layer><text matrix=\"%3\" color=\"#000000ff\" font=\"%4\">Hello</text></layer></page>\n"
                              "</%1>\n")
                   .arg(root, attribute, QInk::transformToString(QTransform::fromTranslate(100, 200)), font.toString())
                   .toUtf8());
    file.close();

    Document doc;
    QVERIFY(doc.loadQInk(fileName));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
    const auto text = dynamic_cast<const QInkDoc::Text *>(doc.pages.at(0).elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("Hello"));
    QCOMPARE(text->m_font.pointSizeF(), pointSize);
    QCOMPARE(text->m_font.family(), font.family());
}

void TestFileFormat::qinkSaveWritesAppVersion()
{
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("saved.moj"));
    QVERIFY(doc.saveQInk(saved));

    // The QInk version that saved the file, as major.minor.patch.
    const QString expected = QStringLiteral("version=\"%1.%2.%3\"").arg(MAJOR_VERSION).arg(MINOR_VERSION).arg(PATCH_VERSION);
    QVERIFY2(savedXml(saved).contains(expected.toUtf8()), qPrintable(expected));
}

void TestFileFormat::qinkRoundTripPreservesAllElementTypes()
{
    Document doc;
    QInkDoc::Page &page = doc.pages.edit(0);
    page.setWidth(600.0);
    page.setHeight(400.0);
    page.setBackgroundColor(QColor(255, 255, 0));

    Stroke dashed = makeStroke(QPolygonF({QPointF(10.5, 20.25), QPointF(30, 40), QPointF(50.125, 45)}),
                               {0.5, 0.75, 1.0},
                               QColor(255, 0, 0),
                               1.41,
                               QInkDoc::dashLinePattern);
    page.appendElement(dashed.clone());

    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello <MrWriter> & \"friends\"");
    text.m_color = QColor(0, 0, 255);
    text.m_font = QFont(QStringLiteral("Sans Serif"), 14);
    text.m_transform = QTransform::fromTranslate(100, 200);
    page.appendElement(text.clone());

    // An image with transparency is stored as PNG, which is lossless.
    QInkDoc::Image image(QPointF(5, 6));
    image.m_image = QImage(4, 3, QImage::Format_ARGB32);
    image.m_image.fill(QColor(10, 20, 30, 128));
    image.m_image.setPixelColor(1, 2, QColor(200, 100, 50, 255));
    page.appendElement(image.clone());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("elements.moj"));
    QVERIFY(doc.saveQInk(saved));

    Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));
    QCOMPARE(reloaded.pages.size(), size_t(1));
    const QInkDoc::Page &reloadedPage = reloaded.pages.at(0);
    QCOMPARE(reloadedPage.width(), 600.0);
    QCOMPARE(reloadedPage.height(), 400.0);
    QCOMPARE(reloadedPage.backgroundColor(), QColor(255, 255, 0));
    QCOMPARE(reloaded.pages.at(0).elements().size(), size_t(3));

    const Stroke *stroke = strokeAt(reloaded, 0, 0);
    QVERIFY(stroke);
    compareStrokes(*stroke, dashed);

    auto reloadedText = dynamic_cast<const QInkDoc::Text *>(reloaded.pages.at(0).elements().at(1).get());
    QVERIFY(reloadedText);
    QCOMPARE(reloadedText->m_text, text.m_text);
    QCOMPARE(reloadedText->m_color, text.m_color);
    QCOMPARE(reloadedText->m_font, text.m_font);
    QCOMPARE(reloadedText->m_transform, text.m_transform);

    auto reloadedImage = dynamic_cast<const QInkDoc::Image *>(reloaded.pages.at(0).elements().at(2).get());
    QVERIFY(reloadedImage);
    QCOMPARE(reloadedImage->m_transform, image.m_transform);
    QCOMPARE(reloadedImage->m_image.convertToFormat(QImage::Format_ARGB32), image.m_image);
}

void TestFileFormat::qinkKeepsFillAndLineEnds()
{
    // Strokes from Xournal++ can be filled and end flat or square. A stroke of round ends and no
    // fill, as every stroke drawn in QInk, is written as before: without either attribute.
    Document doc;
    QInkDoc::Page &page = doc.pages.edit(0);
    Stroke filled = makeStroke(QPolygonF({QPointF(10, 10), QPointF(60, 10), QPointF(60, 60), QPointF(10, 10)}),
                               {1.0, 1.0, 1.0, 1.0},
                               QColor(0, 0, 255),
                               2.0,
                               QInkDoc::solidLinePattern);
    filled.fill = 128;
    filled.capStyle = Qt::FlatCap;
    Stroke square = makeStroke(QPolygonF({QPointF(100, 10), QPointF(150, 10)}), {1.0, 1.0}, QColor(0, 128, 0), 4.0, QInkDoc::solidLinePattern);
    square.capStyle = Qt::SquareCap;
    Stroke plain = makeStroke(QPolygonF({QPointF(100, 50), QPointF(150, 50)}), {1.0, 1.0}, QColor(0, 0, 0), 1.0, QInkDoc::solidLinePattern);
    page.appendElement(filled.clone());
    page.appendElement(square.clone());
    page.appendElement(plain.clone());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("ends.qink"));
    QVERIFY(doc.saveQInk(saved));

    const QByteArray xml = savedXml(saved);
    QCOMPARE(xml.count("capStyle=\"butt\""), 1);
    QCOMPARE(xml.count("capStyle=\"square\""), 1);
    QCOMPARE(xml.count("capStyle="), 2);
    QCOMPARE(xml.count("fill=\"128\""), 1);
    QCOMPARE(xml.count("fill="), 1);

    Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));
    QCOMPARE(reloaded.pages.at(0).elements().size(), size_t(3));
    const Stroke *stroke = strokeAt(reloaded, 0, 0);
    QVERIFY(stroke);
    compareStrokes(*stroke, filled);
    if (QTest::currentTestFailed()) {
        return;
    }
    stroke = strokeAt(reloaded, 0, 1);
    QVERIFY(stroke);
    compareStrokes(*stroke, square);
    if (QTest::currentTestFailed()) {
        return;
    }
    stroke = strokeAt(reloaded, 0, 2);
    QVERIFY(stroke);
    QCOMPARE(stroke->capStyle, Qt::RoundCap);
    QCOMPARE(stroke->fill, -1);
}

void TestFileFormat::xojLoadReadsStrokes()
{
    // data/strokes.xoj is a page with one stroke, as QInk's Xournal export wrote it: .xoj stores
    // one width per segment. QInk turns those back into pressures assuming the first pressure
    // is 1.0, so these pressures come back exactly. Xournal has no line patterns: every stroke
    // comes in solid.
    Document doc;
    QVERIFY(doc.loadXOJ(dataFile(QStringLiteral("strokes.xoj"))));
    QCOMPARE(doc.pages.size(), size_t(1));
    QCOMPARE(doc.pages.at(0).width(), 595.0);
    QCOMPARE(doc.pages.at(0).height(), 842.0);
    QCOMPARE(doc.pages.at(0).backgroundColor(), QColor(200, 220, 255));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));

    const Stroke *actual = strokeAt(doc, 0, 0);
    QVERIFY(actual);
    QCOMPARE(actual->points, QPolygonF({QPointF(1, 2), QPointF(3.5, 4.25), QPointF(10, 12), QPointF(20, 5)}));
    QCOMPARE(actual->color, QColor(0, 128, 0));
    QCOMPARE(actual->penWidth, 2.26);
    QCOMPARE(actual->pattern, QInkDoc::solidLinePattern);
    const QVector<qreal> pressures = {1.0, 0.8, 0.6, 0.9};
    QCOMPARE(actual->pressures.size(), pressures.size());
    for (qsizetype i = 0; i < pressures.size(); ++i) {
        QVERIFY2(qAbs(actual->pressures.at(i) - pressures.at(i)) < 1e-5,
                 qPrintable(QStringLiteral("pressure %1: %2 != %3").arg(i).arg(actual->pressures.at(i)).arg(pressures.at(i))));
    }
}

namespace
{

// A .qink of 50 pages, each with a few strokes, saved in folder.
QString fiftyPages(const QTemporaryDir &folder)
{
    Document doc;
    doc.pages.clear();
    for (int i = 0; i < 50; ++i) {
        QInkDoc::Page page;
        for (int j = 0; j < 20; ++j) {
            Stroke stroke;
            stroke.penWidth = 1.41;
            stroke.points = QPolygonF({QPointF(10 + j, 10), QPointF(100, 50 + j), QPointF(200, 80)});
            stroke.pressures = {1.0, 0.8, 0.6};
            page.appendElement(stroke.clone());
        }
        doc.pages.push_back(std::move(page));
    }
    const QString file = folder.filePath(QStringLiteral("fifty.qink"));
    return doc.saveQInk(file) ? file : QString();
}

}

void TestFileFormat::qinkReadReportsProgress()
{
    QTemporaryDir folder;
    const QString file = fiftyPages(folder);
    QVERIFY(!file.isEmpty());
    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&percents](int percent) {
        percents.append(percent);
    };
    Document doc;
    QVERIFY(doc.loadQInk(file, {}, &progress));
    QVERIFY2(percents.size() >= 10, qPrintable(QString::number(percents.size())));
    for (qsizetype i = 1; i < percents.size(); ++i) {
        QVERIFY(percents.at(i) > percents.at(i - 1));
    }
    QCOMPARE(percents.last(), 100);
}

// Cancelled while reading, a file is not read, and the document stays as it was.
void TestFileFormat::qinkReadStops()
{
    QTemporaryDir folder;
    const QString file = fiftyPages(folder);
    QVERIFY(!file.isEmpty());
    QInkDoc::LoadProgress progress;
    progress.onPercent = [&progress](int percent) {
        if (percent >= 30) {
            progress.cancel();
        }
    };
    Document doc;
    const QString before = pageSummary(doc.pages.at(0));
    QVERIFY(!doc.loadQInk(file, {}, &progress));
    QVERIFY(progress.cancelled());
    QCOMPARE(doc.pages.size(), size_t(1));
    QCOMPARE(pageSummary(doc.pages.at(0)), before);
}

// Turned into a file, a document of many pages tells how far it has come, up to 100, and the file
// reads back.
void TestFileFormat::qinkWriteReportsProgress()
{
    QTemporaryDir folder;
    const QString file = fiftyPages(folder);
    QVERIFY(!file.isEmpty());
    Document doc;
    QVERIFY(doc.loadQInk(file));
    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&percents](int percent) {
        percents.append(percent);
    };
    const std::optional<QByteArray> data = qinkFileData(doc, QInkDoc::PdfStorage::Inside, nullptr, &progress);
    QVERIFY(data);
    QVERIFY2(percents.size() >= 10, qPrintable(QString::number(percents.size())));
    for (qsizetype i = 1; i < percents.size(); ++i) {
        QVERIFY(percents.at(i) > percents.at(i - 1));
    }
    QCOMPARE(percents.last(), 100);
    // The same file as without progress, but for the time each entry carries, in steps of 2 s.
    const std::optional<QByteArray> plain = qinkFileData(doc);
    QVERIFY(plain);
    const auto reported = QInkDoc::Container::Reader::open(*data);
    const auto unreported = QInkDoc::Container::Reader::open(*plain);
    QVERIFY(reported && unreported);
    QCOMPARE(reported->names(), unreported->names());
    for (const QString &name : reported->names()) {
        const std::optional<QByteArray> entry = reported->read(name);
        QVERIFY(entry);
        QCOMPARE(entry, unreported->read(name));
    }
}

// The file is written as the pages' XML is made, not once all of it is there: with less than half
// the pages made, over a quarter of the file is out already.
void TestFileFormat::savingHoldsOnePageOfXml()
{
    Document doc;
    doc.pages.clear();
    std::mt19937 random(1); // the same numbers each time
    std::uniform_real_distribution<double> anywhere(0.0, 500.0);
    for (int i = 0; i < 200; ++i) {
        QInkDoc::Page page;
        auto stroke = std::make_unique<Stroke>();
        for (int point = 0; point < 1000; ++point) {
            stroke->points.append(QPointF(anywhere(random), anywhere(random)));
            stroke->pressures.append(1.0);
        }
        page.appendElement(std::move(stroke));
        doc.pages.push_back(std::move(page));
    }
    QBuffer file;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QInkDoc::LoadProgress progress;
    qint64 writtenBeforeHalf = 0;
    progress.onPercent = [&](int percent) {
        if (percent < 50) {
            writtenBeforeHalf = file.size();
        }
    };
    QVERIFY(doc.writeQInkFile(file, QInkDoc::PdfStorage::Inside, nullptr, &progress));
    QVERIFY(file.size() > 1'000'000);
    QVERIFY2(writtenBeforeHalf > file.size() / 4, qPrintable(QStringLiteral("%1 of %2").arg(writtenBeforeHalf).arg(file.size())));
    Document again;
    const auto reader = QInkDoc::Container::Reader::open(file.data());
    QVERIFY(reader);
    QVERIFY(again.fromQInkXml(reader->read(QStringLiteral("document.xml")).value_or(QByteArray())));
    QCOMPARE(again.pages.size(), doc.pages.size());
}

// Cancelled half way, a save leaves the file as it was and nothing beside it.
void TestFileFormat::cancelledSaveLeavesNoFile()
{
    QTemporaryDir folder;
    Document doc;
    QVERIFY(doc.loadQInk(fiftyPages(folder)));
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(PdfFixtures::write(fileName, "old"));
    QInkDoc::LoadProgress progress;
    progress.onPercent = [&progress](int percent) {
        if (percent >= 50) {
            progress.cancel();
        }
    };
    {
        QInkDoc::SafeFile file(fileName);
        QVERIFY(file.open());
        QVERIFY(!doc.writeQInkFile(file.device(), QInkDoc::PdfStorage::Inside, nullptr, &progress));
        QVERIFY(progress.cancelled());
    }
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("old"));
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList{QStringLiteral("notes.qink")});
}

// Pasted pictures are encoded by the first save, which may take long: a Cancel is heeded between
// the pages they are on.
void TestFileFormat::saveIsCancelledBetweenPictures()
{
    Document doc;
    doc.pages.clear();
    for (int i = 0; i < 20; ++i) {
        QInkDoc::Image image(QPointF(0, 0));
        image.m_image = QImage(50 + i, 50, QImage::Format_RGB32);
        image.m_image.fill(Qt::red);
        QInkDoc::Page page;
        page.appendElement(image.clone());
        doc.pages.push_back(std::move(page));
    }
    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&](int percent) {
        percents.append(percent);
        if (percent >= 3) {
            progress.cancel();
        }
    };
    QBuffer file;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(!doc.writeQInkFile(file, QInkDoc::PdfStorage::Inside, nullptr, &progress));
    QVERIFY(progress.cancelled());
    QVERIFY(percents.last() < 10);
    QCOMPARE(file.size(), qint64(0)); // nothing is written yet
}

// A document this machine would not open is known to be one before all its XML is made: the
// question does not wait for the rest.
void TestFileFormat::tooLargeSaveStopsAtOnce()
{
    QTemporaryDir folder;
    Document doc;
    QVERIFY(doc.loadQInk(fiftyPages(folder)));
    QBuffer file;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QInkDoc::LoadProgress whole;
    QVERIFY(doc.writeQInkFile(file, QInkDoc::PdfStorage::Inside, nullptr, &whole));
    QVERIFY(whole.measured);
    QInkDoc::SizeLimit::setMachineMemoryForTests(whole.measured->needed()); // the stop: half of it
    const auto restore = qScopeGuard([] {
        QInkDoc::SizeLimit::setMachineMemoryForTests(0);
    });
    QInkDoc::LoadProgress progress;
    progress.stopIfTooLargeToOpen = true;
    int highest = 0;
    progress.onPercent = [&highest](int percent) {
        highest = std::max(highest, percent);
    };
    QBuffer again;
    QVERIFY(again.open(QIODevice::WriteOnly));
    QVERIFY(!doc.writeQInkFile(again, QInkDoc::PdfStorage::Inside, nullptr, &progress));
    QVERIFY(progress.stoppedForSize);
    QVERIFY(progress.measured);
    QCOMPARE(QInkDoc::SizeLimit::verdict(*progress.measured), QInkDoc::SizeLimit::Verdict::Stop);
    QVERIFY(progress.measured->xml < whole.measured->xml);
    QVERIFY2(highest < 70, qPrintable(QString::number(highest)));
}

// Stopped while it is turned into a file, a document gives none.
void TestFileFormat::qinkWriteStops()
{
    QTemporaryDir folder;
    const QString file = fiftyPages(folder);
    QVERIFY(!file.isEmpty());
    Document doc;
    QVERIFY(doc.loadQInk(file));
    QInkDoc::LoadProgress progress;
    int last = -1;
    progress.onPercent = [&progress, &last](int percent) {
        last = percent;
        if (percent >= 30) {
            progress.cancel();
        }
    };
    QVERIFY(!qinkFileData(doc, QInkDoc::PdfStorage::Inside, nullptr, &progress));
    QVERIFY(progress.cancelled());
    QVERIFY2(last < 50, qPrintable(QString::number(last))); // stopped soon after
}

// Compressing a large entry is reported as it goes, and can be stopped on the way.
void TestFileFormat::containerBuildReportsProgressAndStops()
{
    QByteArray text;
    for (int i = 0; text.size() < 8 * 1024 * 1024; ++i) {
        text += QByteArray::number(i * 2654435761u) + ' ';
    }
    const std::vector<QInkDoc::Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray("application/x-qink"), false},
                                                         {QStringLiteral("document.xml"), text, true}};
    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&percents](int percent) {
        percents.append(percent);
    };
    QVERIFY(QInkDoc::Container::build(entries, &progress));
    QVERIFY2(percents.size() >= 10, qPrintable(QString::number(percents.size())));
    QCOMPARE(percents.last(), 100);

    QInkDoc::LoadProgress stopping;
    stopping.onPercent = [&stopping](int percent) {
        if (percent >= 20) {
            stopping.cancel();
        }
    };
    QVERIFY(!QInkDoc::Container::build(entries, &stopping));
}

// Xournal's texts are not imported, but a control character in one does not refuse the file.
void TestFileFormat::xojWithControlCharactersIsRead()
{
    QTemporaryDir folder;
    QFile xoj(folder.filePath(QStringLiteral("text.xoj")));
    QVERIFY(xoj.open(QIODevice::WriteOnly));
    xoj.write(
        "<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal version=\"0.4.8\">\n"
        "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"white\" style=\"plain\"/><layer>"
        "<text font=\"Sans\" size=\"12\" x=\"10\" y=\"10\" color=\"black\">a\x0b"
        "b&#1;</text>"
        "<stroke tool=\"pen\" color=\"black\" width=\"2 2\">10 10 100 100 200 50</stroke></layer></page>\n</xournal>\n");
    xoj.close();
    Document doc;
    QVERIFY(doc.loadXOJ(xoj.fileName()));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
}

void TestFileFormat::xojReadStops()
{
    // A Xournal file of 50 pages, a stroke on each.
    QTemporaryDir folder;
    QFile xoj(folder.filePath(QStringLiteral("fifty.xoj")));
    QVERIFY(xoj.open(QIODevice::WriteOnly));
    xoj.write("<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal version=\"0.4.8\">\n");
    for (int i = 0; i < 50; ++i) {
        xoj.write(
            "<page width=\"595\" height=\"842\"><background type=\"solid\" color=\"white\" style=\"plain\"/><layer>"
            "<stroke tool=\"pen\" color=\"black\" width=\"2 2\">10 10 100 100 200 50</stroke></layer></page>\n");
    }
    xoj.write("</xournal>\n");
    xoj.close();
    Document whole;
    QVERIFY(whole.loadXOJ(xoj.fileName()));
    QCOMPARE(whole.pages.size(), size_t(50));

    QInkDoc::LoadProgress progress;
    progress.onPercent = [&progress](int percent) {
        if (percent >= 30) {
            progress.cancel();
        }
    };
    Document doc;
    QVERIFY(!doc.loadXOJ(xoj.fileName(), &progress));
    QCOMPARE(doc.pages.size(), size_t(1));
}

void TestFileFormat::loadFailsForMissingFile()
{
    Document doc;
    QVERIFY(!doc.loadQInk(dataFile(QStringLiteral("does-not-exist.moj"))));
    QVERIFY(!doc.loadXOJ(dataFile(QStringLiteral("does-not-exist.xoj"))));
}

// A file that is no document, such as one without pages, is refused, and the document is left as it
// was.
void TestFileFormat::malformedFilesAreRefused_data()
{
    QTest::addColumn<bool>("xoj");
    QTest::addColumn<QByteArray>("content");

    const QByteArray stroke = "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">1 2 3 4</stroke>";
    const QByteArray page = "<page width=\"595\" height=\"842\"><layer>" + stroke + "</layer></page>";
    QTest::newRow("not XML") << false << QByteArray("this is not a QInk document");
    QTest::newRow("no pages") << false << QByteArray("<QInk docversion=\"3\"></QInk>");
    QTest::newRow("strokes, but no page") << false << QByteArray("<QInk docversion=\"3\">" + stroke + "</QInk>");
    QTest::newRow("cut off") << false << QByteArray("<QInk docversion=\"3\">" + page + "<page width=\"595\"");
    QTest::newRow("Xournal: no pages") << true << QByteArray("<xournal></xournal>");
    QTest::newRow("Xournal: stroke before a page") << true
                                                   << QByteArray("<xournal><stroke tool=\"pen\" color=\"black\" width=\"1\">1 2 3 4</stroke></xournal>");
    QTest::newRow("Xournal: background before a page") << true << QByteArray("<xournal><background color=\"white\"/></xournal>");
}

void TestFileFormat::malformedFilesAreRefused()
{
    QFETCH(bool, xoj);
    QFETCH(QByteArray, content);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("malformed"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
    file.close();

    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    const size_t pages = doc.pages.size();
    const size_t elements = doc.pages.at(0).elements().size();
    QVERIFY(!(xoj ? doc.loadXOJ(fileName) : doc.loadQInk(fileName)));
    QCOMPARE(doc.pages.size(), pages);
    QCOMPARE(doc.pages.at(0).elements().size(), elements);
    QCOMPARE(doc.docName(), QStringLiteral("MrWriter"));
}

namespace
{

// A picture with sharp edges, which JPEG compression would blur.
QImage sharpPicture(bool transparent)
{
    QImage picture(64, 48, transparent ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    picture.fill(transparent ? QColor(Qt::transparent) : QColor(Qt::white));
    for (int i = 0; i < 48; ++i) {
        picture.setPixel(i, i, qRgb(255, 0, 0));
        picture.setPixel(63 - i, i, qRgb(0, 0, 255));
    }
    return picture;
}

QImage savedAndLoaded(const QImage &picture, const QString &fileName, int times)
{
    Document doc;
    QInkDoc::Image image(QPointF(10, 10));
    image.m_image = picture;
    doc.pages.edit(0).appendElement(image.clone());
    for (int i = 0; i < times; ++i) {
        if (!doc.saveQInk(fileName) || !doc.loadQInk(fileName)) {
            return {};
        }
    }
    return dynamic_cast<const QInkDoc::Image *>(doc.pages[0].elements().at(0).get())->m_image;
}

}

// A picture comes back from saving as it was, pixel for pixel, however often it is saved.
void TestFileFormat::picturesStayAsTheyWere_data()
{
    QTest::addColumn<bool>("transparent");
    QTest::newRow("opaque") << false;
    QTest::newRow("see-through") << true;
}

void TestFileFormat::picturesStayAsTheyWere()
{
    QFETCH(bool, transparent);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QImage picture = sharpPicture(transparent);
    const QImage format = picture.convertToFormat(QImage::Format_ARGB32);
    for (int times : {1, 3}) {
        const QImage loaded = savedAndLoaded(picture, dir.filePath(QStringLiteral("picture.qink")), times);
        QCOMPARE(loaded.size(), picture.size());
        QCOMPARE(loaded.convertToFormat(QImage::Format_ARGB32), format);
    }
}

// A picture read from a file, such as a photo, is saved with the data it was read from, not
// compressed again.
void TestFileFormat::picturesKeepTheirFileData()
{
    QByteArray jpeg;
    {
        QBuffer buffer(&jpeg);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(sharpPicture(false).save(&buffer, "JPG", 50));
    }
    const QByteArray xml = "<QInk docversion=\"3\"><page width=\"595\" height=\"842\"><layer><image matrix=\"1 0 0 0 1 0 10 10 1\"><![CDATA[" + jpeg.toBase64()
        + "]]></image></layer></page></QInk>";
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("photo.qink"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(xml);
    file.close();

    Document doc;
    QVERIFY(doc.loadQInk(fileName));
    QVERIFY(doc.saveQInk(fileName));
    const QString name =
        QStringLiteral("images/") + QString::fromLatin1(QCryptographicHash::hash(jpeg, QCryptographicHash::Sha256).toHex()) + QStringLiteral(".jpg");
    QCOMPARE(savedEntries(fileName)[name], jpeg);
}

// What is thrown on a reading thread, as where memory runs out, reaches the one who asked for the
// reading, once no thread reads any more.
void TestFileFormat::readThreadsGiveOnWhatIsThrown()
{
    std::atomic<int> reading = 0;
    std::atomic<int> read = 0;
    const auto run = [&](bool enough) {
        return QInkDoc::ReadThreads::run(
            200,
            [&](size_t i, const std::atomic_bool &) {
                ++reading;
                const auto done = qScopeGuard([&reading] {
                    --reading;
                });
                QThread::msleep(1);
                if (!enough && i == 5) {
                    throw std::bad_alloc();
                }
                ++read;
                return true;
            },
            [] {
                return 0.0;
            },
            nullptr);
    };
    QVERIFY_THROWS_EXCEPTION(std::bad_alloc, run(false));
    QCOMPARE(reading.load(), 0);
    QVERIFY(read < 199); // the rest is not read
    read = 0;
    QVERIFY(run(true));
    QCOMPARE(read.load(), 200);
}

// A cancel reaches the reads under way, and those not begun never begin.
void TestFileFormat::readThreadsStopOnCancel()
{
    QInkDoc::LoadProgress progress;
    std::atomic<int> begun = 0;
    std::atomic<int> stopped = 0;
    // The reads wait for the cancel to reach them, but not for good if it never does.
    const QDeadlineTimer patience(20000);
    const bool all = QInkDoc::ReadThreads::run(
        200,
        [&](size_t, const std::atomic_bool &stop) {
            ++begun;
            progress.cancel();
            while (!stop && !patience.hasExpired()) {
                QThread::msleep(1);
            }
            stopped += stop ? 1 : 0;
            return true;
        },
        [] {
            return 0.0;
        },
        &progress);
    QVERIFY(!all);
    QVERIFY(begun > 0);
    QCOMPARE(stopped.load(), begun.load());
    QVERIFY(begun <= QInkDoc::ReadThreads::pool().maxThreadCount());
}

// A save whose write stops part way, as on a full disk, says so, and leaves the file as it was.
void TestFileFormat::failedSaveKeepsTheFile()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    const QByteArray before = "what was there";
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(before), before.size());
    }
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    doc.setDocumentChanged(true);
    bool saved = true;
    {
        const FileSizeLimit limit(100);
        QVERIFY(limit.isSet());
        saved = doc.saveQInk(fileName);
    }
    QVERIFY(!saved);
    QVERIFY(doc.documentChanged());
    QCOMPARE(doc.docName(), QStringLiteral("MrWriter"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), before);
    // Nor is the file it was written to first left behind.
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList(QStringLiteral("notes.qink")));
#endif
}

namespace
{

QByteArray contentOf(const QString &fileName)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("not readable");
}

}

namespace
{

QStringList filesIn(const QString &folder)
{
    return QDir(folder).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden);
}

}

// A file written as it is made stays as it was until all of it is there and it is committed.
void TestFileFormat::safeFileReplacesOnlyOnCommit()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    const QStringList alone{QStringLiteral("notes.qink")};
    QVERIFY(PdfFixtures::write(fileName, "old"));
    {
        QInkDoc::SafeFile file(fileName);
        QVERIFY(file.open());
        QCOMPARE(file.device().write("new"), qint64(3));
        QCOMPARE(contentOf(fileName), QByteArray("old"));
    }
    QCOMPARE(contentOf(fileName), QByteArray("old"));
    QCOMPARE(filesIn(dir.path()), alone);
    QInkDoc::SafeFile file(fileName);
    QVERIFY(file.open());
    QCOMPARE(file.device().write("new"), qint64(3));
    QVERIFY(file.commit());
    QCOMPARE(contentOf(fileName), QByteArray("new"));
    QCOMPARE(filesIn(dir.path()), alone);
}

// A disk that fills up on the way: the write that failed is remembered, whatever is written after.
void TestFileFormat::safeFileFullDiskLeavesTheFile()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(PdfFixtures::write(fileName, "old"));
    {
        QInkDoc::SafeFile file(fileName);
        QVERIFY(file.open());
        const FileSizeLimit limit(1000);
        QVERIFY(limit.isSet());
        for (int i = 0; i < 200; ++i) {
            file.device().write(QByteArray(1000, 'n'));
        }
        QVERIFY(!file.commit());
    }
    QCOMPARE(contentOf(fileName), QByteArray("old"));
    QCOMPARE(filesIn(dir.path()), QStringList{QStringLiteral("notes.qink")});
#endif
}

// Where no file can be made beside it, it is written to one in the recovery folder first, which a
// crash leaves for prune to delete, and then over the file.
void TestFileFormat::safeFileInPlaceWhereNoneCanBeMade()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    const LockedFolder locked("old");
    QVERIFY(locked.isReady());
    if (canWriteInto(locked.path())) {
        QSKIP("folder permissions do not stop root from writing");
    }
    QTemporaryDir dir;
    const QString recovery = dir.filePath(QStringLiteral("recovery")); // not there yet
    const QString before = QInkDoc::Recovery::defaultFolder();
    QInkDoc::Recovery::setDefaultFolder(recovery);
    const auto restore = qScopeGuard([&before] {
        QInkDoc::Recovery::setDefaultFolder(before);
    });
    int began = 0;
    QInkDoc::setInPlaceBeginsForTests([&began] {
        ++began;
    });
    const auto unset = qScopeGuard([] {
        QInkDoc::setInPlaceBeginsForTests({});
    });
    QList<QInkDoc::InPlace> told;
    {
        QInkDoc::SafeFile file(locked.file());
        QVERIFY(file.open());
        QVERIFY(QFileInfo(recovery).isDir());
        // Linux makes it without a name, where a crash leaves nothing.
        const QStringList made = filesIn(recovery);
        QVERIFY(made.isEmpty() || (made.size() == 1 && made.first().startsWith(QStringLiteral("in-place.qink."))));
        QCOMPARE(file.device().write("new and longer"), qint64(14));
        QCOMPARE(contentOf(locked.file()), QByteArray("old"));
        QByteArray atHand;
        QVERIFY(file.commit([&](QInkDoc::InPlace what) {
            told.append(what);
            const QStringList there = filesIn(recovery);
            atHand = there.size() == 1 ? contentOf(recovery + QLatin1Char('/') + there.first()) : QByteArray("none");
        }));
        // While the file is written over, a crash leaves the whole of the new one here.
        QCOMPARE(atHand, QByteArray("new and longer"));
    }
    QCOMPARE(told, QList<QInkDoc::InPlace>{QInkDoc::InPlace::Begins});
    QCOMPARE(began, 1);
    QCOMPARE(contentOf(locked.file()), QByteArray("new and longer"));
    QCOMPARE(filesIn(recovery), QStringList());

    // Where the recovery folder cannot be made either, the system's temporary folder does.
    const QString plainFile = dir.filePath(QStringLiteral("file"));
    QVERIFY(PdfFixtures::write(plainFile, "no folder"));
    QInkDoc::Recovery::setDefaultFolder(plainFile + QStringLiteral("/recovery"));
    QInkDoc::SafeFile file(locked.file());
    QVERIFY(file.open());
    QCOMPARE(file.device().write("again"), qint64(5));
    QVERIFY(file.commit());
    QCOMPARE(contentOf(locked.file()), QByteArray("again"));
#endif
}

// In place, a disk that fills while the whole is still being made elsewhere: the file is not
// touched at all.
void TestFileFormat::safeFileInPlaceFullDiskKeepsTheFile()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    const LockedFolder locked("old");
    QVERIFY(locked.isReady());
    if (canWriteInto(locked.path())) {
        QSKIP("folder permissions do not stop root from writing");
    }
    QTemporaryDir dir;
    const QString before = QInkDoc::Recovery::defaultFolder();
    QInkDoc::Recovery::setDefaultFolder(dir.path());
    const auto restore = qScopeGuard([&before] {
        QInkDoc::Recovery::setDefaultFolder(before);
    });
    QList<QInkDoc::InPlace> told;
    {
        QInkDoc::SafeFile file(locked.file());
        QVERIFY(file.open());
        const FileSizeLimit limit(1000);
        QVERIFY(limit.isSet());
        for (int i = 0; i < 200; ++i) {
            file.device().write(QByteArray(1000, 'n'));
        }
        QVERIFY(!file.commit([&told](QInkDoc::InPlace what) {
            told.append(what);
        }));
    }
    QCOMPARE(told, QList<QInkDoc::InPlace>());
    QCOMPARE(contentOf(locked.file()), QByteArray("old"));
    QCOMPARE(filesIn(dir.path()), QStringList());
#endif
}

// Windows replaces no file another program holds open: the save fails, and leaves nothing behind.
void TestFileFormat::safeFileHeldOpenLeavesTheFile()
{
#ifndef Q_OS_WIN
    QSKIP("an open file is replaced as any other but on Windows");
#else
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(PdfFixtures::write(fileName, "old"));
    {
        QFile held(fileName);
        QVERIFY(held.open(QIODevice::ReadOnly));
        QInkDoc::SafeFile file(fileName);
        QVERIFY(file.open());
        QCOMPARE(file.device().write("new"), qint64(3));
        QVERIFY(!file.commit());
    }
    QCOMPARE(contentOf(fileName), QByteArray("old"));
    QCOMPARE(filesIn(dir.path()), QStringList{QStringLiteral("notes.qink")});
#endif
}

void TestFileFormat::saveInPlace_data()
{
    QTest::addColumn<qsizetype>("before");
    QTest::addColumn<qsizetype>("after");
    QTest::newRow("longer") << qsizetype(1000) << qsizetype(200'000);
    QTest::newRow("shorter") << qsizetype(200'000) << qsizetype(1000);
    QTest::newRow("as long") << qsizetype(200'000) << qsizetype(200'000);
    QTest::newRow("over an empty file") << qsizetype(0) << qsizetype(1000);
    QTest::newRow("to an empty file") << qsizetype(1000) << qsizetype(0);
}

// Where no file can be made beside it, a file is written in place, and has all of the new content
// and nothing of the old.
void TestFileFormat::saveInPlace()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    QFETCH(qsizetype, before);
    QFETCH(qsizetype, after);
    const LockedFolder locked(QByteArray(before, 'a'));
    QVERIFY(locked.isReady());
    if (canWriteInto(locked.path())) {
        QSKIP("folder permissions do not stop root from writing");
    }
    QByteArray data(after, 'b');
    for (qsizetype i = 0; i < after; i += 100) {
        data[i] = char('0' + i / 100 % 10); // each part is where it belongs
    }
    QList<QInkDoc::InPlace> told;
    QByteArray atBegin;
    QVERIFY(QInkDoc::writeFileSafely(locked.file(), data, [&](QInkDoc::InPlace what) {
        told.append(what);
        atBegin = contentOf(locked.file());
    }));
    QCOMPARE(told, QList<QInkDoc::InPlace>{QInkDoc::InPlace::Begins});
    QCOMPARE(atBegin, QByteArray(before, 'a'));
    QVERIFY(contentOf(locked.file()) == data);
#endif
}

void TestFileFormat::failedSaveInPlaceKeepsTheFile_data()
{
    QTest::addColumn<qsizetype>("before");
    QTest::addColumn<qsizetype>("after");
    QTest::addColumn<qsizetype>("room");
    // The disk is full once the file grows.
    QTest::newRow("longer") << qsizetype(1000) << qsizetype(200'000) << qsizetype(150'000);
    // Writing over what is there fails part way.
    QTest::newRow("as long") << qsizetype(200'000) << qsizetype(200'000) << qsizetype(150'000);
    QTest::newRow("shorter") << qsizetype(200'000) << qsizetype(180'000) << qsizetype(150'000);
}

// A save in place that fails part way says so, and the file has what it had.
void TestFileFormat::failedSaveInPlaceKeepsTheFile()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QFETCH(qsizetype, before);
    QFETCH(qsizetype, after);
    QFETCH(qsizetype, room);
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    QByteArray old(before, 'a');
    old.back() = 'z';
    QVERIFY(PdfFixtures::write(fileName, old));
    QByteArray data(after, 'b');
    QBuffer content(&data);
    QVERIFY(content.open(QIODevice::ReadOnly));
    QList<QInkDoc::InPlace> told;
    QString error;
    bool written = true;
    {
        const FileSizeLimit limit(static_cast<rlim_t>(room));
        QVERIFY(limit.isSet());
        written = QInkDoc::replaceInPlace(fileName, content, &error, [&told](QInkDoc::InPlace what) {
            told.append(what);
        });
    }
    QVERIFY(!written);
    QVERIFY(!error.isEmpty());
    QVERIFY(contentOf(fileName) == old);
    // Put back past the limit, the old end of the file cannot be: nothing says it was.
    const bool pastTheLimit = before > room;
    QCOMPARE(told.contains(QInkDoc::InPlace::Undone), !pastTheLimit);
#endif
}

// A folder, a file not there and one that may not be written are not written in place.
void TestFileFormat::nothingIsWrittenInPlaceOverWhatIsNoFile()
{
    QTemporaryDir dir;
    QVERIFY(!QInkDoc::canReplaceInPlace(dir.path()));
    QVERIFY(!QInkDoc::writeFileSafely(dir.path(), "data"));
    const QString missing = dir.filePath(QStringLiteral("missing/notes.qink"));
    QVERIFY(!QInkDoc::canReplaceInPlace(missing));
    QVERIFY(!QInkDoc::writeFileSafely(missing, "data"));
    QBuffer content;
    content.setData("data");
    QVERIFY(content.open(QIODevice::ReadOnly));
    const QString absent = dir.filePath(QStringLiteral("absent.qink"));
    QVERIFY(!QInkDoc::replaceInPlace(absent, content));
    QVERIFY(!QFile::exists(absent));
}

// Saving over a file writes a new one and gives it the name: at no moment does the name show half
// a document. Seen by the file's serial number.
void TestFileFormat::saveReplacesTheFileInOneStep()
{
#ifdef Q_OS_WIN
    QSKIP("a file's serial number is read with stat()");
#else
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    Document doc;
    QVERIFY(doc.saveQInk(fileName));
    struct stat before{};
    QCOMPARE(::stat(QFile::encodeName(fileName).constData(), &before), 0);
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    QVERIFY(doc.saveQInk(fileName));
    struct stat after{};
    QCOMPARE(::stat(QFile::encodeName(fileName).constData(), &after), 0);
    QVERIFY2(before.st_ino != after.st_ino, "the file was written in place");
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList(QStringLiteral("notes.qink")));
#endif
}

void TestFileFormat::copyKeepsDocumentState()
{
    // Copying and assigning a document keep its pages, name, path and changed flag.
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    doc.setDocumentChanged(true);

    Document copy(doc);
    Document assigned;
    assigned = doc;

    for (Document *other : {&copy, &assigned}) {
        QCOMPARE(other->pages.size(), doc.pages.size());
        QCOMPARE(other->pages.at(0).elements().size(), doc.pages.at(0).elements().size());
        QCOMPARE(other->docName(), QStringLiteral("MrWriter"));
        QCOMPARE(other->path(), QStringLiteral(QINK_TEST_DATA_DIR));
        QVERIFY(other->documentChanged());
    }

    QVERIFY(!Document().documentChanged());
}

void TestFileFormat::exportPdfDrawsBackgrounds()
{
    // The paper is in the PDF: a graph page's lines, none on a plain page.
    Document doc; // one plain page
    QInkDoc::Page graph;
    graph.setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u""));
    doc.pages.push_back(graph);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pdf = dir.filePath(QStringLiteral("export.pdf"));
    QVERIFY(QInkDoc::PdfExport::write(doc, pdf));

    const QList<PdfPage> pages = readQtPdfPages(pdf);
    QCOMPARE(pages.size(), 2);
    QCOMPARE(pages.at(0).content.count(" l\n"), 0);
    // 41 lines across and 58 down on A4, every 14.17 points.
    QVERIFY2(pages.at(1).content.count(" l\n") >= 41 + 58, qPrintable(QString::number(pages.at(1).content.count(" l\n"))));
}

void TestFileFormat::exportPdfWritesEveryPage()
{
    // One PDF page per document page, each with the document page's size in points,
    // painted at zoom 1. White pages get no background fill; other colors fill the page.
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));

    QInkDoc::Page yellow;
    yellow.setWidth(400.0);
    yellow.setHeight(300.0);
    yellow.setBackgroundColor(QColor(255, 255, 0));
    yellow.appendElement(makeStroke(QPolygonF({QPointF(10, 10), QPointF(390, 290)}), {1.0, 1.0}, QColor(255, 0, 0), 2.0, QInkDoc::solidLinePattern).clone());
    doc.pages.push_back(yellow);

    QInkDoc::Page landscape;
    landscape.setWidth(842.0);
    landscape.setHeight(595.0);
    doc.pages.push_back(landscape);

    // Qt writes PDF page sizes in whole points, so fractions round to the nearest point.
    // Sizes close to a standard size are kept: 594 x 841 does not snap to A4 (595 x 842).
    QInkDoc::Page fractional;
    fractional.setWidth(420.5);
    fractional.setHeight(297.25);
    doc.pages.push_back(fractional);

    QInkDoc::Page almostA4;
    almostA4.setWidth(594.0);
    almostA4.setHeight(841.0);
    doc.pages.push_back(almostA4);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pdf = dir.filePath(QStringLiteral("export.pdf"));
    QVERIFY(QInkDoc::PdfExport::write(doc, pdf));

    const QList<PdfPage> pages = readQtPdfPages(pdf);
    QCOMPARE(pages.size(), 5);
    QCOMPARE(pages.at(0).mediaBox, QSizeF(595, 842));
    QCOMPARE(pages.at(1).mediaBox, QSizeF(400, 300));
    QCOMPARE(pages.at(2).mediaBox, QSizeF(842, 595));
    QCOMPARE(pages.at(3).mediaBox, QSizeF(421, 297));
    QCOMPARE(pages.at(4).mediaBox, QSizeF(594, 841));
    for (const PdfPage &page : pages) {
        QVERIFY(!page.content.isEmpty());
    }

    QVERIFY(!pages.at(0).content.contains(" re\nf\n"));
    QVERIFY(pages.at(1).content.contains("1 1 0 scn\n/GSa gs\n0 0 400 300 re\nf\n"));
    QVERIFY(pages.at(1).content.contains("10 10 m\n390 290 l\nS\n"));
    QVERIFY(!pages.at(2).content.contains(" re\nf\n"));
}

// In a PDF, a stroke is its segments drawn as lines with round ends, as always: a viewer draws their
// ends truly round at any zoom, and a file of handwriting stays as small as it was (strokes drawn
// as outlines made Export PDF half again as large and as slow).
void TestFileFormat::pdfStrokesKeepTheirSegments()
{
    Document doc;
    doc.pages.clear();
    QInkDoc::Page page;
    page.setWidth(400.0);
    page.setHeight(300.0);
    page.appendElement(
        makeStroke(QPolygonF({QPointF(10, 10), QPointF(100, 50), QPointF(200, 20)}), {0.5, 1.0, 0.7}, QColor(0, 0, 255), 4.0, QInkDoc::solidLinePattern)
            .clone());
    doc.pages.push_back(page);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pdf = dir.filePath(QStringLiteral("segments.pdf"));
    QVERIFY(QInkDoc::PdfExport::write(doc, pdf));
    const QList<PdfPage> pages = readQtPdfPages(pdf);
    QCOMPARE(pages.size(), 1);
    QVERIFY(pages.at(0).content.contains("10 10 m\n100 50 l\nS\n"));
    QVERIFY(pages.at(0).content.contains("100 50 m\n200 20 l\nS\n"));
    QVERIFY(!pages.at(0).content.contains("h\nf\n"));
}

void TestFileFormat::gzipRoundTrip()
{
    QByteArray input;
    for (int i = 0; i < 100000; ++i) {
        input.append(char(i * 7 % 251));
    }

    const QByteArray compressed = QInkDoc::gzipCompress(input);
    QCOMPARE(compressed.left(2), QByteArray("\x1f\x8b"));

    const std::optional<QByteArray> output = QInkDoc::gzipDecompress(compressed);
    QVERIFY(output);
    QCOMPARE(*output, input);

    // Anything after the end of the stream is ignored.
    QCOMPARE(QInkDoc::gzipDecompress(compressed + "trailing data").value_or(QByteArray()), input);
}

void TestFileFormat::gzipKeepsEmptyDataEmpty()
{
    QVERIFY(QInkDoc::gzipCompress(QByteArray()).isEmpty());
    QCOMPARE(QInkDoc::gzipDecompress(QByteArray()), std::optional<QByteArray>(QByteArray()));
}

namespace
{

// A device whose writes fail as a failed allocation does, or as a full disk, past a number of bytes.
class FailingDevice : public QBuffer
{
public:
    FailingDevice(qint64 room, bool throws)
        : m_room(room)
        , m_throws(throws)
    {
        open(QIODevice::WriteOnly);
    }

protected:
    qint64 writeData(const char *data, qint64 size) override
    {
        if (pos() + size <= m_room) {
            return QBuffer::writeData(data, size);
        }
        if (m_throws) {
            throw std::bad_alloc();
        }
        return -1;
    }

private:
    qint64 m_room;
    bool m_throws;
};

}

namespace
{

// As MrWriter and QInk always compressed: zlib's usual level, given 32 KiB at a time, on which the
// bytes that come out depend.
QByteArray gzippedAsAlways(const QByteArray &data)
{
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    QByteArray in = data;
    QByteArray out(qsizetype(deflateBound(&stream, uLong(data.size()))) + 100'000, '\0');
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    int result = Z_OK;
    for (qsizetype taken = 0; taken < in.size() && result == Z_OK;) {
        const qsizetype size = std::min<qsizetype>(32 * 1024, in.size() - taken);
        stream.next_in = reinterpret_cast<Bytef *>(in.data() + taken);
        stream.avail_in = uInt(size);
        taken += size;
        result = deflate(&stream, taken == in.size() ? Z_FINISH : Z_NO_FLUSH);
    }
    out.resize(out.size() - qsizetype(stream.avail_out));
    deflateEnd(&stream);
    return result == Z_STREAM_END ? out : QByteArray();
}

}

void TestFileFormat::gzipDeviceWritesTheBytesItAlwaysDid_data()
{
    QTest::addColumn<int>("size");
    for (const int size : {1, 32'767, 32'768, 32'769, 65'536, 1'000'000}) {
        QTest::addRow("%d", size) << size;
    }
}

// Whatever the pieces it is given, the same bytes come out: exported files stay as they were.
void TestFileFormat::gzipDeviceWritesTheBytesItAlwaysDid()
{
    QFETCH(int, size);
    QByteArray data;
    std::mt19937 random(7);
    for (int i = 0; i < size; ++i) {
        data.append(char('a' + random() % 20));
    }
    QBuffer out;
    QVERIFY(out.open(QIODevice::WriteOnly));
    QInkDoc::GzipDevice device(out);
    for (qsizetype taken = 0; taken < data.size();) {
        const QByteArray piece = data.mid(taken, qsizetype(random() % 50'000 + 1));
        QCOMPARE(device.write(piece), qint64(piece.size()));
        taken += piece.size();
        QCOMPARE(device.bytesIn(), qint64(taken));
    }
    QVERIFY(device.finish());
    QCOMPARE(device.bytesIn(), qint64(size));
    QVERIFY(out.data() == gzippedAsAlways(data));
    QVERIFY(QInkDoc::gzipCompress(data) == out.data());
    QVERIFY(QInkDoc::gzipDecompress(out.data()) == data);
}

// Once a write has failed, all after it do, and so does the end.
void TestFileFormat::gzipDeviceSaysAFailedWrite()
{
    FailingDevice full(50'000, false);
    QInkDoc::GzipDevice device(full);
    std::mt19937 random(7);
    bool failed = false;
    for (int i = 0; i < 100; ++i) {
        QByteArray piece;
        for (int byte = 0; byte < 10'000; ++byte) {
            piece.append(char(random() % 256));
        }
        const bool written = device.write(piece) == piece.size();
        QVERIFY(!failed || !written);
        failed = failed || !written;
    }
    QVERIFY(failed);
    QVERIFY(!device.finish());
}

// zlib counts what it is given in one piece in 32 bits: a .xopp of more used to fail.
void TestFileFormat::gzipDeviceTakesMoreThan4GiB()
{
    QBuffer out;
    QVERIFY(out.open(QIODevice::WriteOnly));
    QInkDoc::GzipDevice device(out);
    const QByteArray block(1024 * 1024, '\0');
    constexpr int Blocks = 4100;
    for (int i = 0; i < Blocks; ++i) {
        QCOMPARE(device.write(block), qint64(block.size()));
    }
    QVERIFY(device.finish());
    QCOMPARE(device.bytesIn(), qint64(Blocks) * block.size());
    // The size gzip keeps at its end, in 32 bits.
    const QByteArray end = out.data().last(4);
    QCOMPARE(qFromLittleEndian<quint32>(end.constData()), quint32(qint64(Blocks) * block.size()));
}

void TestFileFormat::gunzipFileUnpacksInChunks()
{
    QByteArray data;
    std::mt19937 random(7);
    for (int i = 0; i < 1'000'000; ++i) {
        data.append(char('a' + random() % 20));
    }
    for (const QByteArray &content :
         {data, QInkDoc::gzipCompress(data), QByteArray(QInkDoc::gzipCompress(data) + "trailing data"), QByteArray("x"), QByteArray()}) {
        QBuffer file;
        file.setData(content);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QByteArray unpacked;
        qsizetype largest = 0;
        QVERIFY(QInkDoc::gunzipFile(file, [&](QByteArrayView chunk) {
            unpacked.append(chunk);
            largest = std::max(largest, chunk.size());
            return true;
        }));
        QVERIFY(unpacked == (content.size() > 1 ? data : content));
        QVERIFY(largest <= 1 << 16);
    }
    QBuffer file;
    file.setData(QInkDoc::gzipCompress(data));
    QVERIFY(file.open(QIODevice::ReadOnly));
    int chunks = 0;
    QVERIFY(!QInkDoc::gunzipFile(file, [&chunks](QByteArrayView) {
        return ++chunks < 3;
    }));
    QCOMPARE(chunks, 3);
}

void TestFileFormat::gunzipFileRefusesDamagedFiles()
{
    const QByteArray packed = QInkDoc::gzipCompress(QByteArray(100'000, 'x') + "y");
    QByteArray changed = packed;
    changed[changed.size() - 6] = char(changed.at(changed.size() - 6) ^ 1); // in its checksum
    for (const QByteArray &content : {packed.chopped(1), packed.first(packed.size() / 2), packed.first(5), QByteArray("\x1f\x8b"), changed}) {
        QBuffer file;
        file.setData(content);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!QInkDoc::gunzipFile(file, [](QByteArrayView) {
            return true;
        }));
    }
}

void TestFileFormat::gzipStopsAtTheSizeLimit()
{
    // A small file that would unpack to more than the limit is refused, so a file made to unpack to
    // gigabytes cannot exhaust the memory. The limit itself still unpacks.
    const QByteArray input(100 * 1024, 'x');
    const QByteArray compressed = QInkDoc::gzipCompress(input);
    QVERIFY(compressed.size() < 1024);
    QVERIFY(!QInkDoc::gzipDecompress(compressed, input.size() - 1));
    QCOMPARE(QInkDoc::gzipDecompress(compressed, input.size()).value_or(QByteArray()), input);
    QVERIFY(QInkDoc::MaxDecompressedSize >= qsizetype(1024) * 1024 * 1024);
}

void TestFileFormat::gzipRejectsInvalidData()
{
    QVERIFY(!QInkDoc::gzipDecompress(QByteArray("\x1f\x8b this is not deflate data")));

    const QByteArray compressed = QInkDoc::gzipCompress(QByteArray("some text to compress"));
    QVERIFY(!QInkDoc::gzipDecompress(compressed.chopped(1)));
}

namespace
{

// A .qink document of one page with the background element given, written by hand.
QString handWritten(const QTemporaryDir &dir, const QString &background)
{
    const QString fileName = dir.filePath(QStringLiteral("background.qink"));
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly)) {
        return QString();
    }
    file.write(QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                              "<QInk version=\"9.9.9\" docversion=\"5\">\n"
                              "<page width=\"595\" height=\"842\">%1<layer/></page>\n"
                              "</QInk>\n")
                   .arg(background)
                   .toUtf8());
    return fileName;
}

}

void TestFileFormat::qinkKeepsBackgrounds_data()
{
    QTest::addColumn<QInkDoc::PageBackground>("background");
    for (const QInkDoc::PageBackground::Entry &entry : QInkDoc::PageBackground::xournalEntries()) {
        QTest::newRow(entry.name) << entry.background;
    }
    QTest::newRow("graph, spacing and colour") << QInkDoc::PageBackground::fromXournal(u"graph", u"r1=20,f1=0xff336699");
    QTest::newRow("a key QInk does not know") << QInkDoc::PageBackground::fromXournal(u"dotted", u"zz=3,r1=10");
}

void TestFileFormat::qinkKeepsBackgrounds()
{
    QFETCH(QInkDoc::PageBackground, background);
    Document doc;
    doc.pages.edit(0).setBackground(background);
    doc.pages.edit(0).setBackgroundColor(QColor(0x20, 0x20, 0x20));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(doc.saveQInk(saved));

    Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));
    QCOMPARE(reloaded.pages.at(0).background(), background);
    QCOMPARE(reloaded.pages.at(0).backgroundColor(), QColor(0x20, 0x20, 0x20));
}

void TestFileFormat::qinkWritesBackgroundsAsXournal()
{
    // Xournal++'s own attributes: style, and config only when there are settings.
    Document doc;
    doc.pages.push_back(QInkDoc::Page());
    doc.pages.edit(0).setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u"m1=40,rm=1"));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(doc.saveQInk(saved));
    const QByteArray xml = savedXml(saved);
    QVERIFY(xml.contains("<background color=\"#ffffffff\" style=\"graph\" config=\"m1=40,rm=1\"/>"));
    QVERIFY(xml.contains("<background color=\"#ffffffff\" style=\"plain\"/>"));
}

void TestFileFormat::qinkOlderFilesArePlain_data()
{
    loadSampleDocuments_data();
}

void TestFileFormat::qinkOlderFilesArePlain()
{
    QFETCH(QString, file);
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(file)));
    for (const QInkDoc::Page &page : doc.pages) {
        QCOMPARE(page.background(), QInkDoc::PageBackground());
    }
}

void TestFileFormat::qinkDamagedBackgroundsOpen_data()
{
    QTest::addColumn<QString>("background");
    QTest::addColumn<QString>("style");
    QTest::newRow("unknown style") << QStringLiteral("<background type=\"solid\" color=\"#ffffffff\" style=\"nonsense\"/>") << QStringLiteral("plain");
    QTest::newRow("no style") << QStringLiteral("<background type=\"solid\" color=\"#ffffffff\"/>") << QStringLiteral("plain");
    QTest::newRow("r1=0") << QStringLiteral("<background type=\"solid\" color=\"#ffffffff\" style=\"graph\" config=\"r1=0\"/>") << QStringLiteral("graph");
    QTest::newRow("==,") << QStringLiteral("<background type=\"solid\" color=\"#ffffffff\" style=\"dotted\" config=\"==,\"/>") << QStringLiteral("dotted");
    QTest::newRow("r1") << QStringLiteral("<background type=\"solid\" color=\"#ffffffff\" style=\"ruled\" config=\"r1\"/>") << QStringLiteral("ruled");
}

void TestFileFormat::qinkDamagedBackgroundsOpen()
{
    QFETCH(QString, background);
    QFETCH(QString, style);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Document doc;
    QVERIFY(doc.loadQInk(handWritten(dir, background)));
    QCOMPARE(doc.pages.size(), size_t(1));
    QCOMPARE(doc.pages.at(0).background().styleName(), style);
}

namespace
{

// A page with a paper, a stroke, a text and a picture.
QInkDoc::Page fullPage()
{
    QInkDoc::Page page;
    page.setWidth(400);
    page.setHeight(300);
    page.setBackgroundColor(QColor(0xff, 0xee, 0xdd));
    page.setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u"r1=20"));
    page.appendElement(makeStroke(QPolygonF({QPointF(10, 10), QPointF(50, 40)}), {1.0, 0.5}, Qt::red, 2.0, QInkDoc::solidLinePattern).clone());
    QInkDoc::Text text;
    text.m_text = QStringLiteral("x² + 1");
    text.m_color = Qt::darkGreen;
    text.m_transform = QTransform::fromTranslate(100, 100);
    page.appendElement(text.clone());
    QInkDoc::Image image(QPointF(200, 150));
    image.m_image = QImage(4, 3, QImage::Format_ARGB32);
    image.m_image.fill(Qt::blue);
    page.appendElement(image.clone());
    return page;
}

}

void TestFileFormat::qinkXmlRoundTrip()
{
    Document document;
    document.pages = {fullPage(), QInkDoc::Page()};
    const QByteArray xml = document.toQInkXml();
    QVERIFY(xml.startsWith("<?xml"));
    Document read;
    QVERIFY(read.fromQInkXml(xml));
    QCOMPARE(read.pages.size(), size_t(2));
    QCOMPARE(pageSummary(read.pages.at(0)), pageSummary(document.pages.at(0)));

    // Unreadable XML changes nothing.
    QVERIFY(!read.fromQInkXml("<QInk docversion=\"5\"><page width=\"10\""));
    QVERIFY(!read.fromQInkXml("junk"));
    QCOMPARE(read.pages.size(), size_t(2));
}

// A stroke's numbers are told apart by spaces, however many, and spaces at either end are no number.
void TestFileFormat::strokeNumbersSeparatedByMoreSpacesRead()
{
    Document read;
    QVERIFY(
        read.fromQInkXml("<QInk docversion=\"7\"><page width=\"595\" height=\"842\"><layer>"
                         "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"2\" pressures=\" 0.5  1 \">"
                         "  1.5 2   3 4.25 </stroke></layer></page></QInk>"));
    QCOMPARE(read.pages.at(0).elements().size(), size_t(1));
    const auto *stroke = dynamic_cast<const Stroke *>(read.pages.at(0).elements().at(0).get());
    QVERIFY(stroke);
    QCOMPARE(stroke->points, QPolygonF({QPointF(1.5, 2), QPointF(3, 4.25)}));
    QCOMPARE(stroke->pressures, QVector<qreal>({0.5, 1}));
    QCOMPARE(stroke->penWidth, 2.0);
}

void TestFileFormat::strokeNumbersOnLinesOfTheirOwnRead()
{
    // Written by hand or by another program, the numbers may start and end on lines of their own.
    Document read;
    QVERIFY(
        read.fromQInkXml("<QInk docversion=\"7\"><page width=\"595\" height=\"842\"><layer>"
                         "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"2\" pressures=\"\n\t0.5 1\n\">"
                         "\n 1.5 2 3 4.25\n</stroke></layer></page></QInk>"));
    const auto *stroke = dynamic_cast<const Stroke *>(read.pages.at(0).elements().at(0).get());
    QVERIFY(stroke);
    QCOMPARE(stroke->points, QPolygonF({QPointF(1.5, 2), QPointF(3, 4.25)}));
    QCOMPARE(stroke->pressures, QVector<qreal>({0.5, 1}));
}

// A dot without pressures is as wide as its pen.
void TestFileFormat::pointWithoutPressuresStillOpens()
{
    Document read;
    QVERIFY(
        read.fromQInkXml("<QInk docversion=\"7\"><page width=\"595\" height=\"842\"><layer>"
                         "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"2\">5 6</stroke></layer></page></QInk>"));
    const auto *stroke = dynamic_cast<const Stroke *>(read.pages.at(0).elements().at(0).get());
    QVERIFY(stroke);
    QCOMPARE(stroke->points, QPolygonF({QPointF(5, 6)}));
    QCOMPARE(stroke->pressures, QVector<qreal>({1}));
}

// Other applications get a picture of a huge page no larger than ClipboardPictureMax a side.
void TestFileFormat::clipboardPagePictureIsCapped()
{
    QInkDoc::Page page;
    page.setWidth(20000);
    page.setHeight(10000);
    std::unique_ptr<QMimeData> data(QInkDoc::Clipboard::pageData(page));
    const QImage picture = qvariant_cast<QImage>(data->imageData());
    QCOMPARE(picture.width(), QInkDoc::Clipboard::PictureMax);
    QCOMPARE(picture.height(), QInkDoc::Clipboard::PictureMax / 2);
}

void TestFileFormat::clipboardPageRoundTrip()
{
    const QInkDoc::Page page = fullPage();
    std::unique_ptr<QMimeData> data(QInkDoc::Clipboard::pageData(page));
    QVERIFY(data->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::PageMime)));
    QVERIFY(data->hasImage()); // other applications get a picture
    const std::optional<QInkDoc::Page> read = QInkDoc::Clipboard::page(*data);
    QVERIFY(read);
    QCOMPARE(pageSummary(*read), pageSummary(page));

    QMimeData broken;
    broken.setData(QString::fromLatin1(QInkDoc::Clipboard::PageMime), "<QInk docversion=\"5\"><broken");
    QVERIFY(!QInkDoc::Clipboard::page(broken));
    QVERIFY(!QInkDoc::Clipboard::page(QMimeData()));

    // A page from a newer QInk is pasted as read, as such a file is opened.
    QMimeData newer;
    newer.setData(QString::fromLatin1(QInkDoc::Clipboard::PageMime),
                  "<QInk docversion=\"6\"><page width=\"300\" height=\"200\"><background color=\"#ffffffff\"/><layer/></page></QInk>");
    const std::optional<QInkDoc::Page> newerPage = QInkDoc::Clipboard::page(newer);
    QVERIFY(newerPage);
    QCOMPARE(newerPage->width(), 300.0);
}

// Turned together, they come from another QInk in the box they were copied in.
void TestFileFormat::clipboardElementsKeepTheirTurn()
{
    const QInkDoc::Page page = fullPage();
    QInkDoc::Selection selection;
    selection.appendElements(page.elements());
    selection.transform(QTransform().rotate(30), 0);
    selection.finalize();
    const std::optional<QInkDoc::Selection> read = QInkDoc::Clipboard::elements(QInkDoc::Clipboard::elementsXml(selection));
    QVERIFY(read);
    QVERIFY2(std::abs(read->boxAngle() - 30.0) < 0.01, qPrintable(QString::number(read->boxAngle())));
    const QSizeF copied = selection.boxRect().size();
    const QSizeF came = read->boxRect().size();
    QVERIFY(std::abs(came.width() - copied.width()) < 0.01 && std::abs(came.height() - copied.height()) < 0.01);
}

void TestFileFormat::clipboardElementsRoundTrip()
{
    // A stroke, a text and a picture: kept with the same offsets between them, the box of them all
    // at (0, 0).
    QInkDoc::Page page = fullPage();
    QInkDoc::Selection selection;
    selection.appendElements(page.elements());
    const auto elementsBox = [](const QInkDoc::Page &elements) {
        QRectF box;
        for (const auto &element : elements.elements()) {
            box = box.united(element->boundingRect());
        }
        return box;
    };
    const QRectF box = elementsBox(selection);
    const std::optional<QInkDoc::Selection> read = QInkDoc::Clipboard::elements(QInkDoc::Clipboard::elementsXml(selection));
    QVERIFY(read);
    QCOMPARE(read->elements().size(), size_t(3));
    for (size_t i = 0; i < 3; ++i) {
        QVERIFY2(QLineF(read->elements().at(i)->boundingRect().topLeft(), selection.elements().at(i)->boundingRect().topLeft() - box.topLeft()).length() < 0.01,
                 qPrintable(QString::number(i)));
        const QInkDoc::Element &readElement = *read->elements().at(i);
        const QInkDoc::Element &element = *selection.elements().at(i);
        QCOMPARE(typeid(readElement), typeid(element));
    }
    QVERIFY(QLineF(elementsBox(*read).topLeft(), QPointF(0, 0)).length() < 0.01);
    QVERIFY(read->boundingRect().contains(elementsBox(*read))); // its box around them, to be pasted

    std::unique_ptr<QMimeData> data(QInkDoc::Clipboard::elementsData(selection, QImage(4, 4, QImage::Format_ARGB32)));
    QVERIFY(data->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime)));
    QVERIFY(data->hasImage());
    QCOMPARE(QInkDoc::Clipboard::elements(*data)->elements().size(), size_t(3));

    QVERIFY(!QInkDoc::Clipboard::elements(QByteArray("<QInk><broken")));
    QVERIFY(!QInkDoc::Clipboard::elements(QInkDoc::Document().toQInkXml())); // a page without elements
    QVERIFY(!QInkDoc::Clipboard::elements(QMimeData()));
}

namespace
{

using QInkDoc::Container::Entry;

std::vector<Entry> sampleEntries()
{
    QByteArray picture(100 * 1024, '\0');
    for (qsizetype i = 0; i < picture.size(); ++i) {
        picture[i] = char((i * 7919) % 251);
    }
    return {
        {QStringLiteral("mimetype"), QByteArray(QInkDoc::Container::MimeType), false},
        {QStringLiteral("document.xml"), QByteArray("<QInk docversion=\"6\"></QInk>").repeated(50), true},
        {QStringLiteral("images/a.png"), picture, false},
    };
}

// The compression method libzip reports for an entry, or -1.
int compressionMethod(const QByteArray &archive, const char *name)
{
    zip_error_t error;
    zip_error_init(&error);
    zip_source_t *source = zip_source_buffer_create(archive.constData(), zip_uint64_t(archive.size()), 0, &error);
    zip_t *zip = source ? zip_open_from_source(source, ZIP_RDONLY, &error) : nullptr;
    int method = -1;
    zip_stat_t stat;
    if (zip && zip_stat(zip, name, 0, &stat) == 0) {
        method = stat.comp_method;
    }
    if (zip) {
        zip_discard(zip);
    } else if (source) {
        zip_source_free(source);
    }
    zip_error_fini(&error);
    return method;
}

quint16 littleEndian16(const QByteArray &data, qsizetype at)
{
    return quint16(quint8(data.at(at)) | quint8(data.at(at + 1)) << 8);
}

}

namespace
{

// An archive as QInk writes them, its XML made in pieces.
std::vector<QInkDoc::Container::Entry> entriesInPieces(std::function<std::optional<QByteArray>()> next)
{
    return {{QStringLiteral("mimetype"), QByteArray(QInkDoc::Container::MimeType), false},
            {QStringLiteral("document.xml"), {}, true, std::move(next)},
            {QStringLiteral("images/a.png"), QByteArray(5000, 'p'), false}};
}

}

// An entry can be made as the archive is written, in pieces of any size.
void TestFileFormat::archiveOfPiecesReadsBack()
{
    QByteArray whole(200 * 1024, 'x');
    for (qsizetype i = 0; i < whole.size(); i += 7) {
        whole[i] = char('0' + i / 7 % 10);
    }
    const QList<QByteArray> pieces{whole.first(10), whole.sliced(10, 150'000), whole.sliced(150'010)};
    int made = 0;
    QBuffer file;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(QInkDoc::Container::write(file, entriesInPieces([&]() -> std::optional<QByteArray> {
                                          return made < pieces.size() ? pieces.at(made++) : QByteArray();
                                      })));
    QCOMPARE(made, 3);
    QCOMPARE(file.data().mid(30, 8), QByteArray("mimetype"));
    QCOMPARE(file.data().mid(38, qsizetype(sizeof(QInkDoc::Container::MimeType)) - 1), QByteArray(QInkDoc::Container::MimeType));
    const auto reader = QInkDoc::Container::Reader::open(file.data());
    QVERIFY(reader);
    QCOMPARE(reader->names(), QStringList({QStringLiteral("mimetype"), QStringLiteral("document.xml"), QStringLiteral("images/a.png")}));
    QVERIFY(reader->read(QStringLiteral("document.xml")) == whole);
    QCOMPARE(reader->read(QStringLiteral("images/a.png")), QByteArray(5000, 'p'));
}

void TestFileFormat::archiveStopsWhenAPieceFails()
{
    int made = 0;
    QBuffer file;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(!QInkDoc::Container::write(file, entriesInPieces([&made]() -> std::optional<QByteArray> {
                                           return ++made < 3 ? std::optional(QByteArray(1000, 'x')) : std::nullopt;
                                       })));
    QCOMPARE(made, 3); // not asked again
}

// libzip is C: an exception thrown while it writes comes out of the call, not through libzip.
void TestFileFormat::archivePassesAnExceptionOn()
{
    QBuffer file;
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY_THROWS_EXCEPTION(std::bad_alloc, QInkDoc::Container::write(file, entriesInPieces([]() -> std::optional<QByteArray> {
                                                                           throw std::bad_alloc();
                                                                       })));
    FailingDevice noMemory(4000, true);
    QVERIFY_THROWS_EXCEPTION(std::bad_alloc, QInkDoc::Container::write(noMemory, entriesInPieces([] {
                                                                           return std::optional(QByteArray());
                                                                       })));
}

void TestFileFormat::archiveSaysAFailedWrite()
{
    FailingDevice full(4000, false);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Could not write a ZIP archive")));
    QVERIFY(!QInkDoc::Container::write(full, entriesInPieces([] {
                                           return std::optional(QByteArray());
                                       })));
}

// What is put into an archive comes out of it as it was.
void TestFileFormat::containerRoundTrip()
{
    const std::vector<Entry> entries = sampleEntries();
    const std::optional<QByteArray> archive = QInkDoc::Container::build(entries);
    QVERIFY(archive);
    const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(*archive);
    QVERIFY(reader);
    for (const Entry &entry : entries) {
        QVERIFY(reader->contains(entry.name));
        QCOMPARE(reader->read(entry.name), std::optional<QByteArray>(entry.data));
    }
    QVERIFY(!reader->contains(QStringLiteral("nope")));
    QCOMPARE(reader->read(QStringLiteral("nope")), std::nullopt);
    QStringList names;
    for (const Entry &entry : entries) {
        names << entry.name;
    }
    QCOMPARE(reader->names(), names);
}

// Compressed entries are deflated at zlib's normal level, not its slowest: an archive marks the
// level in each entry's general purpose bits 1-2 (00 normal, 01 maximum).
void TestFileFormat::containerDeflatesAtNormalLevel()
{
    const std::optional<QByteArray> archive = QInkDoc::Container::build({Entry{QStringLiteral("document.xml"), QByteArray(100000, 'x'), true}});
    QVERIFY(archive);
    QVERIFY(archive->startsWith("PK\x03\x04"));
    const auto flags = quint16(quint8(archive->at(6)) | quint8(archive->at(7)) << 8);
    QCOMPARE(quint16(archive->at(8)), quint16(8)); // deflate
    QCOMPARE((flags >> 1) & 3, 0);
}

// Strokes are written as they always were: long fractions, negatives and exponents included.
void TestFileFormat::strokeXmlIsWrittenAsBefore()
{
    Document doc;
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(595.2756, -0.000012345), QPointF(1e7, 3.14159265), QPointF(-12.5, 0.1 + 0.2)});
    stroke.pressures = QVector<qreal>({0.333333333, 1, 0.0000123});
    stroke.penWidth = 2.26;
    stroke.color = QColor(10, 20, 30);
    stroke.pattern = QInkDoc::solidLinePattern;
    doc.pages.edit(0).appendElement(stroke.clone());
    const QByteArray xml = doc.toQInkXml();
    const qsizetype start = xml.indexOf("<stroke");
    QCOMPARE(xml.mid(start, xml.indexOf("</stroke>") + 9 - start),
             QByteArray("<stroke tool=\"pen\" color=\"#0a141eff\" style=\"solid\" width=\"2.26\" pressures=\"0.333333 1 1.23e-05\">"
                        "595.276 -1.2345e-05 1e+07 3.14159 -12.5 0.3</stroke>"));
}

// Numbers are written as Qt writes them, character for character, only faster.
void TestFileFormat::numberTextIsQtsText()
{
    std::vector<double> values = {0,
                                  -0.0,
                                  1,
                                  -1,
                                  0.5,
                                  1e-5,
                                  1e-4,
                                  123456,
                                  1234567,
                                  1e21,
                                  -3.25e-7,
                                  595.276,
                                  841.89,
                                  0.1 + 0.2,
                                  std::numeric_limits<double>::max(),
                                  std::numeric_limits<double>::denorm_min(),
                                  std::numeric_limits<double>::infinity(),
                                  -std::numeric_limits<double>::infinity(),
                                  std::nan(""),
                                  // where the exponent form starts, before and after rounding
                                  999999.5,
                                  9999995.0,
                                  9999999999.5,
                                  1e10,
                                  9.9999995e-5,
                                  0.0001,
                                  0.000099999,
                                  // exact halves, which Qt rounds away from zero
                                  1234565,
                                  1234575,
                                  12345678905,
                                  0.125,
                                  -2.5,
                                  // just outside the window left to Qt around a half
                                  123456.49998,
                                  123456.50002,
                                  1234567890.49998,
                                  -1234567890.50002};
    std::mt19937_64 random(20261214);
    std::uniform_real_distribution<double> page(-2000, 2000);
    std::uniform_real_distribution<double> mantissa(-1, 1);
    std::uniform_int_distribution<int> exponent(-30, 30);
    for (int i = 0; i < 500000; ++i) {
        values.push_back(page(random));
        values.push_back(std::ldexp(mantissa(random), exponent(random)));
        values.push_back(std::round(page(random) * 100) / 100); // as typed or rounded
    }
    for (const int precision : {6, 10}) {
        for (const double value : values) {
            const QByteArray expected = QString::number(value, 'g', precision).toLatin1();
            if (QInkDoc::NumberText::of(value, precision) != expected) {
                QFAIL(qPrintable(QStringLiteral("%1 at precision %2: %3, Qt %4")
                                     .arg(QString::number(value, 'g', 17))
                                     .arg(precision)
                                     .arg(QString::fromLatin1(QInkDoc::NumberText::of(value, precision)), QString::fromLatin1(expected))));
            }
        }
    }
    QByteArray appended = "x";
    QInkDoc::NumberText::append(appended, 2.5, 6);
    QCOMPARE(appended, QByteArray("x2.5"));
    // More digits than any file asks for are still Qt's.
    QCOMPARE(QInkDoc::NumberText::of(-1e-300 / 3, 60), QString::number(-1e-300 / 3, 'g', 60).toLatin1());
}

// A system set to a language with a decimal comma still writes numbers with a point.
void TestFileFormat::numberTextIgnoresTheSystemLanguage()
{
    const QLocale before;
    QLocale::setDefault(QLocale(QLocale::German));
    const QByteArray german = QInkDoc::NumberText::of(1.5, 6);
    QLocale::setDefault(before);
    QCOMPARE(german, QByteArray("1.5"));
}

// Nor of the C library's, where a German system writes 1,5.
void TestFileFormat::numberTextIgnoresTheCLibrarysLanguage()
{
    const std::string numeric = std::setlocale(LC_NUMERIC, nullptr);
    bool set = false;
    for (const char *name : {"de_DE.UTF-8", "de_DE.utf8", "de-DE", "fr_FR.UTF-8", "es_ES.UTF-8"}) {
        if (std::setlocale(LC_NUMERIC, name)) {
            set = true;
            break;
        }
    }
    if (!set) {
        // CI has one, so that this is tested somewhere on every push.
        QVERIFY2(!qEnvironmentVariableIsSet("QINK_REQUIRE_COMMA_LOCALE"), "no locale with a decimal comma");
        QSKIP("no locale with a decimal comma on this system");
    }
    const bool comma = QByteArray(std::localeconv()->decimal_point) == ",";
    const QByteArray written = QInkDoc::NumberText::of(1.5, 6);
    std::setlocale(LC_NUMERIC, numeric.c_str());
    QVERIFY(comma);
    QCOMPARE(written, QByteArray("1.5"));
}

// A document's XML is cut before its pages, into pieces that put back together are the XML.
void TestFileFormat::piecesStartAtPages()
{
    const QByteArray xml =
        "<?xml version=\"1.0\"?>\n<QInk docversion=\"7\">\n"
        "<page a=\"1\">x</page>\n<page>yy</page>\n<page/>\n</QInk>\n";
    const QInkDoc::XmlPieces::Cut cut = QInkDoc::XmlPieces::cut(xml, "page", 1);
    QCOMPARE(cut.pieces.size(), size_t(3));
    QByteArray joined = cut.head.toByteArray();
    for (size_t i = 0; i < cut.pieces.size(); ++i) {
        QVERIFY(cut.pieces[i].bytes.startsWith("<page"));
        QCOMPARE(cut.pieces[i].firstPage, qsizetype(i));
        QCOMPARE(cut.pieces[i].pageCount, qsizetype(1));
        joined += cut.pieces[i].bytes.toByteArray();
    }
    joined += cut.tail.toByteArray();
    QCOMPARE(joined, xml);
    QCOMPARE(cut.head.toByteArray(), QByteArray("<?xml version=\"1.0\"?>\n<QInk docversion=\"7\">\n"));
    QCOMPARE(cut.tail.toByteArray(), QByteArray("\n</QInk>\n"));
}

// Only page elements start a piece: not other elements whose names begin alike, nor text.
void TestFileFormat::piecesIgnoreLookalikes()
{
    const QByteArray xml = "<QInk><pages/><page>a &lt;page b</page><pagex/><page\tc=\"1\"><t>&lt;page</t></page></QInk>";
    const QInkDoc::XmlPieces::Cut cut = QInkDoc::XmlPieces::cut(xml, "page", 1);
    QCOMPARE(cut.pieces.size(), size_t(2));
    QCOMPARE(cut.pieces[0].bytes.toByteArray(), QByteArray("<page>a &lt;page b</page><pagex/>"));
    QCOMPARE(cut.pieces[1].bytes.toByteArray(), QByteArray("<page\tc=\"1\"><t>&lt;page</t></page>"));
    QCOMPARE(cut.head.toByteArray(), QByteArray("<QInk><pages/>"));
}

// XML with comments, CDATA, a DOCTYPE or processing instructions is not cut: what looks like a page there may be none.
// A page start inside another element (a page, or anything else) may stand for something else:
// such XML is not cut, and is read on one thread.
void TestFileFormat::piecesRefuseNestedPages()
{
    for (const QByteArray &xml : {QByteArray("<QInk><page><page/></page><page/></QInk>"),
                                  QByteArray("<QInk><page/><page><layer><page/></layer></page><page/></QInk>"),
                                  QByteArray("<QInk><title><page/></title><page/><page/></QInk>"),
                                  QByteArray("<QInk><page/><foo><page/></foo><page/></QInk>")}) {
        QVERIFY2(QInkDoc::XmlPieces::cut(xml, "page", 1).pieces.empty(), xml.constData());
    }
    QCOMPARE(QInkDoc::XmlPieces::cut("<QInk><page/><page></page><foo/><page><x/></page></QInk>", "page", 1).pieces.size(), size_t(3));
}

void TestFileFormat::piecesRefuseCommentsAndCdata()
{
    for (const QByteArray &xml : {QByteArray("<QInk><!-- <page --><page/><page/></QInk>"),
                                  QByteArray("<QInk><page><t><![CDATA[<page]]></t></page><page/></QInk>"),
                                  QByteArray("<!DOCTYPE QInk><QInk><page/><page/></QInk>"),
                                  QByteArray("<?xml version=\"1.0\"?><QInk><?note <page ?><page/><page/></QInk>"),
                                  QByteArray("<QInk></QInk>")}) {
        QVERIFY2(QInkDoc::XmlPieces::cut(xml, "page", 1).pieces.empty(), xml.constData());
    }
}

// Pages are put together into pieces of at least the bytes asked for.
void TestFileFormat::piecesGroupSmallPages()
{
    QByteArray xml = "<QInk>";
    for (int i = 0; i < 100; ++i) {
        xml += "<page>" + QByteArray(87, 'x') + "</page>"; // 100 bytes
    }
    xml += "</QInk>";
    const QInkDoc::XmlPieces::Cut cut = QInkDoc::XmlPieces::cut(xml, "page", 1000);
    QCOMPARE(cut.pieces.size(), size_t(10));
    qsizetype pages = 0;
    for (const QInkDoc::XmlPieces::Piece &piece : cut.pieces) {
        QCOMPARE(piece.firstPage, pages);
        pages += piece.pageCount;
    }
    QCOMPARE(pages, qsizetype(100));
}

namespace
{

// A document of many pages of every kind, saved: strokes, highlighter, text, one picture shown on
// ten pages, pages of paper of each style and pages showing a PDF.
QString manyKindsOfPages(const QTemporaryDir &dir, const QByteArray &password = {})
{
    const QInkDoc::Pdf::PasswordPrompt answer = [password](const QString &, bool) -> std::optional<QByteArray> {
        return password;
    };
    PdfFixtures::Spec tall;
    tall.size = QSizeF(200, 300);
    PdfFixtures::Spec wide;
    wide.size = QSizeF(300, 200);
    const QInkDoc::Pdf::OpenedFile pdf = QInkDoc::Pdf::open(PdfFixtures::pages({tall, wide}, password), QStringLiteral("sheet.pdf"), answer);
    QImage picture(6, 4, QImage::Format_ARGB32);
    picture.fill(Qt::magenta);
    const QList<QInkDoc::PageBackground::Entry> &papers = QInkDoc::PageBackground::xournalEntries();
    Document doc;
    doc.pages.clear();
    for (int i = 0; i < 60; ++i) {
        QInkDoc::Page page;
        if (i >= 40 && pdf.source) {
            page.setWidth(pdf.pageSizes.at(size_t(i % 2)).width());
            page.setHeight(pdf.pageSizes.at(size_t(i % 2)).height());
            page.setPdf(pdf.source, i % 2);
        } else {
            page.setBackground(papers.at(i % papers.size()).background);
        }
        page.appendElement(makeStroke(QPolygonF({QPointF(10 + i, 10), QPointF(50, 40 + i)}), {1.0, 0.5}, Qt::red, 2.0, QInkDoc::solidLinePattern).clone());
        page.appendElement(
            makeStroke(QPolygonF({QPointF(20, 20), QPointF(90, 20)}), {1.0, 1.0}, QColor(255, 255, 0, 127), 12.0, QInkDoc::solidLinePattern).clone());
        QInkDoc::Text text;
        text.m_text = QStringLiteral("page %1 ²").arg(i + 1);
        text.m_transform = QTransform::fromTranslate(100, 100);
        page.appendElement(text.clone());
        if (i % 6 == 0) {
            QInkDoc::Image image(QPointF(150, 150));
            image.m_image = picture;
            page.appendElement(image.clone());
        }
        doc.pages.push_back(std::move(page));
    }
    const QString fileName = dir.filePath(QStringLiteral("many.qink"));
    return doc.saveQInk(fileName) ? fileName : QString();
}

}

// Read on threads, a document is what it is read on one.
void TestFileFormat::threadedReadIsOneThreadsRead()
{
    QTemporaryDir dir;
    const QString fileName = manyKindsOfPages(dir);
    QVERIFY(!fileName.isEmpty());
    QInkDoc::ReadThreads::setPieceBytes(1);
    Document threaded;
    QVERIFY(threaded.loadQInk(fileName));
    QInkDoc::ReadThreads::setEnabled(false);
    Document single;
    QVERIFY(single.loadQInk(fileName));
    QCOMPARE(threaded.pages.size(), size_t(60));
    QCOMPARE(threaded.pages.size(), single.pages.size());
    for (size_t i = 0; i < single.pages.size(); ++i) {
        QCOMPARE(pageSummary(threaded.pages.at(i)), pageSummary(single.pages.at(i)));
    }
    // The picture decoded once, and shared by the pages showing it.
    const auto pictureOn = [&threaded](size_t page) {
        return dynamic_cast<const QInkDoc::Image *>(threaded.pages.at(page).elements().back().get())->m_image.cacheKey();
    };
    QCOMPARE(pictureOn(54), pictureOn(0));
}

// One page that cannot be read leaves the document as it was, whichever thread reads it.
void TestFileFormat::threadedReadRefusesABadPage()
{
    QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk docversion=\"7\">\n";
    for (int i = 0; i < 40; ++i) {
        const QByteArray pdf = i == 29 ? " pdf=\"pdfs/none.pdf\" pdfpage=\"0\"" : "";
        xml += "<page width=\"200\" height=\"300\"><background color=\"#ffffffff\" style=\"plain\"" + pdf
            + "/><stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">0 0 10 10</stroke></page>\n";
    }
    xml += "</QInk>\n";
    QInkDoc::ReadThreads::setPieceBytes(1);
    Document doc;
    QVERIFY(!doc.fromQInkXml(xml));
    QCOMPARE(doc.pages.size(), size_t(1));
    QVERIFY(doc.pages.at(0).elements().empty());
    xml.replace(" pdf=\"pdfs/none.pdf\" pdfpage=\"0\"", "");
    QVERIFY(doc.fromQInkXml(xml));
    QCOMPARE(doc.pages.size(), size_t(40));
}

// A protected PDF under pages read on many threads: its password is asked once; not given, the
// document stays as it was.
void TestFileFormat::threadedReadAsksThePasswordOnce()
{
    QTemporaryDir dir;
    const QString fileName = manyKindsOfPages(dir, "s3cr3t-word");
    QVERIFY(!fileName.isEmpty());
    QInkDoc::ReadThreads::setPieceBytes(1);
    std::atomic_int asked = 0;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&asked](const QString &, bool) -> std::optional<QByteArray> {
        ++asked;
        return QByteArray("s3cr3t-word");
    };
    Document reloaded;
    QVERIFY(reloaded.loadQInk(fileName, prompt));
    QCOMPARE(asked.load(), 1);
    QCOMPARE(reloaded.pages.at(59).pdf()->password, QByteArray("s3cr3t-word"));

    const QInkDoc::Pdf::PasswordPrompt cancel = [&asked](const QString &, bool) -> std::optional<QByteArray> {
        ++asked;
        return std::nullopt;
    };
    asked = 0;
    Document kept;
    QVERIFY(!kept.loadQInk(fileName, cancel));
    QCOMPARE(asked.load(), 1);
    QCOMPARE(kept.pages.size(), size_t(1));
    QVERIFY(!kept.pages.at(0).hasPdf());
}

// Cancelled while its pages are read on threads, opening leaves the document as it was.
void TestFileFormat::threadedReadCancels()
{
    Document big;
    big.pages.clear();
    for (int i = 0; i < 600; ++i) {
        QInkDoc::Page page;
        for (int j = 0; j < 60; ++j) {
            QPolygonF points;
            for (int k = 0; k < 20; ++k) {
                points << QPointF(10 + j + k, 10 + k * 3.7);
            }
            page.appendElement(makeStroke(points, QVector<qreal>(20, 0.7), Qt::black, 1.0, QInkDoc::solidLinePattern).clone());
        }
        big.pages.push_back(std::move(page));
    }
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("big.qink"));
    QVERIFY(big.saveQInk(fileName));

    // One thread reads: many at once can be through in the 50 ms between two looks at the progress,
    // in an optimized build, and a cancel then comes too late to be seen stopping them.
    QThreadPool &pool = QInkDoc::ReadThreads::pool();
    const auto allThreads = qScopeGuard([&pool, threads = pool.maxThreadCount()] {
        pool.setMaxThreadCount(threads);
    });
    pool.setMaxThreadCount(1);
    QInkDoc::ReadThreads::setPieceBytes(1);
    QInkDoc::LoadProgress progress;
    int highest = 0;
    progress.onPercent = [&](int percent) {
        highest = std::max(highest, percent);
        if (percent > 10) {
            progress.cancel();
        }
    };
    Document doc;
    QVERIFY(!doc.loadQInk(fileName, {}, &progress));
    QVERIFY(highest > 10);
    QVERIFY(highest < 100);
    QCOMPARE(doc.pages.size(), size_t(1));
    QVERIFY(doc.pages.at(0).elements().empty());
}

// A document with an XML comment before its pages opens, on one thread.
void TestFileFormat::threadedReadOpensCommentedFiles()
{
    QByteArray xml = "<?xml version=\"1.0\"?>\n<!-- written by hand -->\n<QInk docversion=\"7\">\n";
    for (int i = 0; i < 5; ++i) {
        xml += "<page width=\"200\" height=\"300\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/></page>\n";
    }
    xml += "</QInk>\n";
    QInkDoc::ReadThreads::setPieceBytes(1);
    Document doc;
    QVERIFY(doc.fromQInkXml(xml));
    QCOMPARE(doc.pages.size(), size_t(5));
}

// Namespaces the root declares hold in every piece of pages; a comment between pages, holding a
// page start, leaves the file to one thread.
void TestFileFormat::threadedReadKeepsNamespaces()
{
    QInkDoc::ReadThreads::setPieceBytes(1);
    for (const QByteArray &between : {QByteArray(), QByteArray("<!-- <page width=\"1\" height=\"1\"> -->")}) {
        QByteArray xml = "<?xml version=\"1.0\"?>\n<QInk docversion=\"7\" xmlns=\"urn:qink\" xmlns:x=\"urn:x\">\n";
        for (int i = 0; i < 5; ++i) {
            xml += "<page width=\"200\" height=\"300\" x:note=\"a\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><x:extra/></page>\n";
            xml += between;
        }
        xml += "</QInk>\n";
        Document doc;
        QVERIFY2(doc.fromQInkXml(xml), xml.constData());
        QCOMPARE(doc.pages.size(), size_t(5));
    }
}

// The mimetype comes first, stored and without an extra field, so that its name and content sit at
// fixed offsets, as in ODF and EPUB; the XML is compressed and pictures are stored.
void TestFileFormat::containerLayout()
{
    const std::optional<QByteArray> archive = QInkDoc::Container::build(sampleEntries());
    QVERIFY(archive);
    QVERIFY(archive->startsWith("PK\x03\x04"));
    QCOMPARE(littleEndian16(*archive, 8), quint16(0)); // stored
    QCOMPARE(littleEndian16(*archive, 26), quint16(8)); // name length
    QCOMPARE(littleEndian16(*archive, 28), quint16(0)); // extra field length
    QCOMPARE(archive->mid(30, 8), QByteArray("mimetype"));
    QCOMPARE(archive->mid(38, 18), QByteArray("application/x-qink"));
    QCOMPARE(compressionMethod(*archive, "document.xml"), ZIP_CM_DEFLATE);
    QCOMPARE(compressionMethod(*archive, "images/a.png"), ZIP_CM_STORE);
}

void TestFileFormat::containerIsZip()
{
    const std::optional<QByteArray> archive = QInkDoc::Container::build(sampleEntries());
    QVERIFY(archive);
    QVERIFY(QInkDoc::Container::isZip(*archive));
    QVERIFY(!QInkDoc::Container::isZip(QInkDoc::gzipCompress("<QInk/>")));
    QVERIFY(!QInkDoc::Container::isZip("<QInk"));
    QVERIFY(!QInkDoc::Container::isZip(QByteArray()));
}

void TestFileFormat::readerRefusesNonZip_data()
{
    QTest::addColumn<QByteArray>("data");
    const std::optional<QByteArray> archive = QInkDoc::Container::build(sampleEntries());
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("gzip") << QInkDoc::gzipCompress("<QInk/>");
    QTest::newRow("xml") << QByteArray("<QInk docversion=\"6\"></QInk>");
    QTest::newRow("truncated") << archive.value_or(QByteArray()).left(archive.value_or(QByteArray()).size() / 2);
}

// Data that is not a whole archive gives no reader, or nothing to read.
void TestFileFormat::readerRefusesNonZip()
{
    QFETCH(QByteArray, data);
    const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(data);
    if (reader) {
        QCOMPARE(reader->read(QStringLiteral("document.xml")), std::nullopt);
    }
}

void TestFileFormat::readerRefusesTooManyEntries()
{
    std::vector<Entry> entries;
    for (qsizetype i = 0; i <= QInkDoc::Container::MaxEntries; ++i) {
        entries.push_back({QString::number(i), QByteArray(), false});
    }
    // Nor are they written: a file saved is one that opens.
    QVERIFY(!QInkDoc::Container::build(entries));
    entries.pop_back();
    const std::optional<QByteArray> most = QInkDoc::Container::build(entries);
    QVERIFY(most);
    QVERIFY(QInkDoc::Container::Reader::open(*most));
    // One entry more, added by another program.
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("more.zip"));
    QVERIFY(writeFile(fileName, *most));
    zip_t *zip = zip_open(QFile::encodeName(fileName).constData(), 0, nullptr);
    QVERIFY(zip);
    QVERIFY(zip_file_add(zip, "more", zip_source_buffer(zip, "", 0, 0), 0) >= 0);
    QCOMPARE(zip_close(zip), 0);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(!QInkDoc::Container::Reader::open(file.readAll()));
}

// What an archive lists, before anything is unpacked: the page XML apart from the rest.
void TestFileFormat::listedSizeSplitsXmlAndOther()
{
    const std::optional<QByteArray> archive = QInkDoc::Container::build({{QStringLiteral("mimetype"), QByteArray(QInkDoc::Container::MimeType), false},
                                                                         {QStringLiteral("document.xml"), QByteArray(1000, 'x'), true},
                                                                         {QStringLiteral("images/a.png"), QByteArray(300, 'p'), false}});
    QVERIFY(archive);
    const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(*archive);
    QVERIFY(reader);
    QCOMPARE(reader->listedSize().xml, qint64(1000));
    QCOMPARE(reader->listedSize().other, qint64(300 + qstrlen(QInkDoc::Container::MimeType)));
}

namespace
{

void putLittleEndian32(QByteArray &data, qsizetype at, quint32 value)
{
    for (int i = 0; i < 4; ++i) {
        data[at + i] = char((value >> (8 * i)) & 0xff);
    }
}

}

// An archive that lists an entry smaller than it unpacks to, as a zip bomb would to pass the size
// check: the entry is not read, however much memory there is.
void TestFileFormat::entryPastItsListedSizeIsRefused()
{
    const qsizetype size = 1024 * 1024;
    std::optional<QByteArray> archive = QInkDoc::Container::build({{QStringLiteral("images/big"), QByteArray(size, '\0'), true}});
    QVERIFY(archive);
    // The local header is first (uncompressed size at 22), the central directory's record after
    // the data (at 24).
    const qsizetype central = archive->indexOf("PK\x01\x02");
    QVERIFY(central > 0);
    putLittleEndian32(*archive, 22, quint32(size / 2));
    putLittleEndian32(*archive, central + 24, quint32(size / 2));
    // libzip opens it: the refusal is QInk's own counting.
    const std::unique_ptr<QInkDoc::Container::Reader> reader = QInkDoc::Container::Reader::open(*archive);
    QVERIFY(reader);
    QCOMPARE(reader->listedSize().other, qint64(size / 2));
    QCOMPARE(reader->read(QStringLiteral("images/big")), std::nullopt);
}

namespace
{

QByteArray jpegOf(const QImage &picture)
{
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "JPG", 50);
    return jpeg;
}

}

// A pasted picture is encoded as PNG once, and keeps that data and the name it gives. Copies share
// them, also copies made before it was first saved, as undo keeps.
void TestFileFormat::pastedPictureKeepsItsName()
{
    QInkDoc::Image image(QPointF(10, 10));
    image.m_image = sharpPicture(false);
    const std::unique_ptr<QInkDoc::Element> copy = image.clone();
    auto *copied = dynamic_cast<QInkDoc::Image *>(copy.get());
    const QString name = image.entryName();
    QVERIFY2(QRegularExpression(QStringLiteral("^images/[0-9a-f]{64}\\.png$")).match(name).hasMatch(), qPrintable(name));
    QCOMPARE(image.entryName(), name);
    QCOMPARE(copied->entryName(), name);
    QCOMPARE(static_cast<const void *>(copied->fileData().constData()), static_cast<const void *>(image.fileData().constData()));
    QVERIFY(image.m_data.isEmpty()); // the picture itself is unchanged
}

// A document with a pasted picture, saved twice, as after an undo that put back a copy made before
// the first save, names the picture the same and stores it once each time.
void TestFileFormat::pastedPictureSavedTwiceKeepsItsEntry()
{
    QInkDoc::Image image(QPointF(10, 10));
    image.m_image = sharpPicture(true);
    const std::unique_ptr<QInkDoc::Element> undoCopy = image.clone();
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Document doc;
    doc.pages.edit(0).appendElement(image.clone());
    QVERIFY(doc.saveQInk(dir.filePath(QStringLiteral("first.qink"))));
    Document later;
    later.pages.edit(0).appendElement(undoCopy->clone());
    QVERIFY(later.saveQInk(dir.filePath(QStringLiteral("second.qink"))));
    std::map<QString, QByteArray> first = savedEntries(dir.filePath(QStringLiteral("first.qink")));
    std::map<QString, QByteArray> second = savedEntries(dir.filePath(QStringLiteral("second.qink")));
    QCOMPARE(first.size(), size_t(3));
    first.erase(QStringLiteral("document.xml"));
    second.erase(QStringLiteral("document.xml"));
    QCOMPARE(second, first);
}

// A photo keeps the bytes it was read from, and is named by them.
void TestFileFormat::photoKeepsItsBytesAndName()
{
    const QByteArray jpeg = jpegOf(sharpPicture(false));
    QInkDoc::Image image(QPointF(0, 0));
    QVERIFY(image.loadFromData(jpeg));
    QCOMPARE(image.fileData(), jpeg);
    QCOMPARE(image.entryName(),
             QStringLiteral("images/") + QString::fromLatin1(QCryptographicHash::hash(jpeg, QCryptographicHash::Sha256).toHex()) + QStringLiteral(".jpg"));
}

void TestFileFormat::emptyPictureHasNoName()
{
    QInkDoc::Image image(QPointF(0, 0));
    QVERIFY(image.fileData().isEmpty());
    QVERIFY(image.entryName().isEmpty());
}

// A .qink is saved as a ZIP container: its mimetype, and the pages in document.xml.
void TestFileFormat::qinkSavesAContainer()
{
    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(doc.saveQInk(saved));
    QFile file(saved);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(QInkDoc::Container::isZip(file.readAll()));
    std::map<QString, QByteArray> entries = savedEntries(saved);
    QCOMPARE(entries[QStringLiteral("mimetype")], QByteArray("application/x-qink"));
    QVERIFY(entries[QStringLiteral("document.xml")].contains("docversion=\"9\""));
    QCOMPARE(entries.size(), size_t(2));
}

namespace
{

const QInkDoc::Image *imageAt(const Document &doc, size_t element)
{
    return dynamic_cast<const QInkDoc::Image *>(doc.pages.at(0).elements().at(element).get());
}

}

// Each picture is an entry of its own, stored as it is and named by its content: the same picture
// twice is one entry. The XML names them, and they come back as they were.
void TestFileFormat::picturesAreEntries()
{
    const QByteArray jpeg = jpegOf(sharpPicture(false));
    Document doc;
    for (int i = 0; i < 2; ++i) {
        QInkDoc::Image pasted(QPointF(10 + 100 * i, 10));
        pasted.m_image = sharpPicture(true);
        doc.pages.edit(0).appendElement(pasted.clone());
    }
    QInkDoc::Image photo(QPointF(0, 300));
    QVERIFY(photo.loadFromData(jpeg));
    photo.transform(QTransform().rotate(30));
    doc.pages.edit(0).appendElement(photo.clone());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString saved = dir.filePath(QStringLiteral("pictures.qink"));
    QVERIFY(doc.saveQInk(saved));

    std::map<QString, QByteArray> entries = savedEntries(saved);
    QStringList pictures;
    for (const auto &[name, data] : entries) {
        if (name.startsWith(QStringLiteral("images/"))) {
            pictures << name;
        }
    }
    QCOMPARE(pictures.size(), 2);
    const QString photoName =
        QStringLiteral("images/") + QString::fromLatin1(QCryptographicHash::hash(jpeg, QCryptographicHash::Sha256).toHex()) + QStringLiteral(".jpg");
    QCOMPARE(entries[photoName], jpeg);
    QFile file(saved);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray archive = file.readAll();
    for (const QString &name : std::as_const(pictures)) {
        QCOMPARE(compressionMethod(archive, name.toUtf8().constData()), ZIP_CM_STORE);
    }
    const QByteArray xml = entries[QStringLiteral("document.xml")];
    QCOMPARE(xml.count("<image src=\"images/"), 3);
    QVERIFY(!xml.contains("CDATA"));

    Document reloaded;
    QVERIFY(reloaded.loadQInk(saved));
    QCOMPARE(reloaded.pages.at(0).elements().size(), size_t(3));
    for (size_t i = 0; i < 3; ++i) {
        QCOMPARE(imageAt(reloaded, i)->m_image.convertToFormat(QImage::Format_ARGB32), imageAt(doc, i)->m_image.convertToFormat(QImage::Format_ARGB32));
        // Written as text with six significant digits: the same to within that.
        const QTransform loaded = imageAt(reloaded, i)->m_transform;
        const QTransform before = imageAt(doc, i)->m_transform;
        for (const auto &[got, want] : {std::pair{loaded.m11(), before.m11()},
                                        {loaded.m12(), before.m12()},
                                        {loaded.m21(), before.m21()},
                                        {loaded.m22(), before.m22()},
                                        {loaded.dx(), before.dx()},
                                        {loaded.dy(), before.dy()}}) {
            QVERIFY2(std::abs(got - want) < 1e-3, qPrintable(QStringLiteral("%1 != %2").arg(got).arg(want)));
        }
    }
    QCOMPARE(imageAt(reloaded, 2)->m_data, jpeg);
}

namespace
{

const QByteArray PictureXml =
    "<QInk docversion=\"6\"><page width=\"595\" height=\"842\"><layer><image src=\"images/x.png\" matrix=\"1 0 0 0 1 0 10 10 1\"/></layer></page></QInk>";

QByteArray pngOf(const QImage &picture)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "PNG");
    return png;
}

QByteArray containerOf(const std::vector<QInkDoc::Container::Entry> &entries)
{
    return QInkDoc::Container::build(entries).value_or(QByteArray());
}

}

void TestFileFormat::damagedContainersAreRefused_data()
{
    using QInkDoc::Container::Entry;
    QTest::addColumn<QByteArray>("content");
    const Entry mimetype{QStringLiteral("mimetype"), QByteArray("application/x-qink"), false};
    const Entry xml{QStringLiteral("document.xml"), PictureXml, true};
    const Entry picture{QStringLiteral("images/x.png"), pngOf(sharpPicture(false)), false};
    const QByteArray good = containerOf({mimetype, xml, picture});
    QTest::newRow("no document.xml") << containerOf({mimetype, picture});
    QTest::newRow("document.xml not XML") << containerOf({mimetype, {QStringLiteral("document.xml"), "not XML", true}, picture});
    QTest::newRow("other mimetype") << containerOf({{QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text", false}, xml, picture});
    QTest::newRow("truncated") << good.left(good.size() / 2);
}

// A container QInk cannot read whole is refused, and the document is left as it was.
void TestFileFormat::damagedContainersAreRefused()
{
    QFETCH(QByteArray, content);
    QVERIFY(!content.isEmpty());
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("damaged.qink"));
    QVERIFY(writeFile(fileName, content));

    Document doc;
    QVERIFY(doc.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
    const size_t pages = doc.pages.size();
    const size_t elements = doc.pages.at(0).elements().size();
    QVERIFY(!doc.loadQInk(fileName));
    QCOMPARE(doc.pages.size(), pages);
    QCOMPARE(doc.pages.at(0).elements().size(), elements);
    QCOMPARE(doc.docName(), QStringLiteral("MrWriter"));
}

// An archive another tool made of a .qink, without the mimetype, in another order, with its
// pictures compressed, still opens.
void TestFileFormat::rezippedContainerOpens()
{
    const QImage picture = sharpPicture(false);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("rezipped.qink"));
    QVERIFY(writeFile(fileName, containerOf({{QStringLiteral("images/x.png"), pngOf(picture), true}, {QStringLiteral("document.xml"), PictureXml, true}})));
    Document doc;
    QVERIFY(doc.loadQInk(fileName));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
    QCOMPARE(imageAt(doc, 0)->m_image.convertToFormat(QImage::Format_ARGB32), picture.convertToFormat(QImage::Format_ARGB32));
    QCOMPARE(imageAt(doc, 0)->m_transform, QTransform::fromTranslate(10, 10));
}

// A picture named twice is one entry, read and decoded once, and two pictures.
void TestFileFormat::sameEntryNamedTwiceIsReadOnce()
{
    QByteArray xml = PictureXml;
    xml.replace("</layer>", "<image src=\"images/x.png\" matrix=\"1 0 0 0 1 0 200 10 1\"/></layer>");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("twice.qink"));
    QVERIFY(
        writeFile(fileName, containerOf({{QStringLiteral("document.xml"), xml, true}, {QStringLiteral("images/x.png"), pngOf(sharpPicture(false)), false}})));
    Document doc;
    QVERIFY(doc.loadQInk(fileName));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(2));
    QCOMPARE(imageAt(doc, 1)->m_image.size(), QSize(64, 48));
    // Decoded once too: the two share their pixels and data, so that naming one picture many
    // times cannot fill the memory.
    QCOMPARE(imageAt(doc, 0)->m_image.constBits(), imageAt(doc, 1)->m_image.constBits());
    QCOMPARE(static_cast<const void *>(imageAt(doc, 0)->m_data.constData()), static_cast<const void *>(imageAt(doc, 1)->m_data.constData()));
}

// A picture with nothing in it is none, in a file or in the document.
void TestFileFormat::emptyPictureIsLeftOut()
{
    const QByteArray xml =
        "<QInk docversion=\"5\"><page width=\"595\" height=\"842\"><layer><image matrix=\"1 0 0 0 1 0 10 10 1\"><![CDATA[]]></image>"
        "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">1 2 3 4</stroke></layer></page></QInk>";
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("empty.qink"));
    QVERIFY(writeFile(fileName, QInkDoc::gzipCompress(xml)));
    Document doc;
    QVERIFY(doc.loadQInk(fileName));
    QCOMPARE(doc.pages.at(0).elements().size(), size_t(1));
    doc.pages.edit(0).appendElement(QInkDoc::Image(QPointF(0, 0)).clone());
    QVERIFY(doc.saveQInk(fileName));
    Document reloaded;
    QVERIFY(reloaded.loadQInk(fileName));
    QCOMPARE(reloaded.pages.at(0).elements().size(), size_t(1));
    QVERIFY(strokeAt(reloaded, 0, 0));
}

// The clipboard carries pictures in its XML, so that it is one piece of data.
void TestFileFormat::clipboardKeepsPicturesInline()
{
    QInkDoc::Image image(QPointF(10, 10));
    image.m_image = sharpPicture(false);
    QInkDoc::Selection selection;
    selection.appendElement(image.clone());
    selection.finalize();
    const QByteArray xml = QInkDoc::Clipboard::elementsXml(selection);
    QVERIFY(xml.contains("<![CDATA["));
    QVERIFY(!xml.contains("src="));
    const std::optional<QInkDoc::Selection> pasted = QInkDoc::Clipboard::elements(xml);
    QVERIFY(pasted);
    QCOMPARE(pasted->elements().size(), size_t(1));
}

void TestFileFormat::fileDataMatchesSavedFile()
{
    Document doc;
    doc.pages.edit(0).appendElement(makeStroke(QPolygonF({QPointF(10, 10), QPointF(50, 60)}), {1.0, 1.0}, Qt::black, 2.0, {}).clone());
    QInkDoc::Image pasted(QPointF(100, 100));
    pasted.m_image = sharpPicture(true);
    doc.pages.edit(0).appendElement(pasted.clone());
    doc.setDocumentChanged(true);

    const std::optional<QByteArray> data = qinkFileData(doc);
    QVERIFY(data);
    // Building the file changes nothing about the document.
    QVERIFY(doc.documentChanged());
    QVERIFY(doc.path().isEmpty());
    QVERIFY(doc.docName().isEmpty());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString built = dir.filePath(QStringLiteral("built.qink"));
    QFile file(built);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(*data);
    file.close();
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(doc.saveQInk(saved));
    // The same entries (the archives' times may differ by a second).
    QCOMPARE(savedEntries(built), savedEntries(saved));
}

void TestFileFormat::setFileNameSetsPathAndName()
{
    Document doc;
    doc.setFileName(QStringLiteral("/a/b/note.qink"));
    // On Windows an absolute path starts with the drive as well.
    QCOMPARE(doc.path(), QFileInfo(QStringLiteral("/a/b")).absoluteFilePath());
    QCOMPARE(doc.docName(), QStringLiteral("note"));
    QCOMPARE(doc.fileName(), QFileInfo(QStringLiteral("/a/b/note.qink")).absoluteFilePath());
    // The file is remembered as it is called, whatever its name.
    for (const QString &name : {QStringLiteral("Math 1.1.qink"), QStringLiteral("Math 1.1"), QStringLiteral("NOTES.QINK"), QStringLiteral("notes.moj")}) {
        doc.setFileName(QStringLiteral("/a/b/") + name);
        QCOMPARE(QFileInfo(doc.fileName()).fileName(), name);
    }
    doc.forgetFileName();
    QVERIFY(doc.docName().isEmpty());
    QVERIFY(doc.fileName().isEmpty());
    QCOMPARE(doc.path(), QFileInfo(QStringLiteral("/a/b")).absoluteFilePath());
    doc.setFileName(QString());
    QVERIFY(doc.path().isEmpty());
    QVERIFY(doc.fileName().isEmpty());
    QVERIFY(doc.docName().isEmpty());
}

namespace
{

PdfFixtures::Spec pdfPage(QSizeF size, QRectF redSquare = QRectF())
{
    PdfFixtures::Spec spec;
    spec.size = size;
    spec.redSquare = redSquare;
    return spec;
}

// A PDF opened as Open does, without a password prompt unless given.
QInkDoc::Pdf::OpenedFile openedPdf(const QByteArray &data, const QInkDoc::Pdf::PasswordPrompt &prompt = {})
{
    return QInkDoc::Pdf::open(data, QStringLiteral("sheet.pdf"), prompt);
}

// A page showing page pageIndex of the PDF opened.
QInkDoc::Page pageOn(const QInkDoc::Pdf::OpenedFile &opened, int pageIndex)
{
    QInkDoc::Page page;
    page.setWidth(opened.pageSizes.at(size_t(pageIndex)).width());
    page.setHeight(opened.pageSizes.at(size_t(pageIndex)).height());
    page.setPdf(opened.source, pageIndex);
    return page;
}

// The names of a container's entries under pdfs/.
QStringList pdfEntries(const std::map<QString, QByteArray> &entries)
{
    QStringList names;
    for (const auto &[name, data] : entries) {
        if (name.startsWith(QStringLiteral("pdfs/"))) {
            names.append(name);
        }
    }
    return names;
}

// A .qink file of document.xml with one page naming pdfs/a.pdf at pdfPage, and the entries given.
QString qinkNamingPdf(const QTemporaryDir &dir, int pdfPage, const std::vector<QInkDoc::Container::Entry> &more)
{
    const QByteArray xml = QStringLiteral(
                               "<?xml version=\"1.0\"?><QInk version=\"0.3.0\" docversion=\"7\">"
                               "<page width=\"200\" height=\"300\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\""
                               " pdf=\"pdfs/a.pdf\" pdfpage=\"%1\"/><layer/></page></QInk>")
                               .arg(pdfPage)
                               .toUtf8();
    std::vector<QInkDoc::Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray(QInkDoc::Container::MimeType), false},
                                                   {QStringLiteral("document.xml"), xml, true}};
    entries.insert(entries.end(), more.begin(), more.end());
    const QString fileName = dir.filePath(QStringLiteral("named.qink"));
    writeFile(fileName, QInkDoc::Container::build(entries).value_or(QByteArray()));
    return fileName;
}

// Page pageIndex of a PDF file drawn at the size it shows at (one pixel a point); null if it
// cannot be.
QImage exportedPage(const QString &fileName, int pageIndex, const QByteArray &password = {})
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return QImage();
    }
    const QByteArray data = file.readAll();
    const QInkDoc::Pdf::Opened opened = QInkDoc::Pdf::inspect(data, password);
    if (opened.status != QInkDoc::Pdf::OpenStatus::Ok || pageIndex >= int(opened.pageSizes.size())) {
        return QImage();
    }
    const QSize size = opened.pageSizes.at(size_t(pageIndex)).toSize();
    return QInkDoc::Pdf::Reader(QInkDoc::makePdfSource(data, fileName, password)).render(pageIndex, size);
}

bool isBlack(QRgb pixel)
{
    return qRed(pixel) < 60 && qGreen(pixel) < 60 && qBlue(pixel) < 60;
}

bool isWhite(QRgb pixel)
{
    return qRed(pixel) > 230 && qGreen(pixel) > 230 && qBlue(pixel) > 230;
}

// A black line 6 points wide across the page from (40, 60) to (100, 60).
std::unique_ptr<QInkDoc::Element> blackLine()
{
    return makeStroke(QPolygonF({QPointF(40, 60), QPointF(100, 60)}), {1.0, 1.0}, Qt::black, 6.0, QInkDoc::solidLinePattern).clone();
}

// The raw (still compressed) bytes of a stream, and its filter's name ("" when none or several).
std::pair<QByteArray, QByteArray> rawStream(QPDFObjectHandle stream)
{
    const std::shared_ptr<Buffer> raw = stream.getRawStreamData();
    QPDFObjectHandle filter = stream.getDict().getKey("/Filter");
    if (filter.isArray() && filter.getArrayNItems() == 1) {
        filter = filter.getArrayItem(0);
    }
    return {QByteArray(reinterpret_cast<const char *>(raw->getBuffer()), qsizetype(raw->getSize())),
            filter.isName() ? QByteArray::fromStdString(filter.getName()) : QByteArray()};
}

// Pages of every kind an export lays notes on or draws: PDF pages upright, turned and cropped,
// and paper pages, with pen, highlighter, text and a picture.
Document pagesOfEveryKindToExport(const QInkDoc::Pdf::OpenedFile &opened)
{
    Document doc;
    doc.pages.clear();
    for (int i = 0; i < 3; ++i) {
        doc.pages.push_back(pageOn(opened, i));
    }
    QInkDoc::Page lined;
    lined.setWidth(300);
    lined.setHeight(400);
    lined.setBackground(QInkDoc::PageBackground::fromXournal(u"lined", {}));
    doc.pages.push_back(lined);
    for (size_t i = 0; i < doc.pages.size(); ++i) {
        QInkDoc::Page &page = doc.pages.edit(i);
        page.appendElement(blackLine());
        page.appendElement(makeStroke(QPolygonF({QPointF(20, 120), QPointF(150, 140), QPointF(60, 180)}),
                                      {0.5, 0.9, 0.7},
                                      QColor(255, 255, 0, 0x7f),
                                      12.0,
                                      QInkDoc::solidLinePattern)
                               .clone());
        QInkDoc::Text text;
        text.m_text = QStringLiteral("Notes %1").arg(i);
        text.m_font.setPointSizeF(14);
        text.m_transform = QTransform::fromTranslate(30, 220);
        page.appendElement(text.clone());
        QInkDoc::Image image(QPointF(120, 230));
        image.m_image = QImage(8, 6, QImage::Format_ARGB32);
        image.m_image.fill(QColor(10, 120, 200));
        page.appendElement(image.clone());
    }
    return doc;
}

// 450 pages of every kind to export, in turn.
Document manyPagesToExport(const QInkDoc::Pdf::OpenedFile &opened)
{
    const Document kinds = pagesOfEveryKindToExport(opened);
    Document doc;
    doc.pages.clear();
    for (size_t i = 0; i < 450; ++i) {
        doc.pages.push_back(kinds.pages.at(i % kinds.pages.size()));
        doc.pages.editBack().appendElement(
            makeStroke(QPolygonF({QPointF(10, 10 + i % 200), QPointF(150, 20 + i % 250)}), {1.0, 1.0}, Qt::blue, 2.0, QInkDoc::solidLinePattern).clone());
    }
    return doc;
}

// How many objects of an exported PDF are pictures, and how many describe a font.
std::pair<int, int> picturesAndFonts(const QString &fileName)
{
    QPDF pdf;
    pdf.processFile(fileName.toLocal8Bit().constData());
    int pictures = 0;
    int fonts = 0;
    for (QPDFObjectHandle object : pdf.getAllObjects()) {
        const QPDFObjectHandle dict = object.isStream() ? object.getDict() : object;
        if (!dict.isDictionary()) {
            continue;
        }
        if (object.isStream() && dict.getKey("/Subtype").isNameAndEquals("/Image")) {
            ++pictures;
        }
        if (dict.getKey("/Type").isNameAndEquals("/FontDescriptor")) {
            ++fonts;
        }
    }
    return {pictures, fonts};
}

}

void TestFileFormat::pdfPagesRoundTrip()
{
    const QByteArray data = PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(400, 100))});
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(data);
    QVERIFY(opened.source);

    Document doc;
    doc.pages = {pageOn(opened, 0), pageOn(opened, 1), pageOn(opened, 0), QInkDoc::Page()};
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("pdf.qink"));
    QVERIFY(doc.saveQInk(fileName));

    const std::map<QString, QByteArray> entries = savedEntries(fileName);
    QCOMPARE(pdfEntries(entries), QStringList{opened.source->entryName});
    QCOMPARE(entries.at(opened.source->entryName), data);
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(compressionMethod(file.readAll(), opened.source->entryName.toUtf8().constData()), ZIP_CM_STORE);

    Document reloaded;
    QVERIFY(reloaded.loadQInk(fileName));
    QCOMPARE(reloaded.pages.size(), size_t(4));
    QCOMPARE(reloaded.pages[0].pdfPage(), 0);
    QCOMPARE(reloaded.pages[1].pdfPage(), 1);
    QCOMPARE(reloaded.pages[2].pdfPage(), 0);
    QVERIFY(!reloaded.pages[3].hasPdf());
    QCOMPARE(QSizeF(reloaded.pages[1].width(), reloaded.pages[1].height()), QSizeF(400, 100));
    QCOMPARE(reloaded.pages[0].pdf()->data, data);
    QCOMPARE(reloaded.pages[0].pdf().get(), reloaded.pages[2].pdf().get()); // read once, shared
    QVERIFY(savedXml(fileName).contains("docversion=\"9\""));
}

void TestFileFormat::severalPdfsRoundTrip()
{
    const QByteArray a = PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300))});
    const QByteArray b = PdfFixtures::pages({pdfPage(QSizeF(300, 300))});
    const QByteArray c = PdfFixtures::pages({pdfPage(QSizeF(100, 400))});
    const QInkDoc::Pdf::OpenedFile pdfA = openedPdf(a);
    const QInkDoc::Pdf::OpenedFile pdfB = openedPdf(b);
    const QInkDoc::Pdf::OpenedFile pdfC = openedPdf(c);

    Document doc;
    doc.pages = {pageOn(pdfA, 0), pageOn(pdfB, 0), pageOn(pdfA, 1), pageOn(pdfC, 0)};
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("pdfs.qink"));
    QVERIFY(doc.saveQInk(fileName));
    QCOMPARE(pdfEntries(savedEntries(fileName)).size(), 3);

    Document reloaded;
    QVERIFY(reloaded.loadQInk(fileName));
    const std::vector<std::pair<QByteArray, int>> expected{{a, 0}, {b, 0}, {a, 1}, {c, 0}};
    for (size_t i = 0; i < expected.size(); ++i) {
        QCOMPARE(reloaded.pages[i].pdf()->data, expected[i].first);
        QCOMPARE(reloaded.pages[i].pdfPage(), expected[i].second);
    }
}

void TestFileFormat::missingPdfEntryFails()
{
    QTemporaryDir dir;
    Document doc;
    QVERIFY(!doc.loadQInk(qinkNamingPdf(dir, 0, {})));
    QCOMPARE(doc.pages.size(), size_t(1));
    QVERIFY(!doc.pages[0].hasPdf());
}

void TestFileFormat::pdfPageOutOfRangeFails()
{
    QTemporaryDir dir;
    const QByteArray data = PdfFixtures::pages({pdfPage(QSizeF(200, 300))});
    Document doc;
    QVERIFY(doc.loadQInk(qinkNamingPdf(dir, 0, {{QStringLiteral("pdfs/a.pdf"), data, false}})));
    QVERIFY(doc.pages[0].hasPdf());
    Document other;
    QVERIFY(!other.loadQInk(qinkNamingPdf(dir, 1, {{QStringLiteral("pdfs/a.pdf"), data, false}})));
    QVERIFY(!other.loadQInk(qinkNamingPdf(dir, -1, {{QStringLiteral("pdfs/a.pdf"), data, false}})));
    QVERIFY(!other.pages[0].hasPdf());
}

// A file whose PDFs are not inside it, as recovery copies are, finds them in <name>.pdfs/ beside
// it, but only the very PDF each entry names.
void TestFileFormat::besidePdfMustMatchItsName()
{
    QTemporaryDir dir;
    const QByteArray data = PdfFixtures::pages({pdfPage(QSizeF(200, 300))});
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(data);
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    QInkDoc::PdfEntries beside;
    const std::optional<QByteArray> archive = qinkFileData(doc, QInkDoc::PdfStorage::Beside, &beside);
    QVERIFY(archive);
    QCOMPARE(beside.size(), size_t(1));
    QCOMPARE(beside.begin()->first, opened.source->entryName);
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    writeFile(fileName, *archive);
    Document without;
    QVERIFY(!without.loadQInk(fileName));

    const QString pdf = dir.filePath(QStringLiteral("notes.pdfs/")) + QFileInfo(opened.source->entryName).fileName();
    QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("notes.pdfs"))));
    writeFile(pdf, data);
    Document found;
    QVERIFY(found.loadQInk(fileName));
    QVERIFY(found.pages[0].hasPdf());
    QCOMPARE(found.pages[0].pdf()->data, data);

    // Another PDF under that name is not the one named.
    writeFile(pdf, PdfFixtures::pages({pdfPage(QSizeF(400, 100))}));
    Document other;
    QVERIFY(!other.loadQInk(fileName));
}

void TestFileFormat::damagedPdfEntryFails()
{
    QTemporaryDir dir;
    Document doc;
    QVERIFY(!doc.loadQInk(qinkNamingPdf(dir, 0, {{QStringLiteral("pdfs/a.pdf"), QByteArray("not a PDF"), false}})));
    QVERIFY(!doc.pages[0].hasPdf());
}

// A page pasted on a PDF the reader has open already takes that one as it is: its bytes are neither
// decoded from the clipboard nor read again by poppler (here they are no PDF at all, to show it).
void TestFileFormat::pasteReusesAnOpenPdfWithoutReadingIt()
{
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300))}));
    QVERIFY(opened.source);
    QCOMPARE(opened.source->pageCount, 2);
    const std::unique_ptr<QMimeData> data(QInkDoc::Clipboard::pageData(pageOn(opened, 1)));

    auto open = std::make_shared<QInkDoc::PdfSource>();
    open->entryName = opened.source->entryName;
    open->data = QByteArray("not read");
    open->pageCount = 2;
    const QInkDoc::PdfRef known = open;
    const std::optional<QInkDoc::Page> pasted = QInkDoc::Clipboard::page(*data, {}, [&known](const QString &name) -> QInkDoc::PdfRef {
        return name == known->entryName ? known : nullptr;
    });
    QVERIFY(pasted);
    QCOMPARE(pasted->pdf().get(), known.get());
    QCOMPARE(pasted->pdfPage(), 1);
}

// A document with two protected PDFs asks for each by the first page it lies under, not by the
// document's file name, which is the same for both (and a recovery copy's own name on restoring).
void TestFileFormat::passwordPromptNamesThePage()
{
    const QInkDoc::Pdf::PasswordPrompt answer = [](const QString &, bool) -> std::optional<QByteArray> {
        return QByteArray("s3cr3t-word");
    };
    const QInkDoc::Pdf::OpenedFile first = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300))}, "s3cr3t-word"), answer);
    const QInkDoc::Pdf::OpenedFile second = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(300, 200))}, "s3cr3t-word"), answer);
    QVERIFY(first.source && second.source);
    Document doc;
    doc.pages = {pageOn(first, 0), QInkDoc::Page(), pageOn(second, 0), pageOn(first, 0)};
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("two.qink"));
    QVERIFY(doc.saveQInk(fileName));

    QStringList names;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&names](const QString &pdfName, bool) -> std::optional<QByteArray> {
        names.append(pdfName);
        return QByteArray("s3cr3t-word");
    };
    Document reloaded;
    QVERIFY(reloaded.loadQInk(fileName, prompt));
    QCOMPARE(names, (QStringList{QStringLiteral("the PDF under page 1"), QStringLiteral("the PDF under page 3")}));
}

void TestFileFormat::passwordAskedOncePerPdf()
{
    const QByteArray data = PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300))}, "s3cr3t-word");
    int asked = 0;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&asked](const QString &, bool) -> std::optional<QByteArray> {
        ++asked;
        return QByteArray("s3cr3t-word");
    };
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(data, prompt);
    QVERIFY(opened.source);
    Document doc;
    doc.pages = {pageOn(opened, 0), pageOn(opened, 1)};
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("protected.qink"));
    QVERIFY(doc.saveQInk(fileName));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray saved = file.readAll();
    QVERIFY(!saved.contains("s3cr3t-word"));
    QVERIFY(!savedXml(fileName).contains("s3cr3t-word"));

    asked = 0;
    Document reloaded;
    QVERIFY(reloaded.loadQInk(fileName, prompt));
    QCOMPARE(asked, 1);
    QCOMPARE(reloaded.pages[1].pdf()->password, QByteArray("s3cr3t-word"));

    // Cancelled, or with no one to ask: the document stays as it was.
    const QInkDoc::Pdf::PasswordPrompt cancel = [](const QString &, bool) -> std::optional<QByteArray> {
        return std::nullopt;
    };
    Document kept;
    QVERIFY(!kept.loadQInk(fileName, cancel));
    QVERIFY(!kept.loadQInk(fileName));
    QCOMPARE(kept.pages.size(), size_t(1));
    QVERIFY(!kept.pages[0].hasPdf());
}

void TestFileFormat::unusedPdfIsNotSaved()
{
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300))}));
    Document doc;
    doc.pages = {pageOn(opened, 0), QInkDoc::Page()};
    doc.pages.erase(0);
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("unused.qink"));
    QVERIFY(doc.saveQInk(fileName));
    QVERIFY(pdfEntries(savedEntries(fileName)).isEmpty());
}

void TestFileFormat::copiedPagePictureShowsThePdf()
{
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300), QRectF(20, 200, 40, 40))}));
    const std::unique_ptr<QMimeData> data(QInkDoc::Clipboard::pageData(pageOn(opened, 0)));
    const QImage picture = qvariant_cast<QImage>(data->imageData());
    QCOMPARE(picture.size(), QSize(200, 300));
    const QRgb square = picture.pixel(40, 80);
    QVERIFY(qRed(square) > 200 && qGreen(square) < 80 && qBlue(square) < 80);
    const QRgb paper = picture.pixel(150, 250);
    QVERIFY(qRed(paper) > 240 && qGreen(paper) > 240 && qBlue(paper) > 240);
}

// Other programs paste the picture: what was written on the page is in it.
void TestFileFormat::copiedPagePictureShowsTheNotes()
{
    QInkDoc::Page page;
    page.setWidth(200);
    page.setHeight(300);
    page.appendElement(blackLine());
    const std::unique_ptr<QMimeData> data(QInkDoc::Clipboard::pageData(page));
    const QImage picture = qvariant_cast<QImage>(data->imageData());
    QCOMPARE(picture.size(), QSize(200, 300));
    QVERIFY(isBlack(picture.pixel(70, 60)));
    QVERIFY(isWhite(picture.pixel(70, 80)));
}

// The notes are laid over a PDF page as Qt compressed them: the same bytes, compressed once.
void TestFileFormat::exportedNotesAreCompressedOnce()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300))}));
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    doc.pages.edit(0).appendElement(blackLine());
    const std::optional<QByteArray> notes = QInkDoc::PdfExport::notesOf(doc);
    QVERIFY(notes);
    QPDF notesPdf;
    notesPdf.processMemoryFile("notes", notes->constData(), size_t(notes->size()));
    QPDFObjectHandle contents = QPDFPageDocumentHelper(notesPdf).getAllPages().at(0).getObjectHandle().getKey("/Contents");
    if (contents.isArray()) {
        QCOMPARE(contents.getArrayNItems(), 1);
        contents = contents.getArrayItem(0);
    }
    const auto [qtBytes, qtFilter] = rawStream(contents);
    QCOMPARE(qtFilter, QByteArray("/FlateDecode"));

    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QString error;
    // qpdf at another level than Qt's, so that notes compressed again would show.
    Pl_Flate::setCompressionLevel(1);
    const bool written = QInkDoc::PdfExport::write(doc, out, &error);
    Pl_Flate::setCompressionLevel(-1);
    QVERIFY2(written, qPrintable(error));
    QPDF exported;
    exported.processFile(qPrintable(out));
    QPDFObjectHandle xobjects = QPDFPageDocumentHelper(exported).getAllPages().at(0).getObjectHandle().getKey("/Resources").getKey("/XObject");
    QVERIFY(xobjects.isDictionary());
    std::optional<QPDFObjectHandle> form;
    for (const std::string &key : xobjects.getKeys()) {
        if (QByteArray::fromStdString(key).startsWith("/QInkNotes")) {
            form = xobjects.getKey(key);
        }
    }
    QVERIFY(form && form->isStream());
    const auto [formBytes, formFilter] = rawStream(*form);
    QCOMPARE(formFilter, QByteArray("/FlateDecode"));
    QVERIFY(formBytes == qtBytes);
}

// Laid over as Qt compressed them, the notes look as when qpdf compressed them again.
void TestFileFormat::exportedPdfPagesLookTheSame()
{
    QTemporaryDir dir;
    PdfFixtures::Spec turned = pdfPage(QSizeF(200, 300), QRectF(20, 200, 40, 40));
    turned.rotate = 90;
    PdfFixtures::Spec cropped = pdfPage(QSizeF(300, 400));
    cropped.cropBox = QRectF(40, 60, 200, 250);
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300), QRectF(20, 200, 40, 40)), turned, cropped}));
    const Document doc = pagesOfEveryKindToExport(opened);
    const QString again = dir.filePath(QStringLiteral("again.pdf"));
    const QString raw = dir.filePath(QStringLiteral("raw.pdf"));
    QString error;
    QInkDoc::PdfExport::setRawNotesForTests(false);
    QVERIFY2(QInkDoc::PdfExport::write(doc, again, &error), qPrintable(error));
    QInkDoc::PdfExport::setRawNotesForTests(true);
    QVERIFY2(QInkDoc::PdfExport::write(doc, raw, &error), qPrintable(error));
    for (int i = 0; i < int(doc.pages.size()); ++i) {
        const QImage expected = exportedPage(again, i);
        QVERIFY(!expected.isNull());
        QVERIFY2(exportedPage(raw, i) == expected, qPrintable(QString::number(i)));
    }
}

// Drawn in pieces on threads, the notes make the same export as drawn in one.
void TestFileFormat::pdfExportOnThreadsMatchesOneThread()
{
    QTemporaryDir dir;
    PdfFixtures::Spec turned = pdfPage(QSizeF(200, 300), QRectF(20, 200, 40, 40));
    turned.rotate = 90;
    const QInkDoc::Pdf::OpenedFile opened =
        openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300), QRectF(20, 200, 40, 40)), turned, pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    const QString one = dir.filePath(QStringLiteral("one.pdf"));
    const QString pieces = dir.filePath(QStringLiteral("pieces.pdf"));
    QString error;
    QInkDoc::PdfExport::setPagesPerPieceForTests(100000);
    QVERIFY2(QInkDoc::PdfExport::write(doc, one, &error), qPrintable(error));
    QInkDoc::PdfExport::setPagesPerPieceForTests(17);
    QVERIFY2(QInkDoc::PdfExport::write(doc, pieces, &error), qPrintable(error));
    const std::unique_ptr<Poppler::Document> exported = Poppler::Document::load(pieces);
    QVERIFY(exported);
    QCOMPARE(exported->numPages(), 450);
    // Each page either side of where pieces meet, and every fifth.
    for (int i = 0; i < 450; ++i) {
        if (i % 17 != 0 && i % 17 != 16 && i % 5 != 0) {
            continue;
        }
        const QImage expected = exportedPage(one, i);
        QVERIFY(!expected.isNull());
        QVERIFY2(exportedPage(pieces, i) == expected, qPrintable(QString::number(i)));
    }
}

// Cancelled, an export writes nothing, and leaves nothing behind.
void TestFileFormat::pdfExportCancelsWithoutAFile()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    QInkDoc::PdfExport::setPagesPerPieceForTests(17);
    for (const int at : {0, 30, 80}) {
        QInkDoc::LoadProgress progress;
        progress.onPercent = [&progress, at](int percent) {
            if (percent >= at) {
                progress.cancel();
            }
        };
        const QString out = dir.filePath(QStringLiteral("out.pdf"));
        QString error;
        QVERIFY(!QInkDoc::PdfExport::write(doc, out, &error, &progress));
        QVERIFY(!QFileInfo::exists(out));
        QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries), QStringList());
    }
}

// An export reports how far it has come, rising to 100.
void TestFileFormat::pdfExportReportsProgress()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    QInkDoc::PdfExport::setPagesPerPieceForTests(17);
    QInkDoc::LoadProgress progress;
    QList<int> percents;
    progress.onPercent = [&percents](int percent) {
        percents.append(percent);
    };
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, dir.filePath(QStringLiteral("out.pdf")), &error, &progress), qPrintable(error));
    QVERIFY2(percents.size() >= 3, qPrintable(QString::number(percents.size())));
    for (qsizetype i = 1; i < percents.size(); ++i) {
        QVERIFY(percents.at(i) > percents.at(i - 1));
    }
    QCOMPARE(percents.last(), 100);
}

// The PDF's own text stays text in the export.
void TestFileFormat::exportKeepsThePdfsText()
{
    QTemporaryDir dir;
    PdfFixtures::Spec spec = pdfPage(QSizeF(200, 300));
    spec.text = QStringLiteral("Hello");
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({spec}));
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    doc.pages.edit(0).appendElement(blackLine());
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error), qPrintable(error));
    const std::unique_ptr<Poppler::Document> exported = Poppler::Document::load(out);
    QVERIFY(exported);
    QCOMPARE(exported->numPages(), 1);
    QVERIFY2(exported->page(0)->text(QRectF()).contains(QStringLiteral("Hello")), qPrintable(exported->page(0)->text(QRectF())));
}

// The notes land where they were written: on an upright page, a page turned by /Rotate, a page
// whose crop box is not at the media box's corner, and one whose crop box is larger than its media
// box (shown, as PDF readers show it, at the media box).
void TestFileFormat::exportPutsNotesWhereWritten()
{
    QTemporaryDir dir;
    PdfFixtures::Spec upright = pdfPage(QSizeF(200, 300));
    PdfFixtures::Spec turned = pdfPage(QSizeF(200, 300));
    turned.rotate = 90;
    PdfFixtures::Spec cropped = pdfPage(QSizeF(300, 400));
    cropped.cropBox = QRectF(40, 60, 200, 250);
    PdfFixtures::Spec both = pdfPage(QSizeF(300, 400));
    both.cropBox = QRectF(40, 60, 200, 250);
    both.rotate = 270;
    PdfFixtures::Spec oversized = pdfPage(QSizeF(200, 300));
    oversized.cropBox = QRectF(-20, -20, 240, 360);
    // Pages whose own drawing ends with a matrix, or a clip and a colour, still set.
    PdfFixtures::Spec leavesMatrix = pdfPage(QSizeF(200, 300));
    leavesMatrix.lastOfContent = "1.5 0 0 1.5 30 40 cm\n";
    PdfFixtures::Spec leavesClip = pdfPage(QSizeF(200, 300));
    leavesClip.lastOfContent = "0 0 20 20 re W n 1 0 0 rg 1 0 0 RG\n";
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({upright, turned, cropped, both, oversized, leavesMatrix, leavesClip}));
    Document doc;
    doc.pages.clear();
    for (int i = 0; i < 7; ++i) {
        doc.pages.push_back(pageOn(opened, i));
        doc.pages.editBack().appendElement(blackLine());
    }
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error), qPrintable(error));
    QCOMPARE(doc.pages[4].width(), 200.0);
    for (int i = 0; i < 7; ++i) {
        const QImage page = exportedPage(out, i);
        QVERIFY(!page.isNull());
        QCOMPARE(page.size(), QSizeF(doc.pages[size_t(i)].width(), doc.pages[size_t(i)].height()).toSize());
        QVERIFY2(isBlack(page.pixel(70, 60)), qPrintable(QString::number(i)));
        QVERIFY2(isBlack(page.pixel(43, 60)) && isBlack(page.pixel(97, 60)), qPrintable(QString::number(i)));
        QVERIFY2(isWhite(page.pixel(70, 70)) && isWhite(page.pixel(70, 50)), qPrintable(QString::number(i)));
        QVERIFY2(isWhite(page.pixel(34, 60)) && isWhite(page.pixel(106, 60)), qPrintable(QString::number(i)));
    }
}

// PDF pages of two PDFs and plain pages, one PDF page twice: the export has them all, in order,
// at their sizes.
void TestFileFormat::exportKeepsPageSizesAndOrder()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile first = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 200))}));
    const QInkDoc::Pdf::OpenedFile second = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(500, 250))}));
    Document doc;
    doc.pages.clear();
    doc.pages.push_back(pageOn(first, 0));
    QInkDoc::Page plain;
    plain.setWidth(400);
    plain.setHeight(320);
    plain.appendElement(blackLine());
    doc.pages.push_back(plain);
    doc.pages.push_back(pageOn(second, 0));
    doc.pages.push_back(pageOn(first, 1));
    doc.pages.push_back(pageOn(first, 0));
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error), qPrintable(error));
    QFile file(out);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QInkDoc::Pdf::Opened exported = QInkDoc::Pdf::inspect(file.readAll());
    QCOMPARE(exported.status, QInkDoc::Pdf::OpenStatus::Ok);
    const std::vector<QSizeF> expected{QSizeF(200, 300), QSizeF(400, 320), QSizeF(500, 250), QSizeF(300, 200), QSizeF(200, 300)};
    QCOMPARE(exported.pageSizes, expected);
    QVERIFY(isBlack(exportedPage(out, 1).pixel(70, 60)));
}

// The PDF's annotations stay, each page with its own, also where one PDF page shows twice.
void TestFileFormat::exportKeepsAnnotations()
{
    QTemporaryDir dir;
    PdfFixtures::Spec spec = pdfPage(QSizeF(200, 300));
    spec.annotation = QRectF(120, 20, 40, 40);
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({spec}));
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    doc.pages.push_back(pageOn(opened, 0));
    doc.pages.edit(1).appendElement(blackLine());
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error), qPrintable(error));
    const std::unique_ptr<Poppler::Document> exported = Poppler::Document::load(out);
    QVERIFY(exported);
    QCOMPARE(exported->numPages(), 2);
    for (int i = 0; i < 2; ++i) {
        const std::vector<std::unique_ptr<Poppler::Annotation>> annotations = exported->page(i)->annotations();
        QCOMPARE(annotations.size(), size_t(1));
        const QRgb pixel = exportedPage(out, i).pixel(140, 260);
        QVERIFY2(qGreen(pixel) > 100 && qRed(pixel) < 80, qPrintable(QString::number(pixel, 16)));
    }
}

// Exported from a protected PDF, the export is protected by the same password.
void TestFileFormat::exportOfAProtectedPdfIsProtected()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300))}, "pa55"), [](const QString &, bool) {
        return std::optional<QByteArray>("pa55");
    });
    QVERIFY(opened.source);
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    doc.pages.edit(0).appendElement(blackLine());
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error), qPrintable(error));
    QFile file(out);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray data = file.readAll();
    QVERIFY(!data.contains("pa55"));
    QCOMPARE(QInkDoc::Pdf::inspect(data).status, QInkDoc::Pdf::OpenStatus::NeedsPassword);
    QCOMPARE(QInkDoc::Pdf::inspect(data, "pa55").status, QInkDoc::Pdf::OpenStatus::Ok);
    QVERIFY(isBlack(exportedPage(out, 0, "pa55").pixel(70, 60)));
}

// Exported over the PDF it came from: the file is replaced, and the document, which holds the
// PDF's bytes, is as it was.
void TestFileFormat::exportOverTheOriginalPdf()
{
    QTemporaryDir dir;
    const QString pdf = dir.filePath(QStringLiteral("lecture.pdf"));
    const QByteArray original = PdfFixtures::pages({pdfPage(QSizeF(200, 300), QRectF(20, 200, 40, 40))});
    QVERIFY(PdfFixtures::write(pdf, original));
    const QInkDoc::Pdf::OpenedFile opened = QInkDoc::Pdf::openFile(pdf, {});
    QVERIFY(opened.source);
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    doc.pages.edit(0).appendElement(blackLine());
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, pdf, &error), qPrintable(error));
    QFile file(pdf);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll() != original);
    const QImage page = exportedPage(pdf, 0);
    QVERIFY(isBlack(page.pixel(70, 60)));
    QCOMPARE(QColor(page.pixel(40, 80)), QColor(Qt::red));
    QCOMPARE(doc.pages[0].pdf()->data, original);
}

// An export that cannot be written, into a folder made read-only, leaves no file and no
// temporary file behind.
void TestFileFormat::pdfExportFailureLeavesNoFile()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    QTemporaryDir dir;
    const QString locked = dir.filePath(QStringLiteral("locked"));
    QVERIFY(QDir().mkpath(locked));
    QVERIFY(QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    auto unlock = qScopeGuard([&locked] {
        QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    });
    if (canWriteInto(locked)) {
        QSKIP("folder permissions do not stop root from writing");
    }
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300))}));
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    doc.pages.edit(0).appendElement(blackLine());
    QString error;
    QVERIFY(!QInkDoc::PdfExport::write(doc, locked + QStringLiteral("/out.pdf"), &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(QDir(locked).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList());
#endif
}

// An export whose last bytes cannot be written, as on a full disk, says so and leaves nothing: one
// this small stays in the file's buffer until then.
void TestFileFormat::exportWhoseLastWriteFailsSaysSo()
{
#ifdef Q_OS_WIN
    QSKIP("needs a limit on the size of files, which Windows does not have");
#else
    QTemporaryDir dir;
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    Document doc;
    doc.pages.edit(0).appendElement(blackLine());
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error), qPrintable(error));
    const qint64 size = QFileInfo(out).size();
    QVERIFY2(size > 64 && size < 16384, qPrintable(QString::number(size)));
    QVERIFY(QFile::remove(out));

    bool written = true;
    {
        // The warning logged meanwhile would go to the test's log, a file as well.
        const QtMessageHandler handler = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) { });
        const auto logAgain = qScopeGuard([handler] {
            qInstallMessageHandler(handler);
        });
        const FileSizeLimit limit(64);
        written = QInkDoc::PdfExport::write(doc, out, &error);
    }
    QVERIFY(!written);
    QVERIFY(!error.isEmpty());
    QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden), QStringList());
#endif
}

// An export in place that cannot be written whole leaves the PDF that was there.
void TestFileFormat::failedExportInPlaceKeepsTheFile()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    const LockedFolder locked("the PDF exported before");
    QVERIFY(locked.isReady());
    if (canWriteInto(locked.path())) {
        QSKIP("folder permissions do not stop root from writing");
    }
    Document doc;
    doc.pages.edit(0).appendElement(blackLine());
    QString error;
    {
        // The warning logged meanwhile would go to the test's log, a file as well.
        const QtMessageHandler handler = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) { });
        const auto logAgain = qScopeGuard([handler] {
            qInstallMessageHandler(handler);
        });
        const FileSizeLimit limit(64);
        QVERIFY(!QInkDoc::PdfExport::write(doc, locked.file(), &error));
    }
    QVERIFY(!error.isEmpty());
    QCOMPARE(contentOf(locked.file()), QByteArray("the PDF exported before"));
    // With room it is written, whole.
    QVERIFY2(QInkDoc::PdfExport::write(doc, locked.file(), &error), qPrintable(error));
    QVERIFY(isBlack(exportedPage(locked.file(), 0).pixel(70, 60)));
#endif
}

// Drawn in pieces, the same picture on many pages is still stored once, as one piece stores it.
void TestFileFormat::exportedPicturesAreStoredOnce()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    const QString one = dir.filePath(QStringLiteral("one.pdf"));
    const QString pieces = dir.filePath(QStringLiteral("pieces.pdf"));
    QString error;
    QInkDoc::PdfExport::setPagesPerPieceForTests(100000);
    QVERIFY2(QInkDoc::PdfExport::write(doc, one, &error), qPrintable(error));
    QInkDoc::PdfExport::setPagesPerPieceForTests(17);
    QVERIFY2(QInkDoc::PdfExport::write(doc, pieces, &error), qPrintable(error));
    const int inOne = picturesAndFonts(one).first;
    const int inPieces = picturesAndFonts(pieces).first;
    QVERIFY(inOne > 0);
    QVERIFY2(inPieces <= inOne, qPrintable(QStringLiteral("%1 pictures, %2 in one piece").arg(inPieces).arg(inOne)));
}

// Without threads (ReadThreads::setEnabled(false)) the notes are drawn as one piece.
void TestFileFormat::pdfExportWithoutThreadsIsOnePiece()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    const QString one = dir.filePath(QStringLiteral("one.pdf"));
    const QString unthreaded = dir.filePath(QStringLiteral("unthreaded.pdf"));
    QString error;
    QInkDoc::PdfExport::setPagesPerPieceForTests(100000);
    QVERIFY2(QInkDoc::PdfExport::write(doc, one, &error), qPrintable(error));
    QInkDoc::PdfExport::setPagesPerPieceForTests(17);
    QInkDoc::ReadThreads::setEnabled(false);
    QVERIFY2(QInkDoc::PdfExport::write(doc, unthreaded, &error), qPrintable(error));
    QCOMPARE(picturesAndFonts(unthreaded), picturesAndFonts(one));
}

// 100 is reported once the file is there, complete.
void TestFileFormat::pdfExportIsCompleteAtItsEnd()
{
    QTemporaryDir dir;
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    QInkDoc::LoadProgress progress;
    std::optional<bool> thereAt100;
    progress.onPercent = [&thereAt100, &out](int percent) {
        if (percent == 100 && !thereAt100) {
            thereAt100 = QFileInfo::exists(out);
        }
    };
    QString error;
    QVERIFY2(QInkDoc::PdfExport::write(doc, out, &error, &progress), qPrintable(error));
    QCOMPARE(thereAt100, std::optional<bool>(true));
}

// Cancelled before qpdf writes, an export leaves the file of that name as it was, also where it
// would be written in place (a folder read-only but for the file).
void TestFileFormat::cancelledExportLeavesTheFileAsItWas()
{
#ifdef Q_OS_WIN
    QSKIP("folder permissions do not stop writing on Windows");
#else
    QTemporaryDir dir;
    const QString locked = dir.filePath(QStringLiteral("locked"));
    QVERIFY(QDir().mkpath(locked));
    const QString out = locked + QStringLiteral("/out.pdf");
    QVERIFY(PdfFixtures::write(out, QByteArray("the PDF exported before")));
    QVERIFY(QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    auto unlock = qScopeGuard([&locked] {
        QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    });
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(PdfFixtures::pages({pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(200, 300)), pdfPage(QSizeF(300, 400))}));
    const Document doc = manyPagesToExport(opened);
    QInkDoc::PdfExport::setPagesPerPieceForTests(17);
    QInkDoc::LoadProgress progress;
    progress.onPercent = [&progress](int percent) {
        if (percent > 60) { // laying the notes over the PDF's pages
            progress.cancel();
        }
    };
    QString error;
    QVERIFY(!QInkDoc::PdfExport::write(doc, out, &error, &progress));
    QFile kept(out);
    QVERIFY(kept.open(QIODevice::ReadOnly));
    QCOMPARE(kept.readAll(), QByteArray("the PDF exported before"));
#endif
}

// Text copied onto many pages, its font shared, is drawn by many threads at once: it exports as
// on one thread.
void TestFileFormat::textSharedByManyPagesExportsOnThreads()
{
    QTemporaryDir dir;
    QInkDoc::Text text;
    text.m_text = QStringLiteral("The same title on every page");
    text.m_font.setPointSizeF(18);
    text.m_transform = QTransform::fromTranslate(20, 40);
    Document doc;
    doc.pages.clear();
    QInkDoc::Page page;
    page.appendElement(text.clone());
    for (int i = 0; i < 2000; ++i) {
        doc.pages.push_back(page);
    }
    const QString one = dir.filePath(QStringLiteral("one.pdf"));
    QString error;
    QInkDoc::PdfExport::setPagesPerPieceForTests(100000);
    QVERIFY2(QInkDoc::PdfExport::write(doc, one, &error), qPrintable(error));
    const QImage expected = exportedPage(one, 0);
    QInkDoc::PdfExport::setPagesPerPieceForTests(1);
    for (int run = 0; run < 3; ++run) {
        const QString pieces = dir.filePath(QStringLiteral("pieces.pdf"));
        QVERIFY2(QInkDoc::PdfExport::write(doc, pieces, &error), qPrintable(error));
        QVERIFY(exportedPage(pieces, 1999) == expected);
    }
}

void TestFileFormat::failedExportReturnsAnError()
{
    QTemporaryDir dir;
    const QString out = dir.filePath(QStringLiteral("missing/out.pdf"));
    Document doc;
    QString error;
    QVERIFY(!QInkDoc::PdfExport::write(doc, out, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!QFile::exists(out));
}

namespace SizeLimit = QInkDoc::SizeLimit;

void TestFileFormat::cleanup()
{
    SizeLimit::setMachineMemoryForTests(0);
    SizeLimit::setAskAboveForTests(0);
    QInkDoc::ReadThreads::setPieceBytes(0);
    QInkDoc::ReadThreads::setEnabled(true);
    QInkDoc::PdfExport::setRawNotesForTests(true);
    QInkDoc::PdfExport::setPagesPerPieceForTests(0);
}

// What a document needs in memory: its page XML seven times over, the rest as it is.
void TestFileFormat::estimateIsSevenTimesXmlPlusOther()
{
    const SizeLimit::Size size{100, 50};
    QCOMPARE(size.needed(), qint64(750));
    QCOMPARE(size.unpacked(), qint64(150));
}

// Up to the question's size it opens; past it, it asks; past half the memory, it stops.
void TestFileFormat::verdictOpenAskStop()
{
    SizeLimit::setMachineMemoryForTests(qint64(16) << 30);
    SizeLimit::setAskAboveForTests(1000);
    QCOMPARE(SizeLimit::stopAbove(), qint64(8) << 30);
    QCOMPARE(SizeLimit::verdict({100, 0}), SizeLimit::Verdict::Open);
    QCOMPARE(SizeLimit::verdict({1001, 0}), SizeLimit::Verdict::Ask);
    QCOMPARE(SizeLimit::verdict({0, (qint64(8) << 30) + 1}), SizeLimit::Verdict::Stop);
}

// On a small machine the stop comes before the question: no question, only the stop.
void TestFileFormat::stopBeforeAsk()
{
    SizeLimit::setMachineMemoryForTests(qint64(1) << 30);
    QCOMPARE(SizeLimit::askAbove(), SizeLimit::DefaultAskAbove);
    QCOMPARE(SizeLimit::verdict({qint64(100) << 20, 0}), SizeLimit::Verdict::Stop);
}

void TestFileFormat::machineMemoryIsReal()
{
    QVERIFY(SizeLimit::machineMemory() > 0);
    SizeLimit::setMachineMemoryForTests(12345);
    QCOMPARE(SizeLimit::machineMemory(), qint64(12345));
}

// Past the question's size the gate asks once a document, however often it is asked.
void TestFileFormat::gateAsksOnce()
{
    SizeLimit::setMachineMemoryForTests(qint64(16) << 30);
    SizeLimit::setAskAboveForTests(1000);
    QInkDoc::LoadProgress progress;
    int asked = 0;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        ++asked;
        return true;
    };
    SizeLimit::Gate gate(&progress);
    QVERIFY(gate.allow({500, 0}));
    QCOMPARE(asked, 0);
    QVERIFY(gate.allow({2000, 0}));
    QVERIFY(gate.allow({3000, 0}));
    QCOMPARE(asked, 1);
    QVERIFY(!progress.cancelled());
    QCOMPARE(progress.measured, std::optional<SizeLimit::Size>(SizeLimit::Size{3000, 0}));
}

// Nobody to ask is a No: past the question's size the document is not opened, as on Cancel.
void TestFileFormat::gateNoCallbackRefusesAsk()
{
    SizeLimit::setMachineMemoryForTests(qint64(16) << 30);
    SizeLimit::setAskAboveForTests(1000);
    QInkDoc::LoadProgress progress;
    SizeLimit::Gate gate(&progress);
    QVERIFY(!gate.allow({2000, 0}));
    QVERIFY(progress.cancelled());
    QVERIFY(!progress.stoppedForSize);
    QVERIFY(!SizeLimit::Gate(nullptr).allow({2000, 0}));
    QVERIFY(SizeLimit::Gate(nullptr).allow({500, 0}));
}

// Past the stop nothing is asked: the reading stops, and says why.
void TestFileFormat::gateStopSetsStoppedForSize()
{
    SizeLimit::setMachineMemoryForTests(qint64(2) << 30);
    QInkDoc::LoadProgress progress;
    bool asked = false;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        asked = true;
        return true;
    };
    const SizeLimit::Size size{qint64(200) << 20, 0};
    QVERIFY(!SizeLimit::Gate(&progress).allow(size));
    QVERIFY(!asked);
    QVERIFY(progress.stoppedForSize);
    QCOMPARE(progress.measured, std::optional<SizeLimit::Size>(size));
}

namespace
{

// A .qink with a few strokes on its page, in dir; its page XML's listed size in xmlSize.
QString writtenQink(const QTemporaryDir &dir, qint64 *xmlSize = nullptr)
{
    Document doc;
    for (int i = 0; i < 20; ++i) {
        Stroke stroke;
        stroke.penWidth = 1.41;
        stroke.points = {QPointF(i, 0), QPointF(i, 100)};
        stroke.pressures = {1.0, 1.0};
        doc.pages.edit(0).appendElement(std::make_unique<Stroke>(stroke));
    }
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    const std::optional<QByteArray> archive = qinkFileData(doc);
    if (archive) {
        QFile file(fileName);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(*archive);
        }
        if (xmlSize) {
            *xmlSize = QInkDoc::Container::Reader::open(*archive)->listedSize().xml;
        }
    }
    return fileName;
}

}

void TestFileFormat::smallQinkOpensWithoutAsking()
{
    QTemporaryDir dir;
    const QString fileName = writtenQink(dir);
    QInkDoc::LoadProgress progress;
    bool asked = false;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        asked = true;
        return false;
    };
    Document doc;
    QVERIFY(doc.loadQInk(fileName, {}, &progress));
    QVERIFY(!asked);
    QVERIFY(progress.measured);
}

// Past the question's size, opening asks before anything is unpacked, with the archive's sizes.
void TestFileFormat::largeQinkAsksAndOpensOnYes()
{
    QTemporaryDir dir;
    qint64 xmlSize = 0;
    const QString fileName = writtenQink(dir, &xmlSize);
    SizeLimit::setAskAboveForTests(100);
    QInkDoc::LoadProgress progress;
    std::optional<SizeLimit::Size> asked;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &size) {
        asked = size;
        return true;
    };
    Document doc;
    QVERIFY(doc.loadQInk(fileName, {}, &progress));
    QVERIFY(asked);
    QCOMPARE(asked->xml, xmlSize);
    QCOMPARE(doc.pages[0].elements().size(), size_t(20));
}

// A No leaves the document as it was, as Cancel does.
void TestFileFormat::largeQinkNotOpenedOnNo()
{
    QTemporaryDir dir;
    const QString fileName = writtenQink(dir);
    SizeLimit::setAskAboveForTests(100);
    QInkDoc::LoadProgress progress;
    progress.askToOpenLarge = [](const SizeLimit::Size &) {
        return false;
    };
    Document doc;
    QVERIFY(!doc.loadQInk(fileName, {}, &progress));
    QVERIFY(progress.cancelled());
    QVERIFY(!progress.stoppedForSize);
    QCOMPARE(doc.pages.size(), size_t(1));
    QVERIFY(doc.pages[0].elements().empty());
}

// Nobody to ask, as for the side panel's saved drawings: past the question's size, not opened.
void TestFileFormat::largeQinkNoCallbackNotOpened()
{
    QTemporaryDir dir;
    const QString fileName = writtenQink(dir);
    SizeLimit::setAskAboveForTests(100);
    QInkDoc::LoadProgress progress;
    Document doc;
    QVERIFY(!doc.loadQInk(fileName, {}, &progress));
    Document without;
    QVERIFY(!without.loadQInk(fileName));
}

// Past the stop nothing is asked: the document is not opened, and the progress says why.
void TestFileFormat::tooLargeQinkStopsWithoutAsking()
{
    QTemporaryDir dir;
    const QString fileName = writtenQink(dir);
    SizeLimit::setMachineMemoryForTests(2);
    QInkDoc::LoadProgress progress;
    bool asked = false;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        asked = true;
        return true;
    };
    Document doc;
    QVERIFY(!doc.loadQInk(fileName, {}, &progress));
    QVERIFY(!asked);
    QVERIFY(progress.stoppedForSize);
    QVERIFY(doc.pages[0].elements().empty());
}

// The PDFs kept beside a file, as recovery copies keep them, count in its one estimate.
void TestFileFormat::besidePdfsCount()
{
    QTemporaryDir dir;
    const QByteArray data = PdfFixtures::pages({pdfPage(QSizeF(200, 300))});
    const QInkDoc::Pdf::OpenedFile opened = openedPdf(data);
    Document doc;
    doc.pages.edit(0) = pageOn(opened, 0);
    QInkDoc::PdfEntries beside;
    const std::optional<QByteArray> archive = qinkFileData(doc, QInkDoc::PdfStorage::Beside, &beside);
    QVERIFY(archive);
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    writeFile(fileName, *archive);
    QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("notes.pdfs"))));
    writeFile(dir.filePath(QStringLiteral("notes.pdfs/")) + QFileInfo(opened.source->entryName).fileName(), data);

    const qint64 listed = QInkDoc::Container::Reader::open(*archive)->listedSize().needed();
    // The archive alone is within the stop; with its PDF it is past it.
    SizeLimit::setMachineMemoryForTests(2 * (listed + data.size() / 2));
    QInkDoc::LoadProgress progress;
    bool asked = false;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        asked = true;
        return true;
    };
    Document loaded;
    QVERIFY(!loaded.loadQInk(fileName, {}, &progress));
    QVERIFY(!asked);
    QVERIFY(progress.stoppedForSize);
    QCOMPARE(progress.measured->other - QInkDoc::Container::Reader::open(*archive)->listedSize().other, qint64(data.size()));
}

namespace
{

// The page XML of a document of a few strokes, as files before the ZIP container held it.
QByteArray strokesXml()
{
    Document doc;
    for (int i = 0; i < 20; ++i) {
        Stroke stroke;
        stroke.penWidth = 1.41;
        stroke.points = {QPointF(i, 0), QPointF(i, 100)};
        stroke.pressures = {1.0, 1.0};
        doc.pages.edit(0).appendElement(std::make_unique<Stroke>(stroke));
    }
    return doc.toQInkXml();
}

std::optional<SizeLimit::Size> askedWhenLoading(const QString &fileName)
{
    SizeLimit::setAskAboveForTests(100);
    QInkDoc::LoadProgress progress;
    std::optional<SizeLimit::Size> asked;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &size) {
        asked = size;
        return false;
    };
    Document doc;
    if (doc.loadQInk(fileName, {}, &progress) || !progress.cancelled()) {
        return std::nullopt;
    }
    return asked;
}

}

// A gzipped .qink from before the container counts its XML while unpacking, and asks.
void TestFileFormat::largeOldGzipQinkAsks()
{
    QTemporaryDir dir;
    const QByteArray xml = strokesXml();
    const QString fileName = dir.filePath(QStringLiteral("old.qink"));
    QVERIFY(QInkDoc::writeGzipFile(fileName, xml));
    QCOMPARE(askedWhenLoading(fileName), std::optional<SizeLimit::Size>(SizeLimit::Size{xml.size(), 0}));
}

// A .qink of plain XML counts at its size.
void TestFileFormat::largePlainXmlQinkAsks()
{
    QTemporaryDir dir;
    const QByteArray xml = strokesXml();
    const QString fileName = dir.filePath(QStringLiteral("plain.qink"));
    writeFile(fileName, xml);
    QCOMPARE(askedWhenLoading(fileName), std::optional<SizeLimit::Size>(SizeLimit::Size{xml.size(), 0}));
}

// A file whose size alone is past the stop is stopped before it is read into memory.
void TestFileFormat::fileTooLargeStopsBeforeReading()
{
    QTemporaryDir dir;
    const QString fileName = writtenQink(dir);
    const qint64 fileSize = QFileInfo(fileName).size();
    SizeLimit::setMachineMemoryForTests(fileSize); // the stop: half the file
    QInkDoc::LoadProgress progress;
    Document doc;
    QVERIFY(!doc.loadQInk(fileName, {}, &progress));
    QVERIFY(progress.stoppedForSize);
    QCOMPARE(progress.measured, std::optional<SizeLimit::Size>(SizeLimit::Size{0, fileSize}));
}

void TestFileFormat::textIsKeptAsXmlCanHoldIt_data()
{
    QTest::addColumn<QString>("pasted");
    QTest::addColumn<QString>("kept");
    const auto with = [](char16_t character) {
        return QStringLiteral("a") + QChar(character) + QStringLiteral("b");
    };
    const QString lines = QStringLiteral("a\nb");
    const QString joined = QStringLiteral("ab");
    QTest::newRow("line feed") << lines << lines;
    QTest::newRow("tab") << with(u'\t') << with(u'\t');
    QTest::newRow("carriage return") << with(u'\r') << lines;
    QTest::newRow("Windows line end") << QStringLiteral("a\r\nb") << lines;
    QTest::newRow("vertical tab") << with(0x0b) << lines; // PowerPoint's line break
    QTest::newRow("form feed") << with(0x0c) << lines;
    QTest::newRow("NUL") << with(0) << joined;
    QTest::newRow("U+0001") << with(1) << joined;
    QTest::newRow("backspace") << with(8) << joined;
    QTest::newRow("escape") << with(0x1b) << joined;
    QTest::newRow("U+001F") << with(0x1f) << joined;
    QTest::newRow("U+007F") << with(0x7f) << with(0x7f);
    QTest::newRow("U+0085") << with(0x85) << with(0x85);
    QTest::newRow("U+FFFD") << with(0xfffd) << with(0xfffd);
    QTest::newRow("U+FFFE") << with(0xfffe) << joined;
    QTest::newRow("U+FFFF") << with(0xffff) << joined;
    QTest::newRow("first half of a pair") << with(0xd83d) << joined;
    QTest::newRow("second half of a pair") << with(0xde00) << joined;
    QTest::newRow("halves the wrong way round") << QStringLiteral("a") + QChar(0xde00) + QChar(0xd83d) + QStringLiteral("b") << joined;
    QTest::newRow("half at the end") << QStringLiteral("ab") + QChar(0xd83d) << joined;
    const QString emoji = QStringLiteral("a") + QChar(0xd83d) + QChar(0xde00) + QStringLiteral("b");
    QTest::newRow("a pair") << emoji << emoji;
}

// Whatever a text holds, the document is saved and exported: a character XML cannot hold is left
// out, or a line break where it broke the line, and never costs the user the document.
void TestFileFormat::textIsKeptAsXmlCanHoldIt()
{
    QFETCH(QString, pasted);
    QFETCH(QString, kept);
    Document doc;
    doc.pages.edit(0).appendElement(blackLine());
    QInkDoc::Text text;
    text.m_text = pasted;
    text.m_color = Qt::black;
    text.m_font = QFont(QStringLiteral("Sans Serif"), 14);
    doc.pages.edit(0).appendElement(text.clone());

    const auto textOf = [](const Document &document) {
        const auto elements = document.pages.at(0).elements();
        const auto *read = elements.size() == 2 ? dynamic_cast<const QInkDoc::Text *>(elements.at(1).get()) : nullptr;
        return read ? read->m_text : QStringLiteral("(no text)");
    };
    QTemporaryDir dir;
    const QString qink = dir.filePath(QStringLiteral("text.qink"));
    QVERIFY(doc.saveQInk(qink));
    Document reloaded;
    QVERIFY(reloaded.loadQInk(qink));
    QCOMPARE(textOf(reloaded), kept);

    const QString xopp = dir.filePath(QStringLiteral("text.xopp"));
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(doc, xopp, losses));
    Document imported;
    QVERIFY(QInkDoc::loadXopp(imported, xopp, losses));
    QCOMPARE(textOf(imported), kept);

    // Pasted as an element of its own, it is so from the start.
    const QInkDoc::Selection selection = QInkDoc::Editor::textSelection(pasted);
    const auto *element = dynamic_cast<const QInkDoc::Text *>(selection.elements().at(0).get());
    QVERIFY(element);
    QCOMPARE(element->m_text, kept);
}

QTEST_MAIN(TestFileFormat)
#include "tst_fileformat.moc"
