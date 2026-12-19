// Review evidence for F-053 and F-055 (canvas and drawing).
// What is on the screen after the small repaints a pen stroke asks for must be what a full repaint
// shows. The screen is read back from the offscreen platform's backing store, so the repaints are
// the ones the window really got (Widget::grab() would repaint everything and hide the problem).
//
// Links QInkApp. Add to tests/CMakeLists.txt with  qink_add_test(tst_canvasrepaint QInkApp)
// (or the project's equivalent line for a test on QInkApp) and run on the offscreen platform,
// once plain and once with QT_SCALE_FACTOR=1.25, 1.5, 1.75 and 2.5.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QScreen>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTest>

#include <cmath>

namespace
{
const QPointingDevice *stylus()
{
    static const QPointingDevice pen(QStringLiteral("test stylus"), 1001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    return &pen;
}

struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
    }
    void tablet(QEvent::Type type, QPointF pos, qreal pressure)
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type, stylus(), pos, widget->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(widget, &event);
    }
    // The window as it is on the screen now.
    QImage screen()
    {
        QCoreApplication::processEvents();
        return QGuiApplication::primaryScreen()->grabWindow(area.winId()).toImage().convertToFormat(QImage::Format_RGB32);
    }
    QImage screenAfterFullRepaint()
    {
        widget->update();
        return screen();
    }
};

int differingPixels(const QImage &a, const QImage &b)
{
    if (a.size() != b.size()) {
        return -1;
    }
    int count = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            count += a.pixel(x, y) != b.pixel(x, y);
        }
    }
    return count;
}

// One page (595 x 842 pt) with thin strokes all over it, so that a shifted copy shows.
QInkDoc::Document pageWithStrokes(int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    document.pages.push_back(QInkDoc::Page());
    QInkDoc::Page &page = document.pages.edit(0);
    for (int s = 0; s < count; ++s) {
        QInkDoc::Stroke stroke;
        stroke.pattern = QInkDoc::solidLinePattern;
        stroke.penWidth = 0.42;
        stroke.color = Qt::darkBlue;
        const qreal x0 = 20 + (s % 40) * 13.7;
        const qreal y0 = 20 + (s / 40) * 9.3;
        for (int i = 0; i < 30; ++i) {
            stroke.points.append(QPointF(x0 + i * 0.4, y0 + 3 * std::sin(i * 0.5)));
            stroke.pressures.append(1.0);
        }
        page.appendElement(stroke.clone());
    }
    return document;
}

// Draws 120 pen moves round the middle of the view, the window repainting after each as it does
// while one writes, and returns how many screen pixels then differ from a full repaint. The pen
// stays down.
int stalePixelsWhileDrawing(Canvas &canvas, qreal zoom, qreal penWidth, qreal pressure, QPointF amplitude)
{
    canvas.widget->zoomTo(zoom);
    canvas.widget->setCurrentTool(Tool::PEN);
    canvas.widget->setPenWidth(penWidth);
    QTest::qWait(400); // the pages are sharp at the new zoom
    canvas.screen();
    QWidget *viewport = canvas.area.viewport();
    const QPointF centre = canvas.widget->mapFrom(viewport, viewport->rect().center());
    const auto at = [&](int i) {
        const qreal t = i * 0.05;
        return centre + QPointF(amplitude.x() * std::sin(1.3 * t), amplitude.y() * std::sin(0.9 * t + 0.5));
    };
    canvas.tablet(QEvent::TabletPress, at(0), pressure);
    for (int i = 1; i <= 120; ++i) {
        canvas.tablet(QEvent::TabletMove, at(i), pressure);
        QCoreApplication::processEvents();
    }
    const QImage afterSmallRepaints = canvas.screen();
    const QImage afterFullRepaint = canvas.screenAfterFullRepaint();
    canvas.tablet(QEvent::TabletRelease, at(120), 0.0);
    return differingPixels(afterSmallRepaints, afterFullRepaint);
}
}

class TestCanvasRepaint : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        PageDrawQueue::setThreaded(false);
    }

    // F-053: passes at scale 1 and 2, fails at 1.25, 1.5, 1.75 and 2.5.
    void penRepaintsShowWhatAFullRepaintShows()
    {
        Canvas canvas;
        canvas.widget->setDocument(pageWithStrokes(600));
        // Medium pen at zoom 1.7: the stroke stays on the page and its repaint rects are large enough.
        const int stale = stalePixelsWhileDrawing(canvas, 1.7, 1.41, 0.5, QPointF(250, 180));
        qInfo() << "scale" << canvas.area.devicePixelRatioF() << ": screen pixels that differ from a full repaint while the pen is down:" << stale;
        QCOMPARE(stale, 0);
    }

    // F-055, first case: fails at every scale. The repainted rect leaves out the stroke's edge.
    void veryThickPenAtHighZoomIsRepaintedWhole()
    {
        Canvas canvas;
        canvas.widget->setDocument(pageWithStrokes(0));
        const int stale = stalePixelsWhileDrawing(canvas, 10.0, 5.67, 1.0, QPointF(250, 180));
        qInfo() << "scale" << canvas.area.devicePixelRatioF() << ": very thick pen, zoom 10: stale screen pixels while the pen is down:" << stale;
        QCOMPARE(stale, 0);
    }

    // F-055, second case: fails at every scale. At zoom 1 the page is 595 px wide and the pen's path
    // (250 px either side of x = 392) leaves it on the right and comes back: the part that ended
    // at the page edge is painted again whole into the page's picture, but only the last segment's
    // rect is repainted.
    void strokePartEndedAtThePageEdgeIsRepainted()
    {
        Canvas canvas;
        canvas.widget->setDocument(pageWithStrokes(0));
        const int stale = stalePixelsWhileDrawing(canvas, 1.0, 1.41, 0.5, QPointF(250, 180));
        qInfo() << "scale" << canvas.area.devicePixelRatioF() << ": pen leaving the page and coming back: stale screen pixels while the pen is down:" << stale;
        QCOMPARE(stale, 0);
    }
};

QTEST_MAIN(TestCanvasRepaint)
#include "tst_canvasrepaint.moc"
