// F-021: ADR 0031 counts the bytes of a .qink's entries and decodes each picture once, and says
// itself: "Not limited yet: the pixels of many different pictures". A PNG of one colour is a
// few hundred KB however many pixels it has, and deflates again to about a KB inside the ZIP. So
// a file of a few KB holds several pictures of just under 256 MB of pixels each (the image
// reader's limit for one picture), and nothing counts their sum: neither the 1 GiB question nor
// the "more than half this computer's memory" stop of ADR 0036 sees pixels.
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore). Fails at commit 263abef.
// Needs about 1.5 GB of memory and half a minute: it uses 4 pictures; 100 would ask for 24 GB.
#include "core/formats/container.h"
#include "core/model/document.h"
#include "core/model/image.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

class TestF021 : public QObject
{
    Q_OBJECT
private slots:
    void aSmallFileDecodesToFewPixels();
};

void TestF021::aSmallFileDecodesToFewPixels()
{
    constexpr int Pictures = 4;
    std::vector<QInkDoc::Container::Entry> entries;
    entries.push_back({QStringLiteral("mimetype"), QInkDoc::Container::MimeType, false});
    QByteArray xml = R"(<?xml version="1.0" encoding="UTF-8"?><QInk version="0.9.0" docversion="7"><page width="595" height="842">)"
                     R"(<background type="solid" color="#ffffffff" style="plain"/><layer>)";
    for (int i = 0; i < Pictures; ++i) {
        xml += "<image src=\"images/" + QByteArray::number(i) + ".png\" matrix=\"0.01 0 0 0 0.01 0 0 0 1\"/>";
    }
    xml += "</layer></page></QInk>";
    entries.push_back({QStringLiteral("document.xml"), xml, true});
    for (int i = 0; i < Pictures; ++i) {
        QImage picture(7900, 7900, QImage::Format_RGB32); // 238 MiB of pixels, under the reader's limit
        QVERIFY(!picture.isNull());
        picture.fill(QColor(10 * i, 0, 0)); // each one different: QInk shares only pictures of the same name
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        QVERIFY(picture.save(&buffer, "PNG"));
        entries.push_back({QStringLiteral("images/%1.png").arg(i), png, true});
    }
    const auto zip = QInkDoc::Container::build(entries);
    QVERIFY(zip);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("small.qink"));
    {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(*zip);
    }

    QInkDoc::Document doc;
    QVERIFY(doc.loadQInk(name)); // no LoadProgress: nobody to ask, so anything "past 1 GiB" would be refused
    qint64 pixels = 0;
    for (const auto &element : doc.pages.front().elements()) {
        if (const auto *picture = dynamic_cast<const QInkDoc::Image *>(element.get())) {
            pixels += picture->m_image.sizeInBytes();
        }
    }
    qInfo() << "file:" << QFileInfo(name).size() << "bytes; pixels held after opening:" << pixels / (1024 * 1024) << "MiB";
    QVERIFY2(pixels < qint64(512) * 1024 * 1024, "a file of a few KB was opened into more than 512 MiB of pixels, without a question");
}

QTEST_MAIN(TestF021)
#include "tst_f021_pixel_bomb.moc"
