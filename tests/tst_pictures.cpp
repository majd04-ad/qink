// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Pictures as a document holds them (ADR 0046): which it reads, how large they may be, and what
// becomes of one that cannot be shown.

#include "core/editing/editor.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/readthreads.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "photofixture.h"
#include "qinkfiledata.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

#include <optional>

using QInkDoc::Document;
using QInkDoc::Image;
namespace SizeLimit = QInkDoc::SizeLimit;

namespace
{

QByteArray encoded(const QImage &image, const char *format)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return data;
}

QImage plain(int width, int height, QImage::Format format = QImage::Format_RGB32)
{
    QImage image(width, height, format);
    image.fill(format == QImage::Format_Mono ? 0u : 0xff3366ccu);
    return image;
}

// A picture whose PNG does not shrink to nothing, so that cut in two it is damaged.
QImage photo()
{
    QImage image(200, 100, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.setPixel(x, y, qRgb((x * 7 + y * 3) % 256, (x * x + y) % 256, (x ^ y) % 256));
        }
    }
    return image;
}

const QByteArray Stroke = "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">1 2 3 4</stroke>";

QByteArray documentXml(const QByteArray &image, int docVersion)
{
    return "<QInk docversion=\"" + QByteArray::number(docVersion) + "\"><page width=\"300\" height=\"200\"><layer>" + image + Stroke
        + "</layer></page><page width=\"300\" height=\"200\"><layer/></page></QInk>";
}

const QByteArray Named = "<image src=\"images/x.png\" matrix=\"0.5 0 0 0 0.5 0 20 30 1\"/>";

QByteArray inlined(const QByteArray &data)
{
    return "<image matrix=\"0.5 0 0 0 0.5 0 20 30 1\">" + data.toBase64() + "</image>";
}

QByteArray archive(const QByteArray &xml, const std::optional<QByteArray> &picture)
{
    std::vector<QInkDoc::Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray("application/x-qink"), false},
                                                   {QStringLiteral("document.xml"), xml, true}};
    if (picture) {
        entries.push_back({QStringLiteral("images/x.png"), *picture, false});
    }
    return QInkDoc::Container::build(entries).value_or(QByteArray());
}

bool writeFile(const QString &name, const QByteArray &data)
{
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString &name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The pictures of a .qink file, by name.
QMap<QString, QByteArray> picturesIn(const QString &fileName)
{
    QMap<QString, QByteArray> pictures;
    const auto reader = QInkDoc::Container::Reader::open(readFile(fileName));
    const QStringList names = reader ? reader->names() : QStringList();
    for (const QString &name : names) {
        if (name.startsWith(QStringLiteral("images/"))) {
            pictures.insert(name, reader->read(name).value_or(QByteArray()));
        }
    }
    return pictures;
}

const Image *firstPicture(const Document &document)
{
    for (const auto &element : document.pages.at(0).elements()) {
        if (const auto *image = dynamic_cast<const Image *>(element.get())) {
            return image;
        }
    }
    return nullptr;
}

QByteArray svg(const QByteArray &inside)
{
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"64\" height=\"64\">" + inside + "</svg>";
}

bool readsSvg()
{
    return QImageReader::supportedImageFormats().contains("svg");
}

// png with another size in its header, as a crafted file may have: 14 GB once decoded.
QByteArray claiming(QByteArray png, QSize size)
{
    constexpr qsizetype Header = 12; // "IHDR", its data, then its checksum
    constexpr qsizetype HeaderSize = 17;
    qToBigEndian<quint32>(size.width(), png.data() + Header + 4);
    qToBigEndian<quint32>(size.height(), png.data() + Header + 8);
    quint32 crc = 0xffffffff;
    for (const char byte : png.sliced(Header, HeaderSize)) {
        crc ^= uchar(byte);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1) ? (crc >> 1) ^ 0xedb88320 : crc >> 1;
        }
    }
    qToBigEndian<quint32>(~crc, png.data() + Header + HeaderSize);
    return png;
}

}

