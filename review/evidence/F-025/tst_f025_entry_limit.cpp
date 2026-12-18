// F-025: the reader refuses a container of more than 10,000 entries (Container::MaxEntries); the
// writer has no such limit. Links QInkCore. Fails at the reviewed commit.
#include "core/formats/container.h"
#include "core/model/document.h"
#include "core/model/image.h"

#include <QtTest>

using namespace QInkDoc;

class TstF025 : public QObject
{
    Q_OBJECT
private slots:
    void whatIsSavedCanBeOpened_data()
    {
        QTest::addColumn<int>("pictures");
        QTest::newRow("9,998 pictures") << 9998; // with mimetype and document.xml: 10,000 entries
        QTest::newRow("9,999 pictures") << 9999; // 10,001 entries
    }
    void whatIsSavedCanBeOpened()
    {
        QFETCH(int, pictures);
        // A scanned notebook: 100 pages, each with as many small different pictures as it takes.
        Document document;
        document.pages.clear();
        int made = 0;
        for (int p = 0; p < 100; ++p) {
            Page page;
            for (int i = 0; made < pictures && i < (pictures + 99) / 100; ++i, ++made) {
                QImage pixels(2, 2, QImage::Format_RGB32);
                pixels.fill(QColor::fromRgb(QRgb(0xff000000u | uint(made))));
                QByteArray png;
                QBuffer buffer(&png);
                buffer.open(QIODevice::WriteOnly);
                QVERIFY(pixels.save(&buffer, "PNG"));
                Image picture(QPointF(10 + i, 10));
                QVERIFY(picture.loadFromData(png));
                page.appendElement(std::make_unique<Image>(picture));
            }
            document.pages.push_back(page);
        }
        QCOMPARE(made, pictures);
        QTemporaryDir folder;
        const QString file = folder.filePath(QStringLiteral("notebook.qink"));
        const bool saved = document.saveQInk(file);
        qInfo() << pictures << "pictures: saved" << saved << QFileInfo(file).size() << "bytes";
        if (!saved) {
            return; // refusing to save, with a reason, would be honest too
        }
        Document opened;
        QVERIFY2(opened.loadQInk(file), "QInk saved this file and cannot open it");
    }
};
QTEST_MAIN(TstF025)
#include "tst_f025_entry_limit.moc"
