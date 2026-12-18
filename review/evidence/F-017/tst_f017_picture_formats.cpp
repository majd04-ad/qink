// F-017: QInk writes pictures as PNG or JPEG only, but reads a picture with whatever image plugin
// the Qt on this machine has: Image::loadFromData() gives QImageReader the bytes and no format.
// So a .qink (or .xopp, or clipboard XML) from somewhere else reaches every decoder installed,
// the SVG renderer included, and a file with such a picture opens on one machine and is
// "damaged" on the next.
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore). Fails at commit 263abef.
#include "core/formats/container.h"
#include "core/model/document.h"

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>
#include <QtTest>

class TestF017 : public QObject
{
    Q_OBJECT
private slots:
    void onlyPngAndJpegAreDecoded_data();
    void onlyPngAndJpegAreDecoded();
};

void TestF017::onlyPngAndJpegAreDecoded_data()
{
    QTest::addColumn<QByteArray>("picture");
    QTest::addColumn<bool>("wanted");
    QImage small(8, 8, QImage::Format_RGB32);
    small.fill(Qt::blue);
    for (const char *format : {"PNG", "JPG", "BMP", "PPM", "XPM"}) {
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(small.save(&buffer, format));
        QTest::newRow(format) << data << (QByteArray(format) == "PNG" || QByteArray(format) == "JPG");
    }
    if (QImageReader::supportedImageFormats().contains("svg")) {
        QTest::newRow("SVG") << QByteArray(R"(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8"><rect width="8" height="8" fill="blue"/></svg>)") << false;
    }
}

void TestF017::onlyPngAndJpegAreDecoded()
{
    QFETCH(QByteArray, picture);
    QFETCH(bool, wanted);
    const QByteArray xml = R"(<?xml version="1.0" encoding="UTF-8"?><QInk version="0.9.0" docversion="7"><page width="595" height="842">)"
                           R"(<background type="solid" color="#ffffffff" style="plain"/><layer><image src="images/a.png" matrix="1 0 0 0 1 0 0 0 1"/></layer></page></QInk>)";
    const auto zip = QInkDoc::Container::build(
        {{QStringLiteral("mimetype"), QInkDoc::Container::MimeType, false}, {QStringLiteral("document.xml"), xml, true}, {QStringLiteral("images/a.png"), picture, false}});
    QVERIFY(zip);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("picture.qink"));
    {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(*zip);
    }
    QInkDoc::Document doc;
    const bool decoded = doc.loadQInk(name) && !doc.pages.front().elements().empty();
    qInfo() << "decoded:" << decoded;
    QCOMPARE(decoded, wanted);
}

QTEST_MAIN(TestF017)
#include "tst_f017_picture_formats.moc"
