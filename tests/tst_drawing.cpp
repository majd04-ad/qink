// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// How strokes look, and how pages are drawn: compared with pictures of how they looked before
// they were drawn faster.

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pagerenderer.h"
#include "app/canvas/tools/shapegeometry.h"
#include "core/model/page.h"
#include "core/model/pagebackground.h"
#include "core/model/stroke.h"
#include "lookcompare.h"

#include <QDir>
#include <QPainter>
#include <QThread>
#include <QtTest>

#include <cmath>
#include <memory>

using QInkDoc::Stroke;

namespace
{

// The same numbers on every platform (the standard distributions differ between libraries).
class Numbers
{
public:
    explicit Numbers(quint64 seed)
        : m_state(seed * 6364136223846793005ULL + 1442695040888963407ULL)
    {
    }
    double next(double from, double to)
    {
        m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
        return from + (to - from) * static_cast<double>(m_state >> 11) / 9007199254740992.0;
    }

private:
    quint64 m_state;
};

Stroke strokeOf(QColor color, qreal width)
{
    Stroke stroke;
    stroke.color = color;
    stroke.penWidth = width;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke;
}

// Handwriting: a smooth wandering line, points about 1.2 points apart, as a pen gives them.
Stroke hand(quint64 seed, int count, bool pressure, QColor color = Qt::black, qreal width = 2.5)
{
    Numbers numbers(seed);
    Stroke stroke = strokeOf(color, width);
    QPointF at(120, 150);
    qreal angle = numbers.next(0, 6.28);
    qreal turn = 0;
    qreal p = 0.8;
    for (int i = 0; i < count; ++i) {
        stroke.points.append(at);
        stroke.pressures.append(pressure ? p : 1.0);
        turn = 0.8 * turn + numbers.next(-0.25, 0.25);
        angle += turn;
        at += QPointF(std::cos(angle), std::sin(angle) * 0.8) * numbers.next(0.8, 1.6) * 2.0;
        p = std::clamp(p + numbers.next(-0.06, 0.06), 0.3, 1.0);
    }
    return stroke;
}

Stroke loop(QColor color, int fill)
{
    Stroke stroke = strokeOf(color, 2.0);
    for (int i = 0; i <= 80; ++i) {
        const qreal a = i * 6.2832 / 80;
        stroke.points.append(QPointF(200 + 110 * std::cos(a), 150 + 80 * std::sin(a) + 15 * std::sin(3 * a)));
        stroke.pressures.append(0.6 + 0.4 * std::sin(a * 2) * std::sin(a * 2));
    }
    stroke.fill = fill;
    return stroke;
}

Stroke strokeCase(const QString &name)
{
    if (name == u"pressure") {
        return hand(1, 70, true);
    }
    if (name == u"oneWidth") {
        return hand(2, 70, false);
    }
    if (name == u"highlighter") {
        Numbers numbers(3);
        Stroke stroke = strokeOf(QColor(255, 230, 0, 0x7f), 8.46);
        for (int i = 0; i < 100; ++i) {
            stroke.points.append(QPointF(40 + i * 3.2, 150 + numbers.next(-0.3, 0.3) + 6 * std::sin(i * 0.05)));
            stroke.pressures.append(1.0);
        }
        return stroke;
    }
    if (name == u"filled") {
        return loop(QColor(20, 60, 200), 80);
    }
    if (name == u"filledSeeThrough") {
        return loop(QColor(200, 30, 30, 150), 80);
    }
    if (name == u"dot") {
        Stroke stroke = strokeOf(Qt::black, 6.0);
        stroke.points.append(QPointF(200, 150));
        stroke.pressures.append(0.9);
        return stroke;
    }
    if (name == u"twoPoints") {
        Stroke stroke = strokeOf(Qt::darkGreen, 4.0);
        stroke.points = QPolygonF({QPointF(60, 80), QPointF(330, 230)});
        stroke.pressures = {0.5, 1.0};
        return stroke;
    }
    if (name == u"hairpin") {
        Stroke stroke = strokeOf(Qt::black, 5.0);
        stroke.points = QPolygonF({QPointF(50, 140), QPointF(200, 140), QPointF(350, 142), QPointF(200, 150), QPointF(50, 152)});
        stroke.pressures = {0.6, 0.8, 1.0, 0.8, 0.6};
        return stroke;
    }
    if (name == u"zeroPressureRun") {
        Stroke stroke = hand(4, 60, true);
        for (int i = 25; i < 32; ++i) {
            stroke.pressures[i] = 0.0;
        }
        return stroke;
    }
    if (name == u"repeatedPoints") {
        Stroke stroke = strokeOf(Qt::black, 3.0);
        for (const QPointF point : {QPointF(100, 100), QPointF(100, 100), QPointF(100, 100), QPointF(180, 160), QPointF(180, 160), QPointF(300, 120)}) {
            stroke.points.append(point);
            stroke.pressures.append(0.8);
        }
        return stroke;
    }
    if (name == u"dashed") {
        Stroke stroke = hand(5, 70, true);
        stroke.pattern = QInkDoc::dashLinePattern;
        return stroke;
    }
    if (name == u"flatEnds") {
        Stroke stroke = hand(6, 70, true);
        stroke.capStyle = Qt::FlatCap;
        return stroke;
    }
    return Stroke();
}

const QStringList caseNames{QStringLiteral("pressure"),
                            QStringLiteral("oneWidth"),
                            QStringLiteral("highlighter"),
                            QStringLiteral("filled"),
                            QStringLiteral("filledSeeThrough"),
                            QStringLiteral("dot"),
                            QStringLiteral("twoPoints"),
                            QStringLiteral("hairpin"),
                            QStringLiteral("zeroPressureRun"),
                            QStringLiteral("repeatedPoints"),
                            QStringLiteral("dashed"),
                            QStringLiteral("flatEnds")};

// One case drawn on white, 400 x 300 points at this scale (zoom times display scale).
QImage lookCase(const QString &name, qreal scale)
{
    QImage image(QSize(400, 300) * scale, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    strokeCase(name).paint(painter, scale);
    return image;
}

QString referencePath(const QString &name, qreal scale)
{
    return QStringLiteral(QINK_TEST_DATA_DIR "/look/%1@%2.png").arg(name, QString::number(scale));
}

// Strokes whose round ends and joints a drawing could lose: an arrow's barbs turn back exactly on
// themselves, pressure rises and falls over points close together as the pen goes down and up, a
// long stroke is cut into pieces.
Stroke coverageCase(const QString &name, qreal &scale)
{
    scale = 1.0;
    Stroke stroke = strokeOf(Qt::black, 2.0);
    const auto even = [&stroke]() {
        stroke.pressures = QVector<qreal>(stroke.points.size(), 1.0);
    };
    if (name == QLatin1String("arrow") || name == QLatin1String("double arrow")) {
        stroke.points = shapePoints(name == QLatin1String("arrow") ? Shape::Arrow : Shape::DoubleArrow, QPointF(60, 60), QPointF(300, 220), 2.0, false);
        even();
        scale = 3.0;
    } else if (name == QLatin1String("reversal")) {
        stroke.points = {QPointF(50, 150), QPointF(300, 150), QPointF(100, 150)};
        stroke.penWidth = 20.0;
        even();
    } else if (name.startsWith(QLatin1String("pen down and up"))) {
        // Pressure rising over 12 points, 0.02 to 0.15 apart, a line, and falling again.
        const QStringList parts = name.split(QLatin1Char(' '));
        stroke.penWidth = parts.at(4).toDouble();
        scale = parts.at(5).toDouble();
        QPointF at(80, 150);
        for (int i = 0; i < 12; ++i) {
            stroke.points.append(at);
            stroke.pressures.append(0.1 + 0.9 * i / 11.0);
            at += QPointF(0.02 + 0.13 * i / 11.0, 0.01 * i);
        }
        for (int i = 0; i < 20; ++i) {
            at += QPointF(4, 0.5);
            stroke.points.append(at);
            stroke.pressures.append(1.0);
        }
        for (int i = 11; i >= 0; --i) {
            at += QPointF(0.02 + 0.13 * i / 11.0, -0.01 * i);
            stroke.points.append(at);
            stroke.pressures.append(0.1 + 0.9 * i / 11.0);
        }
    } else if (name == QLatin1String("cut at a turn")) {
        for (int i = 0; i <= 64; ++i) {
            stroke.points.append(QPointF(40 + i * 4.0, 100));
        }
        stroke.points.append(QPointF(40 + 60 * 4.0, 103)); // turns back right where it is cut
        stroke.points.append(QPointF(40, 106));
        stroke.penWidth = 6.0;
        even();
        scale = 2.0;
    } else if (name == QLatin1String("tap")) {
        Numbers numbers(187);
        QPointF at(150, 150);
        for (int i = 0; i < 30; ++i) {
            stroke.points.append(at);
            stroke.pressures.append(0.2 + 0.8 * std::sin(M_PI * i / 29.0));
            at += QPointF(numbers.next(-0.08, 0.08), numbers.next(-0.08, 0.08));
        }
        stroke.penWidth = 8.0;
        scale = 3.0;
    }
    return stroke;
}

// A stroke as it was drawn before: a line per segment, each with round ends.
void paintAsSegments(QPainter &painter, const Stroke &stroke, qreal zoom)
{
    QPen pen(stroke.color);
    pen.setCapStyle(Qt::RoundCap);
    for (qsizetype j = 1; j < stroke.points.size(); ++j) {
        pen.setWidthF(zoom * stroke.penWidth * (stroke.pressures.at(j - 1) + stroke.pressures.at(j)) / 2.0);
        painter.setPen(pen);
        painter.drawLine(zoom * stroke.points.at(j - 1), zoom * stroke.points.at(j));
    }
}

// A page of handwriting on lined paper: strokes words long, from a seed.
std::shared_ptr<const QInkDoc::Page> pageOf(int strokes, quint64 seed = 1)
{
    auto page = std::make_shared<QInkDoc::Page>();
    page->setBackground(QInkDoc::PageBackground::fromXournal(u"lined", u""));
    Numbers numbers(seed);
    for (int i = 0; i < strokes; ++i) {
        Stroke stroke = hand(seed + static_cast<quint64>(i), 30, true);
        const QPointF shift(numbers.next(-80, 400), numbers.next(-100, 650));
        for (QPointF &point : stroke.points) {
            point += shift;
        }
        page->appendElement(std::make_unique<Stroke>(stroke));
    }
    return page;
}

// A picture standing in for a PDF page's, at the page's size in pixels.
QImage pdfPicture(QSize size)
{
    QImage picture(size, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&picture);
    QLinearGradient gradient(0, 0, size.width(), size.height());
    gradient.setColorAt(0, QColor(250, 240, 220));
    gradient.setColorAt(1, QColor(220, 230, 250));
    painter.fillRect(picture.rect(), gradient);
    return picture;
}

PageDrawRequest requestOf(std::shared_ptr<const QInkDoc::Page> page, size_t pageNum = 0, QRectF region = QRectF())
{
    PageDrawRequest request;
    request.pageNum = pageNum;
    request.page = std::move(page);
    request.settings.zoom = 1.5;
    request.settings.devicePixelRatio = 1.25;
    request.region = region;
    return request;
}

} // namespace

class TestDrawing : public QObject
{
    Q_OBJECT

private slots:
    void strokesLookAsBefore_data();
    void strokesLookAsBefore();
    void strokeDrawsAsOneShape();
    void noInkGoesMissing_data();
    void noInkGoesMissing();
    void strokeOfNoWidthIsAHairline();
    void queueDrawsAsTheRendererDoes();
    void queueDrawsRegions();
    void queueDropsRequestsNoLongerWanted();
    void queueStopsAStaleJob();
    void queueNeverDrawsOnTheMainThread();
    void queueDrawsAtOnceWhenNotThreaded();
    void queueHasOneThreadOnOneCore();
};

void TestDrawing::strokesLookAsBefore_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<qreal>("scale");
    for (const QString &name : caseNames) {
        for (const qreal scale : {1.0, 3.125, 6.0}) {
            QTest::addRow("%s at %g", qPrintable(name), scale) << name << scale;
        }
    }
}

