// F-048: Export Xournal++ draws a picture that is squeezed and turned with far more pixels than
// it has: the area of its upright box divided by the matrix's determinant (xopp.cpp:686 drawingOf).
// Links QInkCore. Add to tests/CMakeLists.txt with: qink_add_test(tst_f048_xopp_export_pixels QInkCore)
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/image.h"

#include <QtTest>

using namespace QInkDoc;

class TstF048 : public QObject
{
    Q_OBJECT
private slots:
    void aSqueezedTurnedPictureIsExportedWithItsOwnPixels_data()
    {
        QTest::addColumn<qreal>("stretch");
        QTest::addColumn<qreal>("angle");
        // A picture of 100 x 100 pixels, shown stretch times as wide and 1/stretch as high, turned.
        QTest::newRow("as it is, turned 45") << 1.0 << 45.0; // 142 x 142: fine
        QTest::newRow("4:1 strip, turned 45") << 2.0 << 45.0;
        QTest::newRow("100:1 strip, turned 45") << 10.0 << 45.0;
        QTest::newRow("1600:1 strip, turned 45") << 40.0 << 45.0;
        QTest::newRow("1600:1 strip, turned 5") << 40.0 << 5.0;
    }

    void aSqueezedTurnedPictureIsExportedWithItsOwnPixels()
    {
        QFETCH(qreal, stretch);
        QFETCH(qreal, angle);
        QImage pixels(100, 100, QImage::Format_RGB32);
        pixels.fill(Qt::darkGreen);
        Image picture(QPointF(0, 0));
        picture.m_image = pixels;
        // Stretched along x, squeezed along y (the area stays 100 x 100 points), then turned.
        picture.m_transform = QTransform().translate(300, 300).rotate(angle).scale(stretch, 1.0 / stretch);

        Document document;
        document.pages.edit(0).appendElement(picture.clone());

        QTemporaryDir folder;
        const QString file = folder.filePath(QStringLiteral("strip.xopp"));
        XoppLosses losses;
        QElapsedTimer timer;
        timer.start();
        QVERIFY(saveXopp(document, file, losses));
        const qint64 exportMs = timer.elapsed();

        Document imported;
        XoppLosses importLosses;
        QVERIFY(loadXopp(imported, file, importLosses));
        QCOMPARE(imported.pages.front().elements().size(), size_t(1));
        const auto *back = dynamic_cast<const Image *>(imported.pages.front().elements().front().get());
        QVERIFY(back);
        const qint64 exported = qint64(back->m_image.width()) * back->m_image.height();
        const qint64 own = qint64(pixels.width()) * pixels.height();
        qInfo() << "picture of" << own << "pixels exported as" << back->m_image.size() << "=" << exported << "pixels," << exported / own << "times, in"
                << exportMs << "ms; the .xopp is" << QFileInfo(file).size() << "bytes";
        // A turned picture needs its box: twice its own pixels at 45 degrees. Four times is generous.
        QVERIFY2(exported <= 4 * own, qPrintable(QStringLiteral("%1 pixels drawn for a picture of %2").arg(exported).arg(own)));
    }
};

QTEST_MAIN(TstF048)
#include "tst_f048_xopp_export_pixels.moc"
