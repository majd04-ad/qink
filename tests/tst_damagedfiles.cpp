// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Files with something in them that cannot be used, or made to keep QInk busy or fill its memory:
// what can be opened is, put right, and the rest is refused at once (ADR 0047).

#include "core/formats/clipboardformat.h"
#include "core/formats/gzip.h"
#include "core/formats/loadprogress.h"
#include "core/formats/numbertext.h"
#include "core/formats/readthreads.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xmlbounds.h"
#include "core/formats/xopp.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/strokeoutline.h"
#include "core/model/text.h"
#include "pagesummary.h"

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QStringEncoder>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamWriter>

#include <cmath>
#include <limits>

using QInkDoc::Document;
using QInkDoc::Page;
using QInkDoc::Stroke;
using QInkDoc::XoppLoss;
using QInkDoc::XoppLosses;
namespace SizeLimit = QInkDoc::SizeLimit;
namespace XmlBounds = QInkDoc::XmlBounds;

namespace
{

bool writeFile(const QString &name, const QByteArray &data)
{
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray qink(const QByteArray &elements, const QByteArray &size = "width=\"300\" height=\"200\"")
{
    return "<QInk docversion=\"8\"><page " + size + "><layer>" + elements + "</layer></page></QInk>";
}

QByteArray xournal(const QByteArray &elements, const QByteArray &size = "width=\"300\" height=\"200\"")
{
    return "<?xml version=\"1.0\"?><xournal version=\"0.4.8\"><page " + size + "><background type=\"solid\" color=\"white\" style=\"plain\"/><layer>" + elements
        + "</layer></page></xournal>";
}

// Opens content by the way files of the suffix are opened; whether something was put right.
bool open(Document &document, const QByteArray &content, const QString &suffix, bool &repaired, QInkDoc::LoadProgress *progress = nullptr)
{
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("file.") + suffix);
    if (!writeFile(name, content)) {
        return false;
    }
    if (suffix == u"xopp") {
        XoppLosses losses;
        const bool opened = QInkDoc::loadXopp(document, name, losses, {}, progress);
        repaired = losses.contains(XoppLoss::Repaired);
        return opened;
    }
    const bool opened = suffix == u"xoj" ? document.loadXOJ(name, progress) : document.loadQInk(name, {}, progress);
    repaired = document.wasRepaired();
    return opened;
}

template<typename T>
const T *elementAt(const Document &document, size_t index)
{
    const auto elements = document.pages.at(0).elements();
    return index < elements.size() ? dynamic_cast<const T *>(elements.at(index).get()) : nullptr;
}

QByteArray stroke(const QByteArray &width, const QByteArray &pressures, const QByteArray &points)
{
    return "<stroke tool=\"pen\" color=\"#000000ff\" style=\"solid\" width=\"" + width + "\" pressures=\"" + pressures + "\">" + points + "</stroke>";
}

QByteArray attributes(int count)
{
    QByteArray text;
    for (int i = 0; i < count; ++i) {
        text += " a" + QByteArray::number(i, 36) + "=\"\"";
    }
    return text;
}

}

class TestDamagedFiles : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void numbersAreReadOneWay_data();
    void numbersAreReadOneWay();
    void strokesArePutRight_data();
    void strokesArePutRight();
    void strokesOfAXojArePutRight_data();
    void strokesOfAXojArePutRight();
    void whatIsWrittenIsRead();
    void mirroredStrokeKeepsItsWidth();
    void matricesArePutRight_data();
    void matricesArePutRight();
    void textSizesAreBounded_data();
    void textSizesAreBounded();
    void pageSizesAreBounded_data();
    void pageSizesAreBounded();
    void pixelsAreWithinAnInt();
    void repairsAreForgottenOnceSaved();
    void papersOfAnySettingsAreDrawn_data();
    void papersOfAnySettingsAreDrawn();
    void placesOfAnXoppAreBounded();
    void outlineOfAVeryWideStroke();
    void xmlOfAnotherShapeIsRefused_data();
    void xmlOfAnotherShapeIsRefused();
    void craftedFilesAreRefusedAtOnce_data();
    void craftedFilesAreRefusedAtOnce();
    void emptyElementsAreLeftOut();
    void objectsCount_data();
    void objectsCount();
    void cancelIsHeededWithinAPage_data();
    void cancelIsHeededWithinAPage();
};

void TestDamagedFiles::cleanup()
{
    SizeLimit::setMachineMemoryForTests(0);
    SizeLimit::setAskAboveForTests(0);
    QInkDoc::ReadThreads::setPieceBytes(0);
    QInkDoc::ReadThreads::setEnabled(true);
}