class TestPictures : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void fittedSizeIsWithinTheLimit_data();
    void fittedSizeIsWithinTheLimit();
    void largestPictureIsRead();
    void unreadablePictureIsKept_data();
    void unreadablePictureIsKept();
    void missingPictureKeepsItsName();
    void damagedPictureIsNotSavedOver();
    void placeholderLiesWhereThePictureDid();
    void placeholderGoesOverTheClipboard();
    void pictureTooLargeIsMadeSmallerWhenAdded();
    void droppedPictureIsMadeSmaller();
    void droppedSvgNamingFilesIsNotRead_data();
    void droppedSvgNamingFilesIsNotRead();
    void pictureThatCannotBeWrittenFailsTheSave();
    void pixelsAreCounted_data();
    void pixelsAreCounted();
    void pixelsPastTheMemoryStopReading();
    void aNoStopsEveryThread();
    void clipboardHasALimit();
    void xoppPicturesAreHeldToTheSame();
    void exportedPictureIsWithinTheLimit();
    void exportSaysWhichPicturesItLeavesOut();
};

void TestPictures::cleanup()
{
    SizeLimit::setAskAboveForTests(0);
    SizeLimit::setMachineMemoryForTests(0);
    QInkDoc::ReadThreads::setPieceBytes(0);
    QInkDoc::ReadThreads::setEnabled(true);
}

void TestPictures::fittedSizeIsWithinTheLimit_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QSize>("fitted");
    QTest::newRow("small") << QSize(640, 480) << QSize(640, 480);
    QTest::newRow("the largest") << QSize(8192, 8192) << QSize(8192, 8192);
    QTest::newRow("a pixel more") << QSize(8193, 8192) << QSize(8192, 8191);
    QTest::newRow("a phone's 200 megapixels") << QSize(16320, 12240) << QSize(9459, 7094);
    QTest::newRow("the longest") << QSize(65500, 1000) << QSize(65500, 1000);
    QTest::newRow("too long") << QSize(1000001, 1) << QSize(65500, 1);
    QTest::newRow("too long both ways") << QSize(131000, 131000) << QSize(8192, 8192);
}

void TestPictures::fittedSizeIsWithinTheLimit()
{
    QFETCH(QSize, size);
    QFETCH(QSize, fitted);
    QCOMPARE(Image::fittedSize(size), fitted);
    QVERIFY(Image::fits(fitted));
    QCOMPARE(Image::fits(size), size == fitted);
}

void TestPictures::largestPictureIsRead()
{
    Image image(QPointF(0, 0));
    QVERIFY(image.loadFromData(encoded(plain(8192, 8192, QImage::Format_Mono), "PNG")));
    QVERIFY(!image.loadFromData(encoded(plain(8193, 8192, QImage::Format_Mono), "PNG")));
    QCOMPARE(image.m_image.size(), QSize(8192, 8192)); // as it was
}

void TestPictures::unreadablePictureIsKept_data()
{
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<QString>("suffix");
    const QByteArray png = encoded(photo(), "PNG");
    QTest::newRow("a PNG cut short") << png.first(png.size() / 2) << QStringLiteral(".png");
    QTest::newRow("a PNG past the limit") << encoded(plain(8200, 8200, QImage::Format_Mono), "PNG") << QStringLiteral(".png");
    QTest::newRow("a PNG that says it is huge") << claiming(png, QSize(60000, 60000)) << QStringLiteral(".png");
    QTest::newRow("a JPEG with nothing in it") << QByteArray("\xff\xd8\xff\xe0", 4) << QStringLiteral(".jpg");
    // Formats Qt can read, on some computers: a document holds PNG and JPEG only.
    QTest::newRow("a BMP") << encoded(photo(), "BMP") << QString();
    QTest::newRow("a PPM") << encoded(photo(), "PPM") << QString();
    QTest::newRow("an SVG") << svg("<rect width=\"64\" height=\"64\"/>") << QString();
    QTest::newRow("no picture") << QByteArray("not a picture") << QString();
}

