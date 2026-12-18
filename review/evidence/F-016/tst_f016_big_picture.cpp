// F-016: a picture whose pixels take more than 256 MB (over 64 megapixels in colour) can be in a
// document, for one pasted as an image never goes through the image reader. Saving writes it as
// PNG. Opening that file decodes the PNG with QImageReader, whose allocation limit (256 MB by
// default) refuses it, and one picture that cannot be decoded makes QInk refuse the whole file.
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore). Fails at commit 263abef.
// Needs about 600 MB of memory and a few seconds.
#include "core/model/document.h"
#include "core/model/image.h"

#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

class TestF016 : public QObject
{
    Q_OBJECT
private slots:
    void aDocumentWithALargePictureOpensAgain();
};

void TestF016::aDocumentWithALargePictureOpensAgain()
{
    // 8200 x 8200 pixels: 269 MB as QInk holds it. (An A3 sheet scanned at 600 dpi is 7016 x 9921.)
    QImage large(8200, 8200, QImage::Format_RGB32);
    QVERIFY(!large.isNull());
    large.fill(QColor(200, 30, 30));

    // As Editor::imageSelection() makes the element for a pasted image.
    QInkDoc::Document doc;
    QInkDoc::Image picture(QPointF(0, 0));
    picture.m_image = large;
    picture.transform(QTransform::fromScale(0.05, 0.05));
    doc.pages.edit(0).appendElement(picture.clone());

    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("scan.qink"));
    QVERIFY(doc.saveQInk(name)); // saving succeeds, without a word
    qInfo() << "saved:" << QFileInfo(name).size() << "bytes";

    QInkDoc::Document reopened;
    QVERIFY2(reopened.loadQInk(name), "QInk refuses to open the .qink file it has just saved");
    QCOMPARE(reopened.pages.front().elements().size(), size_t(1));
}

QTEST_MAIN(TestF016)
#include "tst_f016_big_picture.moc"