void TestDamagedFiles::numbersAreReadOneWay_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("isNumber");
    QTest::addColumn<double>("value");
    QTest::newRow("whole") << QStringLiteral("12") << true << 12.0;
    QTest::newRow("negative") << QStringLiteral("-0.25") << true << -0.25;
    QTest::newRow("exponent") << QStringLiteral("1e-07") << true << 1e-7;
    QTest::newRow("the largest") << QStringLiteral("-1e7") << true << -1e7;
    QTest::newRow("past it") << QStringLiteral("10000001") << false << 0.0;
    QTest::newRow("far past it") << QStringLiteral("1e308") << false << 0.0;
    QTest::newRow("nan") << QStringLiteral("nan") << false << 0.0;
    QTest::newRow("inf") << QStringLiteral("inf") << false << 0.0;
    QTest::newRow("-inf") << QStringLiteral("-inf") << false << 0.0;
    QTest::newRow("a word") << QStringLiteral("wide") << false << 0.0;
    QTest::newRow("a comma") << QStringLiteral("1,5") << false << 0.0;
    QTest::newRow("nothing") << QString() << false << 0.0;
}

void TestDamagedFiles::numbersAreReadOneWay()
{
    QFETCH(QString, text);
    QFETCH(bool, isNumber);
    QFETCH(double, value);
    const std::optional<double> read = QInkDoc::NumberText::read(text);
    QCOMPARE(read.has_value(), isNumber);
    QCOMPARE(read.value_or(0.0), value);
}

void TestDamagedFiles::strokesArePutRight_data()
{
    QTest::addColumn<QByteArray>("element");
    QTest::addColumn<qreal>("width");
    QTest::addColumn<QPolygonF>("points");
    QTest::addColumn<QVector<qreal>>("pressures");
    QTest::addColumn<bool>("repaired");
    const QPolygonF three{QPointF(1, 2), QPointF(3, 4), QPointF(5, 6)};
    const QPolygonF two{QPointF(1, 2), QPointF(5, 6)};
    QTest::newRow("sound") << stroke("2", "0.5 1 0.25", "1 2 3 4 5 6") << 2.0 << three << QVector<qreal>{0.5, 1, 0.25} << false;
    QTest::newRow("a width of 0") << stroke("0", "0.5 1 0.25", "1 2 3 4 5 6") << 0.0 << three << QVector<qreal>{0.5, 1, 0.25} << false;
    QTest::newRow("too few pressures") << stroke("2", "0.5", "1 2 3 4 5 6") << 2.0 << three << QVector<qreal>{0.5, 1, 1} << true;
    QTest::newRow("too many pressures") << stroke("2", "0.5 0.5 0.5 3", "1 2 3 4 5 6") << 2.0 << three << QVector<qreal>{0.5, 0.5, 0.5} << true;
    QTest::newRow("no pressures") << stroke("2", "", "1 2 3 4 5 6") << 2.0 << three << QVector<qreal>{1, 1, 1} << false;
    QTest::newRow("pressures of no use") << stroke("2", "nan inf 1e5", "1 2 3 4 5 6") << 2.0 << three << QVector<qreal>{1, 1, 1} << true;
    // The point goes with its own pressure.
    QTest::newRow("x of no use") << stroke("2", "0.5 1 0.25", "1 2 nan 4 5 6") << 2.0 << two << QVector<qreal>{0.5, 0.25} << true;
    QTest::newRow("y of no use") << stroke("2", "0.5 1 0.25", "1 2 3 1e308 5 6") << 2.0 << two << QVector<qreal>{0.5, 0.25} << true;
    QTest::newRow("a y missing") << stroke("2", "0.5 1", "1 2 5 6 7") << 2.0 << two << QVector<qreal>{0.5, 1} << true;
    QTest::newRow("width inf") << stroke("inf", "0.5 1 0.25", "1 2 3 4 5 6") << 1.41 << three << QVector<qreal>{0.5, 1, 0.25} << true;
    QTest::newRow("width below 0") << stroke("-1", "0.5 1 0.25", "1 2 3 4 5 6") << 1.41 << three << QVector<qreal>{0.5, 1, 0.25} << true;
    QTest::newRow("wider than a page") << stroke("20000", "0.5 1 0.25", "1 2 3 4 5 6") << 1.41 << three << QVector<qreal>{0.5, 1, 0.25} << true;
    QTest::newRow("angle of no use") << stroke("2", "0.5 1 0.25", "1 2 3 4 5 6").replace("width=", "angle=\"inf\" width=") << 2.0 << three
                                     << QVector<qreal>{0.5, 1, 0.25} << true;
    QTest::newRow("nothing but nan") << stroke("1", "1 1", "nan nan nan nan") << 0.0 << QPolygonF() << QVector<qreal>() << true;
    QTest::newRow("no points") << stroke("1", "", "") << 0.0 << QPolygonF() << QVector<qreal>() << false;
}

