// Review evidence for F-054 and F-056 (canvas and drawing): what one pen move costs, and what the
// repaint after it costs, by what is on the page, by the length of the stroke and by the number of
// pages. Times are CPU time of the GUI thread (CLOCK_THREAD_CPUTIME_ID, so Linux or macOS).
//
// Links QInkApp:  qink_add_test(tst_penpathcost QInkApp)  and, as for tst_commands,
// target_sources(tst_penpathcost PRIVATE cursors.qrc). Build it optimized (RelWithDebInfo) for
// numbers to compare with ADR 0042. `bench` prints the table; the two other functions fail now.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QPaintEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabletEvent>
#include <QTest>

#include <cmath>
#include <ctime>

namespace
{
const QPointingDevice *stylus()
{
    static const QPointingDevice pen(QStringLiteral("test stylus"), 1001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    return &pen;
}

double threadCpuMs()
{
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

struct PaintCounter : QObject {
    int paints = 0;
    qint64 area = 0;
    qint64 largest = 0;
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Paint) {
            ++paints;
            const QRect r = static_cast<QPaintEvent *>(event)->region().boundingRect();
            const qint64 a = qint64(r.width()) * r.height();
            area += a;
            largest = std::max(largest, a);
        }
        return false;
    }
};

struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
    }
    void tablet(QEvent::Type type, QPointF pos, qreal pressure = 0.6)
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type, stylus(), pos, widget->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(widget, &event);
    }
};

QInkDoc::Document blankPages(int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < count; ++i) {
        document.pages.push_back(QInkDoc::Page());
    }
    return document;
}

void addStrokes(QInkDoc::Document &document, size_t pageNum, int count)
{
    QInkDoc::Page &page = document.pages.edit(pageNum);
    for (int s = 0; s < count; ++s) {
        QInkDoc::Stroke stroke;
        stroke.pattern = QInkDoc::solidLinePattern;
        stroke.penWidth = 1.41;
        stroke.color = Qt::black;
        const qreal x0 = 30 + (s % 50) * 10.5;
        const qreal y0 = 30 + (s / 50) * 13.0;
        for (int i = 0; i < 50; ++i) {
            stroke.points.append(QPointF(x0 + i * 0.2, y0 + 5 * std::sin(i * 0.4)));
            stroke.pressures.append(0.5 + 0.3 * std::sin(i * 0.2));
        }
        page.appendElement(stroke.clone());
    }
}

struct Result {
    double first = 0; // ms per event, first tenth
    double last = 0; // last tenth
    double mean = 0;
    double meanWithPaint = 0;
    int paints = 0;
    qint64 meanArea = 0;
    qint64 largest = 0;
};

// Draws one stroke of `moves` pen moves near the middle of the view; returns ms per event.
Result drawStroke(Canvas &canvas, int moves, bool flushPaints)
{
    Widget *w = canvas.widget;
    QWidget *viewport = canvas.area.viewport();
    const QPointF centre = w->mapFrom(viewport, viewport->rect().center());
    PaintCounter counter;
    w->installEventFilter(&counter);
    const auto at = [&](int i) {
        const qreal t = i * 0.01;
        return centre + QPointF(180 * std::sin(3 * t), 150 * std::sin(2 * t + 0.5));
    };
    canvas.tablet(QEvent::TabletPress, at(0));
    Result result;
    std::vector<double> costs;
    costs.reserve(size_t(moves));
    double paintTotal = 0;
    for (int i = 1; i <= moves; ++i) {
        const double t0 = threadCpuMs();
        canvas.tablet(QEvent::TabletMove, at(i));
        const double t1 = threadCpuMs();
        costs.push_back(t1 - t0);
        if (flushPaints) {
            QCoreApplication::processEvents();
            paintTotal += threadCpuMs() - t1;
        }
    }
    canvas.tablet(QEvent::TabletRelease, at(moves), 0.0);
    w->removeEventFilter(&counter);
    const size_t tenth = costs.size() / 10;
    double sum = 0;
    for (size_t i = 0; i < costs.size(); ++i) {
        sum += costs[i];
        if (i < tenth) {
            result.first += costs[i] / tenth;
        }
        if (i >= costs.size() - tenth) {
            result.last += costs[i] / tenth;
        }
    }
    result.mean = sum / costs.size();
    result.meanWithPaint = (sum + paintTotal) / costs.size();
    result.paints = counter.paints;
    result.meanArea = counter.paints ? counter.area / counter.paints : 0;
    result.largest = counter.largest;
    return result;
}
}