// The document opens with a placeholder in its place, and saved, the file has the data as it came:
// another version, or program, may read it.
void TestPictures::unreadablePictureIsKept()
{
    QFETCH(QByteArray, data);
    QFETCH(QString, suffix);
    QVERIFY(!data.isEmpty());
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("note.qink"));
    QInkDoc::ReadThreads::setPieceBytes(1);
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        for (const bool named : {false, true}) {
            QVERIFY(writeFile(fileName, named ? archive(documentXml(Named, 7), data) : QInkDoc::gzipCompress(documentXml(inlined(data), 5))));
            for (int times = 0; times < 2; ++times) { // as it came, and as QInk wrote it
                Document document;
                QVERIFY(document.loadQInk(fileName));
                QCOMPARE(document.pages.at(0).elements().size(), size_t(2));
                const Image *picture = firstPicture(document);
                QVERIFY(picture);
                QVERIFY(picture->isPlaceholder());
                QCOMPARE(picture->m_transform, QTransform(0.5, 0, 0, 0.5, 20, 30));
                QCOMPARE(document.pagesWithUnreadablePictures(), std::vector<size_t>{1});
                QVERIFY(!document.wouldLoseBySaving());
                QVERIFY(document.saveQInk(fileName));
                QCOMPARE(picturesIn(fileName), (QMap<QString, QByteArray>{{QStringLiteral("images/") + hash + suffix, data}}));
            }
        }
    }
}

// A picture the file names and lacks: nothing is lost by opening the rest, and its name stays.
void TestPictures::missingPictureKeepsItsName()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("note.qink"));
    QVERIFY(writeFile(fileName, archive(documentXml(Named, 8), std::nullopt)));
    for (int times = 0; times < 2; ++times) {
        Document document;
        QVERIFY(document.loadQInk(fileName));
        QVERIFY(firstPicture(document)->isPlaceholder());
        QCOMPARE(document.pagesWithUnreadablePictures(), std::vector<size_t>{1});
        QVERIFY(!document.hasDamagedPicture());
        QVERIFY(!document.wouldLoseBySaving());
        QVERIFY(document.saveQInk(fileName));
        QVERIFY(picturesIn(fileName).isEmpty());
        const auto reader = QInkDoc::Container::Reader::open(readFile(fileName));
        QVERIFY(reader->read(QStringLiteral("document.xml"))->contains("src=\"images/x.png\""));
    }
}

// The data of a picture is in the file but damaged there (its checksum does not match): it cannot be
// written back, so the file is not to be saved over.
void TestPictures::damagedPictureIsNotSavedOver()
{
    const QByteArray png = encoded(photo(), "PNG");
    QByteArray file = archive(documentXml(Named, 8), png);
    const qsizetype at = file.indexOf(png);
    QVERIFY(at > 0);
    file[at + png.size() / 2] = char(~file[at + png.size() / 2]);
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("note.qink"));
    QVERIFY(writeFile(fileName, file));
    Document document;
    QVERIFY(document.loadQInk(fileName));
    QVERIFY(firstPicture(document)->isPlaceholder());
    QVERIFY(document.hasDamagedPicture());
    QVERIFY(document.wouldLoseBySaving());
    QVERIFY(!document.isFromNewerVersion());
    document.savedAsOwn();
    QVERIFY(!document.wouldLoseBySaving());
}