// One stroke of no use never costs the document: it is put right, or left out if nothing is left.
void TestDamagedFiles::strokesArePutRight()
{
    QFETCH(QByteArray, element);
    QFETCH(qreal, width);
    QFETCH(QPolygonF, points);
    QFETCH(QVector<qreal>, pressures);
    QFETCH(bool, repaired);
    QInkDoc::ReadThreads::setPieceBytes(1);
    const QByteArray sound = stroke("3", "1 1", "7 7 8 8");
    QByteArray xml = qink(element + sound);
    xml.replace("</QInk>", "<page width=\"300\" height=\"200\"/></QInk>");
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        Document document;
        QVERIFY(document.fromQInkXml(xml));
        QCOMPARE(document.wasRepaired(), repaired);
        QCOMPARE(document.wouldLoseBySaving(), repaired);
        const size_t count = points.isEmpty() ? 1 : 2;
        QCOMPARE(document.pages.at(0).elements().size(), count);
        QCOMPARE(elementAt<Stroke>(document, count - 1)->penWidth, 3.0);
        if (!points.isEmpty()) {
            const auto *read = elementAt<Stroke>(document, 0);
            QCOMPARE(read->penWidth, width);
            QCOMPARE(read->points, points);
            QCOMPARE(read->pressures, pressures);
        }
    }
}

void TestDamagedFiles::strokesOfAXojArePutRight_data()
{
    QTest::addColumn<QByteArray>("width");
    QTest::addColumn<QByteArray>("points");
    QTest::addColumn<qreal>("penWidth");
    QTest::addColumn<QVector<qreal>>("pressures");
    QTest::addColumn<bool>("repaired");
    QTest::newRow("of one width") << QByteArray("2") << QByteArray("1 2 3 4 5 6") << 2.0 << QVector<qreal>{1, 1, 1} << false;
    QTest::newRow("a width each") << QByteArray("2 1.5 1") << QByteArray("1 2 3 4 5 6") << 2.0 << QVector<qreal>{1, 0.5, 0.5} << false;
    QTest::newRow("told apart by lines") << QByteArray("2\n1.5\t1") << QByteArray("\n1 2\n3 4\n5 6\n") << 2.0 << QVector<qreal>{1, 0.5, 0.5} << false;
    // The lines after it are as wide as the file says: no pressure is below 0.
    QTest::newRow("a thin line") << QByteArray("2 0.5 1") << QByteArray("1 2 3 4 5 6") << 2.0 << QVector<qreal>{1, 0, 1} << false;
    QTest::newRow("a width too many") << QByteArray("2 1.5 1 2") << QByteArray("1 2 3 4 5 6") << 2.0 << QVector<qreal>{1, 0.5, 0.5} << true;
    QTest::newRow("a width too few") << QByteArray("2 1.5") << QByteArray("1 2 3 4 5 6") << 2.0 << QVector<qreal>{1, 0.5, 1} << true;
    QTest::newRow("no width") << QByteArray() << QByteArray("1 2 3 4 5 6") << 1.41 << QVector<qreal>{1, 1, 1} << true;
    QTest::newRow("a width of 0") << QByteArray("0") << QByteArray("1 2 3 4 5 6") << 1.41 << QVector<qreal>{1, 1, 1} << true;
    QTest::newRow("nan") << QByteArray("nan") << QByteArray("1 2 3 4 5 6") << 1.41 << QVector<qreal>{1, 1, 1} << true;
    QTest::newRow("no points") << QByteArray("2") << QByteArray() << 0.0 << QVector<qreal>() << false;
}

void TestDamagedFiles::strokesOfAXojArePutRight()
{
    QFETCH(QByteArray, width);
    QFETCH(QByteArray, points);
    QFETCH(qreal, penWidth);
    QFETCH(QVector<qreal>, pressures);
    QFETCH(bool, repaired);
    const QByteArray xml = xournal("<stroke tool=\"pen\" color=\"black\" width=\"" + width + "\">" + points
                                   + "</stroke><stroke tool=\"pen\" color=\"black\" width=\"3\">10 10 20 20</stroke>");
    Document document;
    bool told = false;
    QVERIFY(open(document, xml, QStringLiteral("xoj"), told));
    QCOMPARE(told, repaired);
    QCOMPARE(document.pages.at(0).elements().size(), size_t(pressures.isEmpty() ? 1 : 2));
    if (!pressures.isEmpty()) {
        QCOMPARE(elementAt<Stroke>(document, 0)->penWidth, penWidth);
        QCOMPARE(elementAt<Stroke>(document, 0)->pressures, pressures);
        QCOMPARE(elementAt<Stroke>(document, 0)->points, QPolygonF({QPointF(1, 2), QPointF(3, 4), QPointF(5, 6)}));
    }
    // What is saved opens again, as it is.
    QTemporaryDir dir;
    const QString saved = dir.filePath(QStringLiteral("saved.qink"));
    QVERIFY(document.saveQInk(saved));
    Document again;
    QVERIFY(again.loadQInk(saved));
    QVERIFY(!again.wasRepaired());
    QCOMPARE(pageSummary(again.pages.at(0)), pageSummary(document.pages.at(0)));
}

