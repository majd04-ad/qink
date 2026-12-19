// Review evidence for F-057, F-058 and F-059 (canvas and drawing): limits of the canvas.
//
// Links QInkApp:  qink_add_test(tst_canvaslimits QInkApp)  and, as for tst_commands,
// target_sources(tst_canvaslimits PRIVATE cursors.qrc). Run on the offscreen platform.
// visiblePagePictureIsBounded and selectionPictureFollowsTheDisplayScale are meant to be run
// with QT_SCALE_FACTOR=2 and 2.5 as well. Needs about 3 GB of memory at QT_SCALE_FACTOR=2.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTest>

#include <cmath>
#include <ctime>

namespace
{
struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
    }
};

double guiThreadCpuMs()
{
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

// The most memory the process has held so far, in MB (Linux; 0 elsewhere).
qint64 peakMemoryMb()
{
    QFile status(QStringLiteral("/proc/self/status"));
    if (status.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = status.readAll().split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith("VmHWM:")) {
                return line.mid(6).trimmed().split(' ').first().toLongLong() / 1024;
            }
        }
    }
    return 0;
}

QInkDoc::Document blankPages(int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < count; ++i) {
        document.pages.push_back(QInkDoc::Page()); // 595 x 842 pt
    }
    return document;
}

// Ten short strokes from the top left to the bottom right of the first page.
void addStrokes(QInkDoc::Document &document)
{
    QInkDoc::Page &page = document.pages.edit(0);
    for (int s = 0; s < 10; ++s) {
        QInkDoc::Stroke stroke;
        stroke.pattern = QInkDoc::solidLinePattern;
        stroke.penWidth = 1.41;
        stroke.color = Qt::black;
        for (int i = 0; i < 20; ++i) {
            stroke.points.append(QPointF(10 + s * 57.0 + i, 10 + s * 82.0 + 5 * std::sin(i * 0.4)));
            stroke.pressures.append(1.0);
        }
        page.appendElement(stroke.clone());
    }
}
}

class TestCanvasLimits : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        PageDrawQueue::setThreaded(false);
    }

    // F-057: fails now. 6,000 pages at zoom 3.4 need 17,237,990 px; a QWidget is at most
    // 16,777,215 px high.
    void lastPageCanBeReached()
    {
        const int pages = 6000;
        Canvas canvas;
        canvas.widget->setDocument(blankPages(pages));
        canvas.widget->zoomTo(3.4);
        QTest::qWait(300);
        const int wanted = canvas.widget->pageLayout().canvasSize().height();
        canvas.widget->pageLast();
        QCoreApplication::processEvents();
        qInfo() << "the canvas should be" << wanted << "px high, the widget is" << canvas.widget->height() << "; after Last Page the page shown is number" << canvas.widget->currentPage() + 1 << "of" << pages;
        QCOMPARE(canvas.widget->height(), wanted);
        QCOMPARE(canvas.widget->currentPage(), size_t(pages - 1));
    }

    // F-058: fails now (642 MB, 1.4 s of the GUI thread on an optimized build).
    void selectionPictureIsBounded()
    {
        Canvas canvas;
        QInkDoc::Document document = blankPages(1);
        addStrokes(document);
        canvas.widget->setDocument(document);
        canvas.widget->zoomTo(10.0);
        QTest::qWait(300);
        const double before = guiThreadCpuMs();
        canvas.widget->selectAll();
        const double took = guiThreadCpuMs() - before;
        const QImage &picture = canvas.widget->editor().selection().buffer();
        qInfo() << "Select All of 10 short strokes at zoom 10: selection picture" << picture.size() << "=" << picture.sizeInBytes() / 1000000 << "MB," << took << "ms of the GUI thread";
        QVERIFY2(picture.sizeInBytes() <= qsizetype(256) * 1024 * 1024, "the selection's picture alone is larger than ADR 0042's whole budget for kept pages");
    }

    // F-058: fails at every display scale but 2: the selection's picture has 2 x zoom pixels a
    // point, the screen has zoom x devicePixelRatio.
    void selectionPictureFollowsTheDisplayScale()
    {
        Canvas canvas;
        QInkDoc::Document document = blankPages(1);
        addStrokes(document);
        canvas.widget->setDocument(document);
        canvas.widget->zoomTo(2.0);
        QTest::qWait(300);
        canvas.widget->selectAll();
        const QInkDoc::Selection &selection = canvas.widget->editor().selection();
        const qreal perPoint = selection.buffer().width() / selection.width(); // picture pixels per point
        const qreal screen = canvas.widget->zoom() * canvas.area.devicePixelRatioF();
        qInfo() << "display scale" << canvas.area.devicePixelRatioF() << ": the selection's picture has" << perPoint << "pixels a point, the screen" << screen;
        QVERIFY2(std::abs(perPoint - screen) < 0.05 * screen, "the selection is drawn from a picture of another resolution than the screen's");
    }

    // F-059: passes at scale 1 (200 MB), fails with QT_SCALE_FACTOR=2 (800 MB) and 2.5 (1,253 MB).
    void visiblePagePictureIsBounded()
    {
        Canvas canvas;
        canvas.widget->setDocument(blankPages(1));
        canvas.widget->zoomTo(10.0);
        QTest::qWait(500);
        QCoreApplication::processEvents();
        const QPixmap &picture = canvas.widget->pageRenderer().buffers().at(0);
        const qint64 bytes = qint64(picture.width()) * picture.height() * 4;
        qInfo() << "display scale" << canvas.area.devicePixelRatioF() << ", A4 page at zoom 10: page picture" << picture.size() << "=" << bytes / 1000000 << "MB; most memory held by the process so far:" << peakMemoryMb() << "MB";
        QVERIFY2(bytes <= qint64(256) * 1024 * 1024, "one visible page's picture is larger than ADR 0042's whole budget for kept pages");
    }
};

QTEST_MAIN(TestCanvasLimits)
#include "tst_canvaslimits.moc"
