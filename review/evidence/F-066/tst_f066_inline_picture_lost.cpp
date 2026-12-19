// F-066 (found by the verifier v02f): what happens to a picture this build cannot decode, in each
// form a file holds pictures: an entry of the ZIP container (docversion 6 and later: refused, or
// its bytes written back) and inline base64 (older .qink and .moj files: opened without it,
// nothing said, and left out by Save). Links QInkCore. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f066_inline_picture_lost QInkCore)
#include "core/formats/container.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/stroke.h"

#include <QBuffer>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

using namespace QInkDoc;

namespace
{

QByteArray encoded(const QImage &image, const char *format)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

// A picture with something in it, so that its file is not a few bytes.
QImage photo(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.setPixel(x, y, qRgb((x * 7 + y * 3) % 256, (x * x + y) % 256, (x ^ y) % 256));
        }
    }
    return image;
}

bool written(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray bytesOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A document as QInk wrote it before docversion 6 (and MrWriter before it): plain XML, the
// picture inline as base64, and one stroke beside it.
QByteArray olderDocument(const QByteArray &pictureBytes)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk version=\"0.9\" docversion=\"5\">\n"
           "<page width=\"595\" height=\"842\">\n"
           "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">10 10 20 20</stroke>\n"
           "<image matrix=\"1 0 0 1 0 0 100 100 1\">"
        + pictureBytes.toBase64() + "</image>\n</page>\n</QInk>\n";
}

// A .qink of today: a ZIP container whose document names one picture entry.
QByteArray container(const QString &entryName, const QByteArray &pictureBytes)
{
    const QByteArray xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<QInk version=\"1.0\" docversion=\"7\">\n"
                           "<page width=\"595\" height=\"842\">\n"
                           "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"1\" pressures=\"1 1\">10 10 20 20</stroke>\n"
                           "<image src=\""
        + entryName.toUtf8() + "\" matrix=\"1 0 0 1 0 0 100 100 1\"/>\n</page>\n</QInk>\n";
    const std::vector<Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray(Container::MimeType), false},
                                                {QStringLiteral("document.xml"), xml, true},
                                                {entryName, pictureBytes, false}};
    return Container::build(entries).value_or(QByteArray());
}

struct Counted {
    int strokes = 0;
    int pictures = 0;
    int picturesWithPixels = 0;
};

Counted counted(const Document &document)
{
    Counted result;
    for (size_t i = 0; i < document.pages.size(); ++i) {
        for (const auto &element : document.pages.at(i).elements()) {
            if (dynamic_cast<const Stroke *>(element.get())) {
                ++result.strokes;
            } else if (const auto *image = dynamic_cast<const Image *>(element.get())) {
                ++result.pictures;
                result.picturesWithPixels += image->m_image.isNull() ? 0 : 1;
            }
        }
    }
    return result;
}

}

class TstF066 : public QObject
{
    Q_OBJECT

private slots:
    void namedEntryThatDoesNotDecode();
    void namedEntryCutShort();
    void inlinePicture_data();
    void inlinePicture();
};

// An entry of the container that no decoder takes: the file is refused, and stays as it is.
void TstF066::namedEntryThatDoesNotDecode()
{
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("named.qink"));
    const QByteArray file = container(QStringLiteral("images/aa.png"), QByteArray("\xff\x0a not a picture this build reads", 34));
    QVERIFY(!file.isEmpty() && written(path, file));
    Document document;
    const bool opened = document.loadQInk(path);
    qInfo("a named picture no decoder takes: %s; the file is %s", opened ? "opened" : "refused", bytesOf(path) == file ? "unchanged" : "changed");
    QVERIFY(!opened);
}