// A stroke made wrong anywhere in the program is written as one a reader takes.
void TestDamagedFiles::whatIsWrittenIsRead()
{
    Document document;
    Stroke wrong;
    wrong.penWidth = 2;
    wrong.points = QPolygonF{QPointF(1, 2), QPointF(3, 4)};
    for (const QVector<qreal> &pressures : {QVector<qreal>{}, QVector<qreal>{0.5}, QVector<qreal>{0.5, 1, 1}}) {
        wrong.pressures = pressures;
        document.pages.edit(0).appendElement(wrong.clone());
    }
    wrong.points.clear();
    document.pages.edit(0).appendElement(wrong.clone());
    const QByteArray xml = document.toQInkXml();
    QCOMPARE(xml.count("<stroke"), 3);
    Document read;
    QVERIFY(read.fromQInkXml(xml));
    QVERIFY(!read.wasRepaired());
    QCOMPARE(read.pages.at(0).elements().size(), size_t(3));
    QCOMPARE(elementAt<Stroke>(read, 1)->pressures, QVector<qreal>({0.5, 1}));
}

void TestDamagedFiles::mirroredStrokeKeepsItsWidth()
{
    Stroke mirrored;
    mirrored.penWidth = 2;
    mirrored.points = QPolygonF{QPointF(1, 2), QPointF(3, 4)};
    mirrored.pressures = {1, 1};
    mirrored.transform(QTransform::fromScale(-3, 3));
    QCOMPARE(mirrored.penWidth, 6.0);
}

void TestDamagedFiles::matricesArePutRight_data()
{
    QTest::addColumn<QByteArray>("matrix");
    QTest::addColumn<QTransform>("text");
    QTest::addColumn<QTransform>("image");
    QTest::newRow("sound") << QByteArray("1 0 0 0 1 0 5 6 1") << QTransform::fromTranslate(5, 6) << QTransform::fromTranslate(5, 6);
    QTest::newRow("nan") << QByteArray("nan nan nan nan nan nan nan nan nan") << QTransform() << QTransform();
    QTest::newRow("far off") << QByteArray("1 0 0 0 1 0 1e308 0 1") << QTransform() << QTransform();
    QTest::newRow("nothing left") << QByteArray("0 0 0 0 0 0 0 0 0") << QTransform() << QTransform();
    QTest::newRow("too short") << QByteArray("1 0 0") << QTransform() << QTransform();
    QTest::newRow("a perspective") << QByteArray("1 0 0.01 0 1 0 0 0 1") << QTransform() << QTransform();
    QTest::newRow("far too large") << QByteArray("9e6 0 0 0 9e6 0 0 0 1") << QTransform() << QTransform();
}

// A text or a picture whose place cannot be used is worth keeping: it lies at the page's corner.
void TestDamagedFiles::matricesArePutRight()
{
    QFETCH(QByteArray, matrix);
    QFETCH(QTransform, text);
    QFETCH(QTransform, image);
    QImage pixels(20, 10, QImage::Format_ARGB32);
    pixels.fill(Qt::red);
    QInkDoc::Image picture(QPointF(0, 0));
    picture.m_image = pixels;
    const QByteArray xml = qink("<text matrix=\"" + matrix + "\" color=\"#000000ff\" family=\"Sans\" size=\"12\">hello</text><image matrix=\"" + matrix + "\">"
                                + picture.fileData().toBase64() + "</image>");
    Document document;
    QVERIFY(document.fromQInkXml(xml));
    QCOMPARE(document.wasRepaired(), text.isIdentity());
    const auto *readText = elementAt<QInkDoc::Text>(document, 0);
    QVERIFY(readText);
    QCOMPARE(readText->m_transform, text);
    QCOMPARE(readText->m_text, QStringLiteral("hello"));
    const auto *readImage = elementAt<QInkDoc::Image>(document, 1);
    QVERIFY(readImage);
    QCOMPARE(readImage->m_transform, image);
    QCOMPARE(readImage->m_image.size(), pixels.size());
}