// Each kind of stroke looks as it did before strokes were drawn faster, within a tolerance: the
// mean difference at most 1 in 255, and no more than 0.1 % of pixels more than 48 apart.
void TestDrawing::strokesLookAsBefore()
{
    QFETCH(QString, name);
    QFETCH(qreal, scale);
    const QImage drawn = lookCase(name, scale);
    if (qEnvironmentVariableIsSet("QINK_WRITE_LOOK_REFERENCES")) {
        QDir().mkpath(QStringLiteral(QINK_TEST_DATA_DIR "/look"));
        QVERIFY(drawn.save(referencePath(name, scale)));
        QSKIP("reference written");
    }
    const QImage reference(referencePath(name, scale));
    QVERIFY2(!reference.isNull(), qPrintable(referencePath(name, scale)));
    const LookDifference difference = lookDifference(drawn, reference);
    QVERIFY2(difference.mean <= 1.0 && difference.overFraction <= 0.001,
             qPrintable(QStringLiteral("mean %1, %2 % of pixels over").arg(difference.mean).arg(difference.overFraction * 100)));
}

// A solid stroke with round ends reaches the paint engine as one shape, not a line per segment.
void TestDrawing::strokeDrawsAsOneShape()
{
    // Opaque: its outline's pieces, filled one by one; no line per segment.
    CallCounter opaque;
    QPainter painter(&opaque);
    painter.setRenderHints(PageRenderer::RenderHints);
    hand(7, 50, true).paint(painter, 3.0);
    painter.end();
    QCOMPARE(opaque.lines, 0);
    QCOMPARE(opaque.paths, 0);
    QVERIFY(opaque.polygons >= 1);

    // See-through: one path, so that no piece lies over another.
    CallCounter seeThrough;
    painter.begin(&seeThrough);
    painter.setRenderHints(PageRenderer::RenderHints);
    Stroke stroke = hand(7, 50, true);
    stroke.color.setAlpha(128);
    stroke.paint(painter, 3.0);
    painter.end();
    QCOMPARE(seeThrough.lines, 0);
    QCOMPARE(seeThrough.polygons, 0);
    QCOMPARE(seeThrough.paths, 1);
}