void TestPictures::placeholderLiesWhereThePictureDid()
{
    const QByteArray png = encoded(photo(), "PNG"); // 200 by 100
    Image shown(QPointF(10, 20));
    QVERIFY(shown.loadFromData(png));
    QVERIFY(!shown.isPlaceholder());
    Image placeholder(QPointF(10, 20));
    placeholder.keepUnreadable(png.first(png.size() / 2));
    QCOMPARE(placeholder.size(), QSize(200, 100));
    QCOMPARE(placeholder.boundingRect(), shown.boundingRect());
    // Seen on white and on black, and nowhere else.
    for (const QColor &page : {QColor(Qt::white), QColor(Qt::black)}) {
        QImage canvas(300, 200, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(page);
        QPainter painter(&canvas);
        placeholder.paint(painter, 1.0);
        painter.end();
        QVERIFY(canvas.pixelColor(60, 30) != page);
        QCOMPARE(canvas.pixelColor(5, 5), page);
        QCOMPARE(canvas.pixelColor(215, 125), page);
    }
}

void TestPictures::placeholderGoesOverTheClipboard()
{
    const QByteArray data = "not a picture";
    Image unreadable(QPointF(0, 0));
    unreadable.keepUnreadable(data);
    Image missing(QPointF(300, 0));
    missing.keepMissing(QStringLiteral("images/x.png"));
    QInkDoc::Selection selection;
    selection.appendElement(unreadable.clone());
    selection.appendElement(missing.clone());
    selection.finalize();
    const std::optional<QInkDoc::Selection> pasted = QInkDoc::Clipboard::elements(QInkDoc::Clipboard::elementsXml(selection));
    QVERIFY(pasted);
    QCOMPARE(pasted->elements().size(), size_t(2));
    const auto *first = dynamic_cast<const Image *>(pasted->elements().at(0).get());
    const auto *second = dynamic_cast<const Image *>(pasted->elements().at(1).get());
    QVERIFY(first->isPlaceholder());
    QCOMPARE(first->fileData(), data);
    QVERIFY(second->isPlaceholder());
    QCOMPARE(second->entryName(), QStringLiteral("images/x.png"));
}

// Pasted as pixels, it passes no reader: what is saved must open again.
void TestPictures::pictureTooLargeIsMadeSmallerWhenAdded()
{
    const QImage large = plain(8200, 8200, QImage::Format_Grayscale8);
    QInkDoc::Selection selection = QInkDoc::Editor::imageSelection(large);
    const auto *image = dynamic_cast<const Image *>(selection.elements().at(0).get());
    QCOMPARE(image->m_image.size(), QSize(8192, 8192));
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("large.qink"));
    Document document;
    document.pages.edit(0).appendElement(image->clone());
    QVERIFY(document.saveQInk(fileName));
    Document again;
    QVERIFY(again.loadQInk(fileName));
    QCOMPARE(firstPicture(again)->m_image.size(), QSize(8192, 8192));
}

void TestPictures::droppedPictureIsMadeSmaller()
{
    // A photo stays a JPEG, and as upright as it was: turned a quarter, it is 70 wide.
    const QByteArray photo = jpegWithOrientation(plain(65500, 1100, QImage::Format_Grayscale8), 6);
    Image image(QPointF(0, 0));
    QCOMPARE(image.loadDropped(photo), Image::Loaded::MadeSmaller);
    const QSize size = Image::fittedSize(QSize(65500, 1100));
    QCOMPARE(image.m_image.size(), size);
    QVERIFY(image.m_data.startsWith("\xff\xd8\xff"));
    QCOMPARE(image.boundingRect().size(), QSizeF(size.transposed()));
    Image again(QPointF(0, 0));
    QVERIFY(again.loadFromData(image.fileData()));

    // Another format is written as a PNG, however long it was.
    Image bitmap(QPointF(0, 0));
    QCOMPARE(bitmap.loadDropped(encoded(plain(100001, 1, QImage::Format_Mono), "BMP")), Image::Loaded::MadeSmaller);
    QCOMPARE(bitmap.m_image.size(), QSize(65500, 1));
    QVERIFY(again.loadFromData(bitmap.fileData()));

    Image small(QPointF(0, 0));
    QCOMPARE(small.loadDropped(encoded(plain(20, 10), "BMP")), Image::Loaded::AsItIs);
    QVERIFY(small.fileData().startsWith("\x89PNG"));
    QCOMPARE(small.loadDropped("not a picture"), Image::Loaded::No);
    QCOMPARE(small.m_image.size(), QSize(20, 10));
}