void TestDamagedFiles::textSizesAreBounded_data()
{
    QTest::addColumn<QByteArray>("attributes");
    QTest::addColumn<bool>("repaired");
    QTest::newRow("sound") << QByteArray("family=\"Sans\" size=\"14400\"") << false;
    QTest::newRow("not given") << QByteArray("family=\"Sans\"") << false;
    QTest::newRow("too large") << QByteArray("family=\"Sans\" size=\"1e6\"") << true;
    QTest::newRow("inf") << QByteArray("family=\"Sans\" size=\"inf\"") << true;
    QTest::newRow("below 0") << QByteArray("family=\"Sans\" size=\"-3\"") << true;
}

void TestDamagedFiles::textSizesAreBounded()
{
    QFETCH(QByteArray, attributes);
    QFETCH(bool, repaired);
    Document document;
    QVERIFY(document.fromQInkXml(qink("<text matrix=\"1 0 0 0 1 0 5 6 1\" color=\"#000000ff\" " + attributes + ">a</text>")));
    QCOMPARE(document.wasRepaired(), repaired);
    const auto *text = elementAt<QInkDoc::Text>(document, 0);
    QVERIFY(text);
    QVERIFY(text->m_font.pointSizeF() > 0 && text->m_font.pointSizeF() <= Page::MaxSide);
}

void TestDamagedFiles::pageSizesAreBounded_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("size");
    QTest::addColumn<QSizeF>("expected");
    QTest::addColumn<bool>("repaired");
    for (const char *suffix : {"qink", "xoj", "xopp"}) {
        const QString name = QString::fromLatin1(suffix);
        const auto row = [&](const char *what, const QByteArray &size, QSizeF expected, bool repaired) {
            QTest::addRow("%s, %s", suffix, what) << name << size << expected << repaired;
        };
        row("the largest", "width=\"14400\" height=\"1\"", QSizeF(14400, 1), false);
        row("not given", "", QSizeF(595, 842), false);
        row("too long", "width=\"595\" height=\"300000\"", QSizeF(595, 14400), true);
        row("too small", "width=\"0.001\" height=\"842\"", QSizeF(1, 842), true);
        row("inf", "width=\"inf\" height=\"100\"", QSizeF(595, 100), true);
        row("1e300", "width=\"100\" height=\"1e300\"", QSizeF(100, 842), true);
        row("0", "width=\"0\" height=\"100\"", QSizeF(595, 100), true);
        row("below 0", "width=\"-5\" height=\"100\"", QSizeF(595, 100), true);
        row("a word", "width=\"wide\" height=\"100\"", QSizeF(595, 100), true);
    }
}

void TestDamagedFiles::pageSizesAreBounded()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, size);
    QFETCH(QSizeF, expected);
    QFETCH(bool, repaired);
    Document document;
    bool told = false;
    QVERIFY(open(document, suffix == u"qink" ? qink("", size) : xournal("", size), suffix, told));
    QCOMPARE(QSizeF(document.pages.at(0).width(), document.pages.at(0).height()), expected);
    QCOMPARE(told, repaired);
}

void TestDamagedFiles::pixelsAreWithinAnInt()
{
    Page page;
    page.setWidth(Page::MaxSide);
    QCOMPARE(page.pixelWidth(2.0, 1.5), 43200);
    QCOMPARE(page.pixelWidth(1e9, 2.0), 1000000000);
    QCOMPARE(page.pixelHeight(1e300, 2.0), 1000000000);
    page.setWidth(std::numeric_limits<qreal>::infinity());
    page.setHeight(qQNaN());
    QCOMPARE(QSizeF(page.width(), page.height()), QSizeF(Page::MaxSide, 842.0));
}

void TestDamagedFiles::repairsAreForgottenOnceSaved()
{
    Document document;
    QVERIFY(document.fromQInkXml(qink(stroke("inf", "1", "1 2"))));
    QVERIFY(document.wouldLoseBySaving());
    document.savedAsOwn();
    QVERIFY(!document.wasRepaired());
    QVERIFY(document.fromQInkXml(qink(stroke("inf", "1", "1 2"))));
    QVERIFY(document.fromQInkXml(qink(stroke("1", "1", "1 2"))));
    QVERIFY(!document.wasRepaired()); // of the file read last
}