void TestDrawing::noInkGoesMissing_data()
{
    QTest::addColumn<QString>("name");
    for (const char *name :
         {"arrow", "double arrow", "reversal", "pen down and up 12 1", "pen down and up 5 2", "pen down and up 2.5 3.125", "cut at a turn", "tap"}) {
        QTest::newRow(name) << QString::fromLatin1(name);
    }
}

// Where a line per segment, as strokes were drawn before, inked a pixel fully, the stroke drawn now
// inks it too: no round end, joint or turn left out. (The look tests above allow a few pixels
// anywhere, which a lost round end fits within.)
void TestDrawing::noInkGoesMissing()
{
    QFETCH(QString, name);
    qreal scale = 1.0;
    const Stroke stroke = coverageCase(name, scale);
    QImage before(QSize(400, 300) * scale, QImage::Format_ARGB32_Premultiplied);
    before.fill(Qt::white);
    QImage now = before;
    QPainter painter(&before);
    painter.setRenderHints(PageRenderer::RenderHints);
    paintAsSegments(painter, stroke, scale);
    painter.end();
    painter.begin(&now);
    painter.setRenderHints(PageRenderer::RenderHints);
    stroke.paint(painter, scale);
    painter.end();
    int missing = 0;
    for (int y = 0; y < now.height(); ++y) {
        for (int x = 0; x < now.width(); ++x) {
            missing += qGray(before.pixel(x, y)) <= 55 && qGray(now.pixel(x, y)) > 205 ? 1 : 0;
        }
    }
    QCOMPARE(missing, 0);
}