void TestPictures::droppedSvgNamingFilesIsNotRead_data()
{
    QTest::addColumn<QByteArray>("inside");
    QTest::addColumn<bool>("read");
    const QByteArray png = encoded(plain(8, 8), "PNG").toBase64();
    const QByteArray nested = svg("<image href=\"SECRET\" width=\"64\" height=\"64\"/>").toBase64();
    QTest::newRow("shapes") << QByteArray("<defs><g id=\"a\"><rect width=\"9\" height=\"9\"/></g></defs><use xlink:href=\"#a\"/>") << true;
    QTest::newRow("a link") << QByteArray("<a xlink:href=\"https://example.org\"><rect width=\"9\" height=\"9\"/></a>") << true;
    QTest::newRow("a PNG inside") << "<image width=\"8\" height=\"8\" xlink:href=\"data:image/png;base64," + png + "\"/>" << true;
    QTest::newRow("a file") << QByteArray("<image width=\"64\" height=\"64\" xlink:href=\"SECRET\"/>") << false;
    QTest::newRow("a file, as in SVG 2") << QByteArray("<image width=\"64\" height=\"64\" href=\" SECRET\"/>") << false;
    QTest::newRow("a file's address") << QByteArray("<image width=\"64\" height=\"64\" href=\"file://SECRET\"/>") << false;
    QTest::newRow("an SVG inside") << "<image width=\"64\" height=\"64\" href=\"data:image/png;base64," + nested + "\"/>" << false;
    QTest::newRow("a style sheet") << QByteArray("<?xml-stylesheet type=\"text/css\" href=\"SECRET\"?>") << false;
    QTest::newRow("no XML") << QByteArray("<rect") << false;
}

// Dropped on the page by the user, but written by somebody else: a picture of this computer it
// names must not come into the document unseen.
void TestPictures::droppedSvgNamingFilesIsNotRead()
{
    if (!readsSvg()) {
        QSKIP("no SVG plugin here");
    }
    QFETCH(QByteArray, inside);
    QFETCH(bool, read);
    QTemporaryDir home;
    const QString secret = home.filePath(QStringLiteral("private.png"));
    QVERIFY(plain(64, 64).save(secret));
    inside.replace("SECRET", secret.toUtf8());
    for (const QByteArray &file : {svg(inside), QInkDoc::gzipCompress(svg(inside))}) {
        Image image(QPointF(0, 0));
        QCOMPARE(image.loadDropped(file) != Image::Loaded::No, read);
    }
}

// Left out without a word, the picture would be on the page and in no file.
void TestPictures::pictureThatCannotBeWrittenFailsTheSave()
{
    Image image(QPointF(0, 0));
    image.m_image = plain(1000001, 1, QImage::Format_Mono); // longer than libpng writes
    Document document;
    document.pages.edit(0).appendElement(image.clone());
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("note.qink"));
    QVERIFY(writeFile(fileName, "as it was"));
    QVERIFY(!document.saveQInk(fileName));
    QCOMPARE(readFile(fileName), QByteArray("as it was"));
    // An export says what it leaves out.
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(document, dir.filePath(QStringLiteral("note.xopp")), losses));
    QCOMPARE(losses, QInkDoc::XoppLosses({QInkDoc::XoppLoss::ImageLeftOut}));
}

void TestPictures::pixelsAreCounted_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<bool>("threads");
    for (const bool threads : {false, true}) {
        const char *on = threads ? "on threads" : "on one thread";
        QTest::addRow(".qink %s", on) << QStringLiteral("qink") << threads;
        QTest::addRow(".xopp %s", on) << QStringLiteral("xopp") << threads;
    }
}