void TestDamagedFiles::papersOfAnySettingsAreDrawn_data()
{
    QTest::addColumn<QByteArray>("style");
    QTest::addColumn<QByteArray>("config");
    for (const char *style : {"ruled", "lined", "staves", "graph", "dotted", "isodotted", "isograph"}) {
        for (const char *config : {"r1=1", "r1=1e300", "r1=50,lw=1e300", "r1=50,m1=1e300", "r1=50,m1=-1e300", "r1=50,bli=1,blw=1e300", "r1=50,m1=9e8,rm=1"}) {
            QTest::addRow("%s %s", style, config) << QByteArray(style) << QByteArray(config);
        }
    }
}

// Whatever a paper's settings ask for on the largest page, a part of it is drawn soon: they ask for
// up to 200 million dots.
void TestDamagedFiles::papersOfAnySettingsAreDrawn()
{
    QFETCH(QByteArray, style);
    QFETCH(QByteArray, config);
    const QInkDoc::PageBackground paper = QInkDoc::PageBackground::fromXournal(QString::fromLatin1(style), QString::fromLatin1(config));
    // Past a page's longest side they are not taken: made ints, they would be out of range.
    QVERIFY(paper.spacing() <= Page::MaxSide);
    QVERIFY(paper.lineWidth() <= Page::MaxSide);
    QVERIFY(paper.boldLineWidth() <= Page::MaxSide);
    QVERIFY(std::abs(paper.margin()) <= Page::MaxSide);
    QImage image(144, 144, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(0.01, 0.01);
    QElapsedTimer timer;
    timer.start();
    paper.paint(painter, QSizeF(Page::MaxSide, Page::MaxSide), Qt::white, QRectF());
    // Two million dots, in a debug build with sanitizers on a slow machine; without the bound it
    // takes minutes and gigabytes.
    QVERIFY2(timer.elapsed() < 20000, qPrintable(QString::number(timer.elapsed())));
}

// A text of a .xopp at a place of no use comes in at the page's edge, and the user is told.
void TestDamagedFiles::placesOfAnXoppAreBounded()
{
    for (const bool sound : {true, false}) {
        Document document;
        bool repaired = false;
        QVERIFY(open(document,
                     xournal("<text font=\"Sans\" size=\"12\" x=\"" + QByteArray(sound ? "5" : "1e8") + "\" y=\"6\" color=\"black\">Hi</text>"),
                     QStringLiteral("xopp"),
                     repaired));
        QCOMPARE(repaired, !sound);
        QCOMPARE(elementAt<QInkDoc::Text>(document, 0)->m_transform, QTransform::fromTranslate(sound ? 5 : 0, 6));
    }
}

void TestDamagedFiles::outlineOfAVeryWideStroke()
{
    // The arc's step is 0, and the points asked for endless.
    const QPolygonF points{QPointF(0, 0), QPointF(10, 0), QPointF(10, 10)};
    const QPainterPath path = QInkDoc::strokeOutline(points, {1e18, 1e18}, 0.1);
    QVERIFY(!path.isEmpty());
    QVERIFY(path.elementCount() < 5000);
}

void TestDamagedFiles::xmlOfAnotherShapeIsRefused_data()
{
    QTest::addColumn<QByteArray>("xml");
    QTest::addColumn<bool>("accepted");
    const auto root = [](const QByteArray &inside) {
        return "<QInk docversion=\"8\">" + inside + "</QInk>";
    };
    const auto deep = [](int depth) {
        return QByteArray("<a>").repeated(depth) + QByteArray("</a>").repeated(depth);
    };
    const auto declared = [](const QByteArray &encoding) {
        return "<?xml version=\"1.0\" encoding=\"" + encoding + "\"?><a/>";
    };
    QByteArray namespaces;
    for (int i = 0; i < XmlBounds::MostNamespaces; ++i) {
        namespaces += " xmlns:n" + QByteArray::number(i) + "=\"u\"";
    }
    QTest::newRow("a document") << root("<page width=\"1\" height=\"1\"/>") << true;
    QTest::newRow("nothing") << QByteArray() << true;
    QTest::newRow("the most attributes") << root("<page" + attributes(XmlBounds::MostAttributes) + "/>") << true;
    QTest::newRow("one more") << root("<page" + attributes(XmlBounds::MostAttributes + 1) + "/>") << false;
    QTest::newRow("in single quotes") << root("<page" + attributes(XmlBounds::MostAttributes + 1).replace('"', '\'') + "/>") << false;
    QTest::newRow("many tags of few") << root(QByteArray("<page a=\"1\" b=\"2\"/>").repeated(100)) << true;
    QTest::newRow("after a > in a value") << root("<page z=\">\"" + attributes(XmlBounds::MostAttributes) + "/>") << false;
    QTest::newRow("after a quote in a comment") << root("<!-- \" ' --><page" + attributes(XmlBounds::MostAttributes + 1) + "/>") << false;
    QTest::newRow("after a quote in CDATA") << root("<![CDATA[<a \"]]><page" + attributes(XmlBounds::MostAttributes + 1) + "/>") << false;
    QTest::newRow("after an instruction") << root("<?p \"<\" ' ?><page" + attributes(XmlBounds::MostAttributes + 1) + "/>") << false;
    QTest::newRow("in a comment") << root("<!--<page" + attributes(XmlBounds::MostAttributes + 1) + "/>-->") << true;
    QTest::newRow("CDATA") << root("<![CDATA[<!x <a \" ]]><page/>") << true;
    QTest::newRow("the most namespaces") << "<a" + namespaces + "/>" << true;
    QTest::newRow("one more, elsewhere") << "<a" + namespaces + "><b xmlns=\"v\"/></a>" << false;
    QTest::newRow("one more, on a line") << "<a" + namespaces + "><b\nxmlns:q=\"v\"/></a>" << false;
    QTest::newRow("the deepest") << deep(XmlBounds::Deepest) << true;
    QTest::newRow("one deeper") << deep(XmlBounds::Deepest + 1) << false;
    QTest::newRow("a document type") << QByteArray("<!DOCTYPE a [<!ENTITY b \"c\">]><a>&b;</a>") << false;
    QTest::newRow("UTF-8") << declared("UTF-8") << true;
    QTest::newRow("utf-8") << declared("utf-8") << true;
    QTest::newRow("ISO-8859-1") << declared("ISO-8859-1") << true;
    QTest::newRow("windows-1252") << declared("windows-1252") << true;
    QTest::newRow("UTF-16 in 8 bits") << declared("UTF-16") << false;
    QTest::newRow("EBCDIC") << declared("IBM037") << false;
    const QString wide = QString::fromLatin1(root("<page" + attributes(XmlBounds::MostAttributes + 1) + "/>"));
    for (const auto encoding : {QStringConverter::Utf16LE, QStringConverter::Utf16BE, QStringConverter::Utf32LE, QStringConverter::Utf32BE}) {
        for (const bool mark : {false, true}) {
            QStringEncoder encoder(encoding, mark ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default);
            const QByteArray encoded = encoder(wide);
            QStringEncoder other(encoding, mark ? QStringConverter::Flag::WriteBom : QStringConverter::Flag::Default);
            const QByteArray sound = other(QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-16\"?><a>")
                                           + QStringLiteral("<b></b>").repeated(XmlBounds::Deepest) + QStringLiteral("</a>"));
            QTest::addRow("%s%s", QStringConverter::nameForEncoding(encoding), mark ? ", marked" : "") << encoded << false;
            QTest::addRow("%s%s, sound", QStringConverter::nameForEncoding(encoding), mark ? ", marked" : "") << sound << true;
        }
    }
}

