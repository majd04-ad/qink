// F-040: a crafted .qink/.xopp whose picture is an SVG can make QInk read any local image file by
// path and embed its pixels into what the user saves and sends back.
//
// QInk decodes a document's pictures with QImageReader and no fixed format (Image::loadFromData,
// src/core/model/image.cpp:96). When the qsvg image-format plugin is present -- it ships in all
// three 1.0 packages, because QInkApp links Qt6::Svg for its icons (CMakeLists.txt:268) and the
// deploy tools bundle plugins/imageformats -- a picture entry "images/a.png" that is really SVG is
// rendered by QtSvg. An SVG <image xlink:href="/absolute/path"> (or SVG2 href=) makes QtSvg open
// that local file and draw it into the rendered picture. The picture then holds the file's pixels,
// and saving writes them into the .qink as a PNG entry: the sender who gets the file back has the
// victim's image.
//
// Qt6::Test case (links QInkCore). Fails (the file's pixels leak) at commit 263abef when a qsvg
// image-format plugin is installed; QSKIPs if none is.
#include "core/formats/container.h"
#include "core/model/document.h"
#include "core/model/image.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QTemporaryDir>
#include <QtTest>

namespace
{
bool writeBytes(const QString &name, const QByteArray &bytes)
{
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
}

class TestF040 : public QObject
{
    Q_OBJECT
private slots:
    void svgInADocumentDoesNotReadLocalFiles_data();
    void svgInADocumentDoesNotReadLocalFiles();
};

void TestF040::svgInADocumentDoesNotReadLocalFiles_data()
{
    QTest::addColumn<QByteArray>("hrefAttr");
    QTest::newRow("xlink:href") << QByteArray("xlink:href");
    QTest::newRow("href (SVG 2)") << QByteArray("href");
}

void TestF040::svgInADocumentDoesNotReadLocalFiles()
{
    if (!QImageReader::supportedImageFormats().contains("svg")) {
        QSKIP("no qsvg image-format plugin here; it ships in QInk's packages (Qt6::Svg is linked)");
    }
    QFETCH(QByteArray, hrefAttr);

    // The victim's own private picture, somewhere on their disk.
    QTemporaryDir home;
    QVERIFY(QDir(home.path()).mkpath(QStringLiteral("Pictures")));
    const QString secret = home.filePath(QStringLiteral("Pictures/private.png"));
    QImage green(64, 64, QImage::Format_RGB32);
    green.fill(QColor(0, 255, 0)); // stands for the victim's confidential image
    QVERIFY(green.save(secret, "PNG"));

    // The crafted SVG, stored in the document as if it were a PNG picture.
    const QByteArray svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"64\" height=\"64\">"
                           "<image x=\"0\" y=\"0\" width=\"64\" height=\"64\" " + hrefAttr + "=\"" + secret.toUtf8() + "\"/></svg>";
    const QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><QInk version=\"0.9.0\" docversion=\"7\"><page width=\"595\" height=\"842\">"
                           "<background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>"
                           "<layer><image src=\"images/a.png\" matrix=\"1 0 0 0 1 0 0 0 1\"/></layer></page></QInk>";
    const auto zip = QInkDoc::Container::build({{QStringLiteral("mimetype"), QInkDoc::Container::MimeType, false},
                                                {QStringLiteral("document.xml"), xml, true},
                                                {QStringLiteral("images/a.png"), svg, false}});
    QVERIFY(zip);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("notes.qink"));
    QVERIFY(writeBytes(name, *zip));

    // The victim opens the crafted file.
    QInkDoc::Document doc;
    QVERIFY(doc.loadQInk(name));
    QVERIFY(!doc.pages.front().elements().empty());
    const auto *picture = dynamic_cast<const QInkDoc::Image *>(doc.pages.front().elements().front().get());
    QVERIFY(picture);
    const bool leakedIntoModel = picture->m_image.pixelColor(32, 32) == QColor(0, 255, 0);
    qInfo() << hrefAttr << ": the local file's pixels are in the opened document:" << leakedIntoModel;

    // The victim saves and sends the file back.
    const QString saved = dir.filePath(QStringLiteral("notes-done.qink"));
    QVERIFY(doc.saveQInk(saved));
    QFile file(saved);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto archive = QInkDoc::Container::Reader::open(file.readAll());
    QVERIFY(archive);
    bool leakedIntoFile = false;
    for (const QString &entry : archive->names()) {
        if (entry.startsWith(QStringLiteral("images/"))) {
            const QImage written = QImage::fromData(*archive->read(entry));
            leakedIntoFile = leakedIntoFile || written.pixelColor(written.width() / 2, written.height() / 2) == QColor(0, 255, 0);
        }
    }
    qInfo() << hrefAttr << ": the local file's pixels are in the saved .qink the sender gets back:" << leakedIntoFile;

    QVERIFY2(!leakedIntoModel, "the crafted SVG read /Pictures/private.png into the opened document");
    QVERIFY2(!leakedIntoFile, "the victim's private picture is in the .qink they save and send back");
}

QTEST_MAIN(TestF040)
#include "tst_f040_svg_reads_local_file.moc"