// A file of a few KB may hold pictures of gigabytes: they count in the question whether to open it,
// asked once, and as much when it is written.
void TestPictures::pixelsAreCounted()
{
    QFETCH(QString, suffix);
    QFETCH(bool, threads);
    QInkDoc::ReadThreads::setPieceBytes(1);
    QInkDoc::ReadThreads::setEnabled(threads);
    // Four pages with a picture each, of 1,000 by 1,000 pixels of 32 bits; the last shows the first's
    // again, and counts nothing.
    Document document;
    document.pages = QInkDoc::PageList(std::vector<QInkDoc::Page>(4));
    for (size_t i = 0; i < 4; ++i) {
        Image image(QPointF(0, 0));
        image.m_image = QImage(1000, 1000, QImage::Format_ARGB32);
        image.m_image.fill(QColor(int(i % 3) * 50, 0, 0, 100));
        document.pages.edit(i).appendElement(image.clone());
    }
    const bool xopp = suffix == u"xopp";
    const qint64 pixels = 3 * qint64(4000000);
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("pictures.") + suffix);
    QInkDoc::XoppLosses losses;
    QInkDoc::LoadProgress writing;
    if (xopp) {
        QVERIFY(QInkDoc::saveXopp(document, fileName, losses, &writing));
    } else {
        const std::optional<QByteArray> data = qinkFileData(document, QInkDoc::PdfStorage::Inside, nullptr, &writing);
        QVERIFY(data);
        QVERIFY(writeFile(fileName, *data));
    }
    QCOMPARE(writing.measured->pixels, pixels);
    QVERIFY(QFileInfo(fileName).size() < 100000);

    const auto load = [&](Document &into, QInkDoc::LoadProgress &progress) {
        return xopp ? QInkDoc::loadXopp(into, fileName, losses, {}, &progress) : into.loadQInk(fileName, {}, &progress);
    };
    SizeLimit::setAskAboveForTests(pixels - 1000000);
    for (const bool yes : {true, false}) {
        QInkDoc::LoadProgress progress;
        std::atomic<int> asked = 0;
        progress.askToOpenLarge = [&asked, yes](const SizeLimit::Size &) {
            ++asked;
            return yes;
        };
        Document read;
        QCOMPARE(load(read, progress), yes);
        QCOMPARE(asked.load(), 1);
        QCOMPARE(progress.cancelled(), !yes);
        if (yes) {
            QCOMPARE(progress.measured, writing.measured);
        }
    }
}

void TestPictures::pixelsPastTheMemoryStopReading()
{
    QTemporaryDir dir;
    const QByteArray png = encoded(plain(2000, 2000, QImage::Format_ARGB32), "PNG");
    SizeLimit::setMachineMemoryForTests(16000000); // half of it is less than the pixels
    for (const bool named : {false, true}) {
        const QString fileName = dir.filePath(QStringLiteral("large.qink"));
        QVERIFY(writeFile(fileName, named ? archive(documentXml(Named, 8), png) : documentXml(inlined(png), 5)));
        QInkDoc::LoadProgress progress;
        Document document;
        QVERIFY(!document.loadQInk(fileName, {}, &progress));
        QVERIFY(progress.stoppedForSize);
        QCOMPARE(progress.measured->pixels, qint64(16000000));
    }
}

// Nobody can be asked about what is on the clipboard: it stays within the question's size.
// The threads reading the other pages ask the gate after the user said no.
void TestPictures::aNoStopsEveryThread()
{
    SizeLimit::setAskAboveForTests(1000);
    QInkDoc::LoadProgress progress;
    int asked = 0;
    progress.askToOpenLarge = [&asked](const SizeLimit::Size &) {
        ++asked;
        return false;
    };
    SizeLimit::Gate gate(&progress);
    QVERIFY(gate.allow({500, 0}));
    QVERIFY(!gate.add({0, 0, 600}));
    QVERIFY(!gate.add({0, 0, 1}));
    QCOMPARE(asked, 1);
}

