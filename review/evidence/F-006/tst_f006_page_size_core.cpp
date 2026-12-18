// F-006 (core half): a page takes any size a file gives it. Sizes past what an int holds make
// Page::pixelWidth()/pixelHeight() convert an out-of-range double to int (undefined behaviour;
// the answer is negative on x86-64), and nothing between the reader and the canvas says no.
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore). Fails at commit 263abef; in the
// build with -fsanitize=undefined it also prints the runtime error at page.cpp:105/110.
#include "core/formats/gzip.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using QInkDoc::Document;

namespace
{
// Far more than any paper, and still a size every buffer and loop survives: 200 inches (5 m).
constexpr qreal SanePoints = 14400.0;

bool writeBytes(const QString &name, const QByteArray &data)
{
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}
}

class TestF006Core : public QObject
{
    Q_OBJECT
private slots:
    void pageSizeFromAFileIsUsable_data();
    void pageSizeFromAFileIsUsable();
};

void TestF006Core::pageSizeFromAFileIsUsable_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("size");
    for (const char *suffix : {"qink", "xoj", "xopp"}) {
        for (const char *size : {"inf", "1e300", "1e999", "300000"}) {
            if (QByteArray(suffix) == "xopp" && (QByteArray(size) == "inf" || QByteArray(size) == "1e999")) {
                continue; // the .xopp reader drops numbers that are not finite: the page stays A4
            }
            QTest::addRow("%s %s", suffix, size) << QString::fromLatin1(suffix) << QByteArray(size);
        }
    }
}

void TestF006Core::pageSizeFromAFileIsUsable()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, size);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("page.") + suffix);
    const QByteArray page = "<page width=\"595\" height=\"" + size + "\"><background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/><layer/></page>";
    Document doc;
    bool opened = false;
    if (suffix == QLatin1String("qink")) {
        QVERIFY(writeBytes(name, "<?xml version=\"1.0\" encoding=\"UTF-8\"?><QInk version=\"0.9.0\" docversion=\"5\">" + page + "</QInk>"));
        opened = doc.loadQInk(name);
    } else if (suffix == QLatin1String("xoj")) {
        QVERIFY(writeBytes(name, "<?xml version=\"1.0\"?><xournal version=\"0.4.8\"><title>t</title>" + page + "</xournal>"));
        opened = doc.loadXOJ(name);
    } else {
        QVERIFY(writeBytes(name, QInkDoc::gzipCompress("<?xml version=\"1.0\"?><xournal creator=\"Xournal++ 1.3.8\" fileversion=\"4\"><title>t</title>" + page + "</xournal>")));
        QInkDoc::XoppLosses losses;
        opened = QInkDoc::loadXopp(doc, name, losses);
    }
    if (!opened) {
        return; // refusing such a file is one right answer
    }
    const QInkDoc::Page &first = doc.pages.front();
    qInfo() << "page of" << first.width() << "x" << first.height() << "points; pixelHeight(1, 1) =" << first.pixelHeight(1.0, 1.0);
    QVERIFY2(first.height() <= SanePoints, "the file's page height was taken as it is");
    QVERIFY(first.pixelHeight(1.0, 1.0) > 0);
}

QTEST_GUILESS_MAIN(TestF006Core)
#include "tst_f006_page_size_core.moc"