void TestDamagedFiles::xmlOfAnotherShapeIsRefused()
{
    QFETCH(QByteArray, xml);
    QFETCH(bool, accepted);
    QCOMPARE(XmlBounds::accepts(xml), accepted);
}

void TestDamagedFiles::craftedFilesAreRefusedAtOnce_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("xml");
    constexpr int Many = 100000;
    // Each took a minute, or ended the program.
    const QByteArray page = "width=\"300\" height=\"200\"" + attributes(Many);
    const QByteArray nested = "<text>" + QByteArray("<b>").repeated(Many) + "</text>";
    QTest::newRow("attributes, .qink") << QStringLiteral("qink") << qink("", page);
    QTest::newRow("attributes, .xoj") << QStringLiteral("xoj") << xournal("", page);
    QTest::newRow("attributes, .xopp") << QStringLiteral("xopp") << xournal("", page);
    QTest::newRow("nested in a text, .qink") << QStringLiteral("qink") << qink(nested);
}

void TestDamagedFiles::craftedFilesAreRefusedAtOnce()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, xml);
    for (const QByteArray &content : {xml, QInkDoc::gzipCompress(xml)}) {
        QElapsedTimer timer;
        timer.start();
        Document document;
        bool repaired = false;
        QVERIFY(!open(document, content, suffix, repaired));
        QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
    }
    // The clipboard's.
    QVERIFY(!QInkDoc::Clipboard::elements(xml));
}

void TestDamagedFiles::emptyElementsAreLeftOut()
{
    Document document;
    QVERIFY(document.fromQInkXml(qink("<image/><text/><stroke/><text matrix=\"1 0 0 0 1 0 0 0 1\"></text>" + stroke("1", "1", "1 2"))));
    QCOMPARE(document.pages.at(0).elements().size(), size_t(1));
}