void TestPictures::clipboardHasALimit()
{
    Image image(QPointF(0, 0));
    QVERIFY(image.loadFromData(encoded(plain(100, 100, QImage::Format_ARGB32), "PNG")));
    QInkDoc::Selection selection;
    selection.appendElement(image.clone());
    selection.finalize();
    const QByteArray xml = QInkDoc::Clipboard::elementsXml(selection);
    QVERIFY(xml.size() < 10000);
    SizeLimit::setAskAboveForTests(xml.size() + 40000);
    QVERIFY(QInkDoc::Clipboard::elements(xml));
    SizeLimit::setAskAboveForTests(xml.size() + 39999); // for its pixels
    QVERIFY(!QInkDoc::Clipboard::elements(xml));
    SizeLimit::setAskAboveForTests(xml.size() - 1);
    QVERIFY(!QInkDoc::Clipboard::elements(xml));
}

void TestPictures::xoppPicturesAreHeldToTheSame()
{
    const auto imported = [](const QByteArray &data, QInkDoc::XoppLosses &losses) {
        QTemporaryDir dir;
        const QString fileName = dir.filePath(QStringLiteral("a.xopp"));
        writeFile(fileName,
                  "<xournal><page width=\"300\" height=\"200\"><background type=\"solid\" color=\"white\" style=\"plain\"/><layer>"
                  "<image left=\"10\" top=\"20\" right=\"110\" bottom=\"70\">"
                      + data.toBase64() + "</image></layer></page></xournal>");
        Document document;
        QInkDoc::loadXopp(document, fileName, losses);
        return document;
    };
    for (const QByteArray &data : {encoded(photo(), "BMP"), svg("<rect width=\"64\" height=\"64\"/>")}) {
        QInkDoc::XoppLosses losses;
        QVERIFY(!firstPicture(imported(data, losses)));
        QCOMPARE(losses, QInkDoc::XoppLosses({QInkDoc::XoppLoss::ImageLeftOut}));
    }
    // One past the limit comes in smaller, in the same place.
    QInkDoc::XoppLosses losses;
    const Document document = imported(encoded(plain(8200, 8200, QImage::Format_Mono), "PNG"), losses);
    QCOMPARE(losses, QInkDoc::XoppLosses({QInkDoc::XoppLoss::ImageMadeSmaller}));
    QVERIFY(firstPicture(document));
    QCOMPARE(firstPicture(document)->m_image.size(), QSize(8192, 8192));
    QCOMPARE(firstPicture(document)->boundingRect(), QRectF(10, 20, 100, 50));
}

// A stretched picture is drawn as it looks for an .xopp: long and thin, that could be a picture
// QInk itself would not read again.
void TestPictures::exportedPictureIsWithinTheLimit()
{
    Image image(QPointF(0, 0));
    image.m_image = plain(1000, 1000);
    image.m_transform = QTransform(0.3, 0, 0, -0.00003, 0, 100); // flipped, and pressed flat
    Document document;
    document.pages.edit(0).appendElement(image.clone());
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("flat.xopp"));
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(document, fileName, losses));
    QCOMPARE(losses, QInkDoc::XoppLosses());
    Document again;
    QVERIFY(QInkDoc::loadXopp(again, fileName, losses));
    QCOMPARE(losses, QInkDoc::XoppLosses());
    QCOMPARE(firstPicture(again)->m_image.width(), Image::MaxSide);
}

// Xournal++ could do nothing with a picture QInk cannot show.
void TestPictures::exportSaysWhichPicturesItLeavesOut()
{
    Image image(QPointF(0, 0));
    image.keepUnreadable("not a picture");
    Document document;
    document.pages.edit(0).appendElement(image.clone());
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("without.xopp"));
    QInkDoc::XoppLosses losses;
    QVERIFY(QInkDoc::saveXopp(document, fileName, losses));
    QCOMPARE(losses, QInkDoc::XoppLosses{QInkDoc::XoppLoss::ImageLeftOut});
}

QTEST_MAIN(TestPictures)
#include "tst_pictures.moc"