class TestPenBench : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        PageDrawQueue::setThreaded(false);
    }

    // F-056: fails now. The 8,000th pen move of one stroke costs many times what the first ones do.
    void penEventCostDoesNotGrowWithTheStroke()
    {
        Canvas canvas;
        canvas.widget->setDocument(blankPages(1));
        canvas.widget->zoomTo(1.0);
        QCoreApplication::processEvents();
        QTest::qWait(50);
        const Result r = drawStroke(canvas, 8000, false);
        qInfo().noquote() << QStringLiteral("one stroke of 8000 pen moves: first 800 moves %1 ms each, last 800 moves %2 ms each").arg(r.first, 0, 'f', 4).arg(r.last, 0, 'f', 4);
        QVERIFY2(r.last < 3 * r.first, "the cost of a pen move grows with the number of points the stroke already has");
    }

    // F-054: fails now. The repaint after a pen move costs thousands of times more with 3,000 pages.
    void repaintWhileDrawingDoesNotGrowWithThePageCount()
    {
        double perRepaint[2] = {0, 0};
        const int pageCounts[2] = {1, 3000};
        for (int k = 0; k < 2; ++k) {
            Canvas canvas;
            canvas.widget->setDocument(blankPages(pageCounts[k]));
            canvas.widget->zoomTo(1.0);
            QCoreApplication::processEvents();
            QTest::qWait(50);
            const Result r = drawStroke(canvas, 200, true);
            perRepaint[k] = r.meanWithPaint - r.mean;
            qInfo().noquote() << QStringLiteral("%1 page(s): %2 ms for the repaint after a pen move (%3 repaints of %4 px on average)").arg(pageCounts[k]).arg(perRepaint[k], 0, 'f', 4).arg(r.paints).arg(r.meanArea);
        }
        QVERIFY2(perRepaint[1] < 20 * perRepaint[0], "the repaint under the pen costs far more in a long document");
    }
    void bench_data()
    {
        QTest::addColumn<int>("pages");
        QTest::addColumn<int>("strokesOnPage");
        QTest::addColumn<int>("penPage");
        QTest::addColumn<int>("moves");
        QTest::newRow("1 blank page") << 1 << 0 << 0 << 2000;
        QTest::newRow("1 page, 3000 strokes") << 1 << 3000 << 0 << 2000;
        QTest::newRow("300 pages, pen on first") << 300 << 0 << 0 << 2000;
        QTest::newRow("100 pages, pen on 50") << 100 << 0 << 50 << 2000;
        QTest::newRow("500 pages, pen on 250") << 500 << 0 << 250 << 2000;
        QTest::newRow("1000 pages, pen on 500") << 1000 << 0 << 500 << 2000;
        QTest::newRow("2000 pages, pen on 1000") << 2000 << 0 << 1000 << 2000;
        QTest::newRow("3000 pages, pen on first") << 3000 << 0 << 0 << 2000;
        QTest::newRow("3000 pages, pen on 1500") << 3000 << 0 << 1500 << 2000;
        QTest::newRow("5421 pages, pen on 2700") << 5421 << 0 << 2700 << 2000;
        QTest::newRow("1 blank page, 8000 moves") << 1 << 0 << 0 << 8000;
    }
    void bench()
    {
        QFETCH(int, pages);
        QFETCH(int, strokesOnPage);
        QFETCH(int, penPage);
        QFETCH(int, moves);
        for (const bool flush : {false, true}) {
            Canvas canvas;
            QInkDoc::Document document = blankPages(pages);
            if (strokesOnPage > 0) {
                addStrokes(document, size_t(penPage), strokesOnPage);
            }
            canvas.widget->setDocument(document);
            canvas.widget->zoomTo(1.0);
            canvas.widget->scrollDocumentToPageNum(size_t(penPage));
            QCoreApplication::processEvents();
            QTest::qWait(50);
            const int n = (flush && (pages >= 300 || moves > 2000)) ? 200 : moves;
            const Result r = drawStroke(canvas, n, flush);
            qInfo().noquote() << QStringLiteral("%1 | paints flushed: %2 | per event: first tenth %3 ms, last tenth %4 ms, mean %5 ms | with repaint %6 ms | paints %7, mean area %8 px, largest %9 px")
                                     .arg(QString::fromLatin1(QTest::currentDataTag()))
                                     .arg(flush)
                                     .arg(r.first, 0, 'f', 4)
                                     .arg(r.last, 0, 'f', 4)
                                     .arg(r.mean, 0, 'f', 4)
                                     .arg(r.meanWithPaint, 0, 'f', 4)
                                     .arg(r.paints)
                                     .arg(r.meanArea)
                                     .arg(r.largest);
        }
    }
};

QTEST_MAIN(TestPenBench)
#include "tst_penpathcost.moc"