// A stroke of no width, or pressed with none, shows as the thinnest line, as it always has and as
// it does in a PDF: not invisible yet still there to select and erase.
void TestDrawing::strokeOfNoWidthIsAHairline()
{
    Stroke stroke = strokeOf(Qt::black, 2.0);
    stroke.points = {QPointF(20, 20), QPointF(120, 60), QPointF(200, 30)};
    stroke.pressures = {0.0, 0.0, 0.0};
    QImage image(QSize(240, 100), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHints(PageRenderer::RenderHints);
    stroke.paint(painter, 1.0);
    painter.end();
    QVERIFY(qGray(image.pixel(70, 40)) < 200); // halfway along the first segment
}

// A page drawn on a worker is the picture the renderer draws on the main thread: paper, lines, the
// PDF page's picture and the ink.
void TestDrawing::queueDrawsAsTheRendererDoes()
{
    PageDrawRequest request = requestOf(pageOf(300));
    request.pdf = pdfPicture(QSize(request.page->pixelWidth(1.5, 1.25), request.page->pixelHeight(1.5, 1.25)));
    PageDrawQueue queue;
    QList<PageDrawResult> results;
    connect(&queue, &PageDrawQueue::drawn, this, [&results](const PageDrawResult &result) {
        results.append(result);
    });
    queue.request({request});
    QTRY_COMPARE(results.size(), 1);
    const QImage expected = PageRenderer::draw(*request.page, request.settings, QRectF(), request.pdf);
    QCOMPARE(results.first().image.size(), QSize(request.page->pixelWidth(1.5, 1.25), request.page->pixelHeight(1.5, 1.25)));
    QCOMPARE(results.first().image, expected);
    QCOMPARE(results.first().request.pageNum, size_t(0));
}

// A region of a page is drawn alone, on whole device pixels, as the renderer draws it.
void TestDrawing::queueDrawsRegions()
{
    const QRectF region(100.3, 200.6, 150, 90);
    const PageDrawRequest request = requestOf(pageOf(300), 2, region);
    PageDrawQueue queue;
    QList<PageDrawResult> results;
    connect(&queue, &PageDrawQueue::drawn, this, [&results](const PageDrawResult &result) {
        results.append(result);
    });
    queue.request({request});
    QTRY_COMPARE(results.size(), 1);
    const QRect pixels = QRectF(region.topLeft() * 1.25, region.bottomRight() * 1.25).toAlignedRect();
    QCOMPARE(results.first().image.size(), pixels.size());
    QCOMPARE(results.first().image, PageRenderer::draw(*request.page, request.settings, region, QImage()));
    QCOMPARE(results.first().request.region, region);
}

// Requests no longer wanted are dropped: those waiting are never drawn.
void TestDrawing::queueDropsRequestsNoLongerWanted()
{
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    std::vector<PageDrawRequest> wanted;
    for (size_t i = 0; i < 10; ++i) {
        wanted.push_back(requestOf(pageOf(3000, i), i));
    }
    queue.request(wanted);
    queue.request({});
    QCOMPARE(queue.waiting(), 0);
    QTRY_COMPARE(queue.running(), 0);
    QCoreApplication::processEvents();
    QVERIFY2(drawn <= PageDrawQueue::threadsFor(QThread::idealThreadCount()), qPrintable(QString::number(drawn)));
}

// A page being drawn that is no longer wanted stops between its elements: its picture never comes,
// and its copy of the page is let go.
void TestDrawing::queueStopsAStaleJob()
{
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    PageDrawRequest request = requestOf(pageOf(40000));
    request.settings.zoom = 4.0;
    std::weak_ptr<const QInkDoc::Page> page = request.page;
    queue.request({request});
    request = PageDrawRequest();
    QTRY_COMPARE(queue.running(), 1);
    queue.request({});
    QTRY_VERIFY(page.expired());
    QCOMPARE(queue.running(), 0);
    QCoreApplication::processEvents();
    QCOMPARE(drawn, 0);
}

void TestDrawing::queueNeverDrawsOnTheMainThread()
{
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    queue.request({requestOf(pageOf(200, 1), 0), requestOf(pageOf(200, 2), 1), requestOf(pageOf(200, 3), 2)});
    QTRY_COMPARE(drawn, 3);
    QCOMPARE(queue.drawnOnMainThread(), 0);
}

// Not threaded (tests that need pictures at once, the benchmark): drawn before request() returns.
void TestDrawing::queueDrawsAtOnceWhenNotThreaded()
{
    PageDrawQueue::setThreaded(false);
    PageDrawQueue queue;
    int drawn = 0;
    connect(&queue, &PageDrawQueue::drawn, this, [&drawn](const PageDrawResult &) {
        ++drawn;
    });
    queue.request({requestOf(pageOf(50))});
    PageDrawQueue::setThreaded(true);
    QCOMPARE(drawn, 1);
    QCOMPARE(queue.waiting(), 0);
}

// One core left to the main thread and the pen, and at least one worker on a machine of one core.
void TestDrawing::queueHasOneThreadOnOneCore()
{
    QCOMPARE(PageDrawQueue::threadsFor(1), 1);
    QCOMPARE(PageDrawQueue::threadsFor(2), 1);
    QCOMPARE(PageDrawQueue::threadsFor(8), 7);
}

QTEST_MAIN(TestDrawing)
#include "tst_drawing.moc"
