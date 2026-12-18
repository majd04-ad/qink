// F-018: the .qink reader takes "nan", "inf" and values like 1e308 for widths, pressures, points
// and matrices. The elements then have no usable bounds, and drawing them converts such values to
// int (undefined behaviour: with -fsanitize=undefined, strokeoutline.cpp:57 and Qt's headers
// report it).
//
// Qt6::Test case for tests/tst_fileformat.cpp (links QInkCore). Fails at commit 263abef.
#include "core/model/document.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

class TestF018 : public QObject
{
    Q_OBJECT
private slots:
    void whatIsReadHasFiniteBounds_data();
    void whatIsReadHasFiniteBounds();
};

void TestF018::whatIsReadHasFiniteBounds_data()
{
    QTest::addColumn<QByteArray>("element");
    QTest::newRow("width inf") << QByteArray(R"(<stroke tool="pen" color="#000000ff" style="solid" width="inf" pressures="1 1 1">10 10 100 100 200 50</stroke>)");
    QTest::newRow("pressure nan") << QByteArray(R"(<stroke tool="pen" color="#000000ff" style="solid" width="2" pressures="inf nan 1">10 10 100 100 200 50</stroke>)");
    QTest::newRow("points nan and inf") << QByteArray(R"(<stroke tool="pen" color="#000000ff" style="dash" width="2" pressures="1 1 1">nan nan inf -inf 1e308 1e308</stroke>)");
    QTest::newRow("points 1e308") << QByteArray(R"(<stroke tool="pen" color="#0000007f" style="solid" width="2" fill="100" pressures="1 1 1">0 0 1e308 1e308 -1e308 1e308</stroke>)");
    QTest::newRow("text matrix nan") << QByteArray(R"(<text matrix="nan nan nan nan nan nan nan nan nan" color="#000000ff" font="Sans,12">hello</text>)");
}

void TestF018::whatIsReadHasFiniteBounds()
{
    QFETCH(QByteArray, element);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("numbers.qink"));
    {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"(<?xml version="1.0" encoding="UTF-8"?><QInk version="0.9.0" docversion="5"><page width="595" height="842">)"
                   R"(<background type="solid" color="#ffffffff" style="plain"/><layer>)"
                   + element + "</layer></page></QInk>");
    }
    QInkDoc::Document doc;
    if (!doc.loadQInk(name)) {
        return; // refusing the file is one right answer (leaving the element out a better one)
    }
    for (const auto &read : doc.pages.front().elements()) {
        const QRectF bounds = read->boundingRect();
        qInfo() << "bounds as read:" << bounds;
        QImage image(600, 850, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QPainter painter(&image);
        read->paint(painter, 1.0); // where the sanitizer build reports the conversions
        QVERIFY2(std::isfinite(bounds.x()) && std::isfinite(bounds.y()) && std::isfinite(bounds.width()) && std::isfinite(bounds.height()),
                 "an element with bounds that are not numbers is in the document");
        QVERIFY(bounds.width() < 1e7 && bounds.height() < 1e7);
    }
}

QTEST_MAIN(TestF018)
#include "tst_f018_numbers.moc"