void TestDamagedFiles::objectsCount_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("xml");
    constexpr int Count = 20000;
    const QByteArray images = QByteArray("<image/>").repeated(Count);
    const QByteArray texts = QByteArray("<text/>").repeated(Count);
    const QByteArray pages = QByteArray("<page/>").repeated(Count);
    QTest::newRow("pictures, .qink") << QStringLiteral("qink") << qink(images);
    QTest::newRow("texts, .qink") << QStringLiteral("qink") << qink(texts);
    QTest::newRow("pages, .qink") << QStringLiteral("qink") << "<QInk docversion=\"8\">" + pages + "</QInk>";
    QTest::newRow("texts, .xopp") << QStringLiteral("xopp") << xournal(texts);
    QTest::newRow("pages, .xopp") << QStringLiteral("xopp") << "<xournal>" + pages + "</xournal>";
    QTest::newRow("strokes, .xoj") << QStringLiteral("xoj") << xournal(QByteArray("<stroke tool=\"pen\"/>").repeated(Count));
    QTest::newRow("pages, .xoj") << QStringLiteral("xoj") << "<xournal>" + pages + "</xournal>";
}

// What is made of a tag of a few bytes takes hundreds: the estimate knows, on one thread and on
// several.
void TestDamagedFiles::objectsCount()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, xml);
    constexpr qint64 AtLeast = 20000 * SizeLimit::ObjectBytes;
    QInkDoc::ReadThreads::setPieceBytes(1000);
    bool repaired = false;
    for (const bool threads : {false, true}) {
        QInkDoc::ReadThreads::setEnabled(threads);
        SizeLimit::setMachineMemoryForTests(0);
        SizeLimit::setAskAboveForTests(0);
        QInkDoc::LoadProgress progress;
        Document document;
        QVERIFY(open(document, xml, suffix, repaired, &progress));
        QVERIFY(progress.measured->needed() >= AtLeast);

        // Past what the XML alone could need where nothing is asked.
        SizeLimit::setAskAboveForTests(xml.size());
        QInkDoc::LoadProgress asking;
        std::atomic<int> asked = 0;
        asking.askToOpenLarge = [&asked](const SizeLimit::Size &) {
            ++asked;
            return false;
        };
        QVERIFY(!open(document, xml, suffix, repaired, &asking));
        QCOMPARE(asked.load(), 1);

        SizeLimit::setAskAboveForTests(0);
        SizeLimit::setMachineMemoryForTests(AtLeast);
        QInkDoc::LoadProgress stopping;
        QVERIFY(!open(document, xml, suffix, repaired, &stopping));
        QVERIFY(stopping.stoppedForSize);
    }
}

void TestDamagedFiles::cancelIsHeededWithinAPage_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::newRow(".qink") << QStringLiteral("qink");
    QTest::newRow(".xoj") << QStringLiteral("xoj");
    QTest::newRow(".xopp") << QStringLiteral("xopp");
}

// A page may be the whole document.
void TestDamagedFiles::cancelIsHeededWithinAPage()
{
    QFETCH(QString, suffix);
    constexpr int Count = 50000;
    const QByteArray strokes =
        (suffix == u"qink" ? stroke("1", "1 1", "1 2 3 4") : QByteArray("<stroke tool=\"pen\" color=\"black\" width=\"1\">1 2 3 4</stroke>")).repeated(Count);
    const QByteArray xml = suffix == u"qink" ? qink(strokes) : xournal(strokes);
    QInkDoc::LoadProgress progress;
    // At the next element, as one may be a large picture.
    QInkDoc::LoadProgress cancelled;
    SizeLimit::Gate gate(&cancelled);
    SizeLimit::ObjectCount count(gate);
    QVERIFY(count.addOne());
    cancelled.cancel();
    QVERIFY(!count.addOne());

    // Cancelled as the page begins, the last time anything is reported before its end; reading a
    // .xoj has no parts before.
    const int begins = suffix == u"xoj" ? 0 : 10;
    progress.onPercent = [&progress, begins](int percent) {
        if (percent >= begins) {
            progress.cancel();
        }
    };
    QInkDoc::LoadProgress whole;
    Document document;
    bool repaired = false;
    QElapsedTimer timer;
    timer.start();
    QVERIFY(open(document, xml, suffix, repaired, &whole));
    const qint64 all = timer.restart();
    QVERIFY(!open(document, xml, suffix, repaired, &progress));
    QVERIFY2(timer.elapsed() < all / 2, qPrintable(QStringLiteral("%1 ms of %2").arg(timer.elapsed()).arg(all)));
}

QTEST_MAIN(TestDamagedFiles)
#include "tst_damagedfiles.moc"