// A JPEG entry cut short: what Qt still decodes of it is shown, and its bytes are written back.
void TstF066::namedEntryCutShort()
{
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("cut.qink"));
    const QByteArray whole = encoded(photo(400, 300), "JPEG");
    const QByteArray cut = whole.left(whole.size() * 6 / 10);
    QVERIFY(written(path, container(QStringLiteral("images/bb.jpg"), cut)));
    Document document;
    const bool opened = document.loadQInk(path);
    const Counted before = counted(document);
    qInfo("a JPEG entry cut to 60%% (%lld of %lld bytes): %s, %d picture(s), %d with pixels", static_cast<long long>(cut.size()),
          static_cast<long long>(whole.size()), opened ? "opened" : "refused", before.pictures, before.picturesWithPixels);
    if (!opened) {
        return; // refused: nothing is lost
    }
    const QString saved = folder.filePath(QStringLiteral("cut-saved.qink"));
    QVERIFY(document.saveQInk(saved));
    const std::unique_ptr<Container::Reader> reader = Container::Reader::open(bytesOf(saved));
    QVERIFY(reader);
    bool sameBytes = false;
    for (const QString &name : reader->names()) {
        if (name.startsWith(QStringLiteral("images/"))) {
            sameBytes = reader->read(name) == cut;
        }
    }
    qInfo("saved again: the picture's bytes are %s", sameBytes ? "the same" : "not there or changed");
    QVERIFY(sameBytes);
}

void TstF066::inlinePicture_data()
{
    QTest::addColumn<QByteArray>("picture");
    QTest::addColumn<bool>("kept");
    const QByteArray small = encoded(photo(400, 300), "PNG");
    QTest::newRow("a PNG of 400 x 300 (for comparison)") << small << true;
    // More than 64 megapixels: Qt 6's reader refuses what needs more than 256 MB (F-016). Qt 5,
    // which MrWriter was built with, had no such limit.
    QImage large(8200, 8200, QImage::Format_RGB32);
    large.fill(Qt::white);
    QTest::newRow("a sound PNG of 8200 x 8200") << encoded(large, "PNG") << false;
    QTest::newRow("a PNG cut to 70%") << small.left(small.size() * 7 / 10) << false;
}

// An older document's picture that this build does not decode: the document opens, nothing is
// said, and saving it writes a file without the picture.
void TstF066::inlinePicture()
{
    QFETCH(QByteArray, picture);
    QFETCH(bool, kept);
    QTemporaryDir folder;
    // An older .qink: File > Save writes over it. (Opened from notes.moj, Save writes notes.qink
    // beside it and the .moj keeps the picture, but nothing tells the user it did not come along.)
    const QString path = folder.filePath(QStringLiteral("notes.qink"));
    const QByteArray file = olderDocument(picture);
    QVERIFY(written(path, file));

    Document document;
    QVERIFY(document.loadQInk(path));
    const Counted opened = counted(document);
    // Save, as File > Save does for a document opened from this path.
    QVERIFY(document.saveQInk(path));
    const QByteArray savedFile = bytesOf(path);
    const std::unique_ptr<Container::Reader> reader = Container::Reader::open(savedFile);
    QVERIFY(reader);
    qsizetype pictureBytesSaved = 0;
    for (const QString &name : reader->names()) {
        if (name.startsWith(QStringLiteral("images/"))) {
            pictureBytesSaved += reader->read(name).value_or(QByteArray()).size();
        }
    }
    Document again;
    QVERIFY(again.loadQInk(path));
    const Counted reopened = counted(again);
    qInfo("picture of %lld bytes in a file of %lld: opened with %d stroke(s), %d picture(s), %d with pixels; saved over the file: %lld bytes, "
          "%lld of them picture; opened again: %d picture(s)",
          static_cast<long long>(picture.size()), static_cast<long long>(file.size()), opened.strokes, opened.pictures, opened.picturesWithPixels,
          static_cast<long long>(savedFile.size()), static_cast<long long>(pictureBytesSaved), reopened.pictures);
    QCOMPARE(opened.strokes, 1);
    if (kept) {
        QCOMPARE(reopened.picturesWithPixels, 1);
        return;
    }
    // What a user needs: either the file is refused (as a named picture that does not decode is),
    // or the picture's bytes are still in the file after Save. Neither holds.
    QVERIFY2(pictureBytesSaved > 0 || reopened.pictures > 0,
             "the document opened without a word, and Save wrote the file without the picture: its bytes are gone");
}

QTEST_GUILESS_MAIN(TstF066)
#include "tst_f066_inline_picture_lost.moc"
