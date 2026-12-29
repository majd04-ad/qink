// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for what moves the view on after a flick of a finger, the wheel or a touchpad, and for what
// stops it.

#include "app/canvas/frameclock.h"
#include "app/canvas/widget.h"
#include "app/input/glide.h"
#include "app/input/wheelacceleration.h"
#include "app/ui/mainwindow.h"
#include "apptests.h"
#include "canvasview.h"
#include "fingers.h"
#include "inputwindow.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QPointingDevice>
#include <QScreen>
#include <QScrollBar>
#include <QTest>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>

using Tool = Widget::Tool;

class TestGlide : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void glideMeasuresTheFlick();
    void glideNoneAfterARest();
    void glideNoneWhenSlow();
    void glideCappedAtTheMaximum();
    void glideSlowsAndStops();
    void glideRepeatedFlickAddsUp();
    void glideFasterGoesFurther();
    void glideStopAxis();
    void glideStoppedDragDoesNotGlide();
    void wheelOneNotchIsOneStep();
    void wheelQuickNotchesGrow();
    void wheelSlowNotchesStayOne();
    void wheelPauseResets();
    void glideLongCatchAddsNothing();
    void frameClockTicksWhileRunning();
    void frameClockRepaintsNothing();
    void frameClockKeepsToTheScreensRate();
    void frameClockLeavesPaintingAlone();
    void fingerFlickGlides();
    void slowDragDoesNotGlide();
    void restBeforeLiftDoesNotGlide();
    void fingerCatchesGlideAndDrags();
    void catchingTapWritesNoText();
    void repeatedFlicksGoFurther();
    void penStopsGlideAndDraws();
    void penNearStopsGlide();
    void palmStartsNoGlide();
    void pinchStartsNoGlide();
    void rulerMoveStartsNoGlide();
    void glideStopsAtTheEnd();
    void newDocumentStopsGlide();
    void newFileStopsGlide();
    void pageJumpStopsGlide();
    void frameClockAsksForOneFrameATick();
    void handToolFlickGlides();
    void handToolSlowDragDoesNotGlide();
    void touchpadFlickGlides();
    void touchpadMomentumReplacesGlide();
    void momentumBeforeEndGetsNoGlide();
    void touchpadScrollFollowsOneToOne();
    void wheelNotchScrollsOneStepSmoothly();
    void quickNotchesScrollFurther();
    void fineWheelLeftToTheScrollArea();
    void wheelNotchWithPixelsIsANotch();
    void wheelStopsGlide();
    void hideStopsGlide();
    void touchpadMovesAsTheScrollAreaDid();
    void touchpadBeginMoves();
    void fineWheelStaysFine();
    void scrollBarStopsWheelMove();
};

void TestGlide::initTestCase()
{
    prepareAppTests();
}

void TestGlide::init()
{
    settingsOfANewUser();
}

namespace
{

// A drag from ms 0 moving the view by step every 10 ms, count times, then released at the last move.
static bool flick(Glide &glide, QPointF step, int count = 10, qint64 from = 0)
{
    glide.begin(from);
    for (int i = 1; i <= count; ++i) {
        glide.moved(from + 10 * i, step);
    }
    return glide.release(from + 10 * count);
}

}

void TestGlide::glideMeasuresTheFlick()
{
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, 10)));
    QVERIFY(glide.isRunning());
    QCOMPARE(glide.velocity(), QPointF(0, 1000)); // 10 pixels every 10 ms
    QCOMPARE(glide.offsetAt(100), QPointF(0, 0)); // nothing yet at the lift
}

void TestGlide::glideNoneAfterARest()
{
    // The finger rested before it lifted: it meant to stop there.
    Glide glide;
    glide.begin(0);
    for (int i = 1; i <= 10; ++i) {
        glide.moved(10 * i, QPointF(0, 10));
    }
    QVERIFY(!glide.release(100 + 60));
    QVERIFY(!glide.isRunning());
}

void TestGlide::glideNoneWhenSlow()
{
    Glide glide;
    QVERIFY(!flick(glide, QPointF(0, 1))); // 100 pixels a second
    QVERIFY(!glide.isRunning());
}

void TestGlide::glideCappedAtTheMaximum()
{
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, -300))); // 30000 pixels a second, upwards
    QCOMPARE(glide.velocity(), QPointF(0, -6000));
    Glide diagonal;
    QVERIFY(flick(diagonal, QPointF(300, 300)));
    QVERIFY(qAbs(std::hypot(diagonal.velocity().x(), diagonal.velocity().y()) - 6000) < 0.01);
    QVERIFY(qFuzzyCompare(diagonal.velocity().x(), diagonal.velocity().y())); // the same direction
}

void TestGlide::glideSlowsAndStops()
{
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, 10))); // 1000 pixels a second, lifted at 100
    // The speed falls evenly, 2000 pixels a second each second: v t - 2000 t^2 / 2.
    QVERIFY(qAbs(glide.offsetAt(100 + 250).y() - (250 - 62.5)) < 0.01);
    qreal last = 0;
    for (qint64 ms = 110; ms <= 600; ms += 10) {
        const qreal now = glide.offsetAt(ms).y();
        QVERIFY(now > last);
        last = now;
    }
    // Still after half a second, v^2 / (2 * 2000) further, and no further after.
    QVERIFY(qAbs(last - 250) < 0.01);
    QVERIFY(qAbs(glide.offsetAt(3000).y() - 250) < 0.01);
    QVERIFY(!glide.finishedAt(100 + 490));
    QVERIFY(glide.finishedAt(100 + 500));
}

void TestGlide::glideFasterGoesFurther()
{
    // Twice as quick glides four times as far, for twice as long: slow drags hardly glide, quick
    // flicks go far.
    Glide slow;
    QVERIFY(flick(slow, QPointF(0, 10)));
    Glide quick;
    QVERIFY(flick(quick, QPointF(0, 20)));
    QVERIFY(qAbs(quick.offsetAt(5000).y() - 4 * slow.offsetAt(5000).y()) < 0.01);
    QVERIFY(!quick.finishedAt(100 + 990));
    QVERIFY(quick.finishedAt(100 + 1000));
}

void TestGlide::glideRepeatedFlickAddsUp()
{
    // A flick the same way during a glide adds the speed the glide still had.
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, 10)));
    const qreal left = 1000 - 2000 * 0.2; // 200 ms after the lift
    QVERIFY(flick(glide, QPointF(0, 10), 10, 300));
    QVERIFY(qAbs(glide.velocity().y() - (1000 + left)) < 0.01);

    // However many, no quicker than the maximum.
    Glide repeated;
    QVERIFY(flick(repeated, QPointF(0, 40)));
    for (qint64 from = 300; from <= 1100; from += 200) {
        QVERIFY(flick(repeated, QPointF(0, 40), 10, from));
    }
    QCOMPARE(repeated.velocity(), QPointF(0, 6000));

    // The other way starts afresh.
    Glide back;
    QVERIFY(flick(back, QPointF(0, 10)));
    QVERIFY(flick(back, QPointF(0, -10), 10, 300));
    QCOMPARE(back.velocity(), QPointF(0, -1000));

    // A catch that does not flick again stops the glide.
    Glide caught;
    QVERIFY(flick(caught, QPointF(0, 10)));
    caught.begin(300);
    QVERIFY(!caught.release(300));
    QVERIFY(!caught.isRunning());
}

void TestGlide::glideStopAxis()
{
    // One axis reached the document's end: it stays where it stopped, the other goes on.
    Glide glide;
    QVERIFY(flick(glide, QPointF(10, 10)));
    const QPointF atStop = glide.offsetAt(200);
    glide.stopAxis(Qt::Vertical, 200);
    QCOMPARE(glide.offsetAt(400).y(), atStop.y());
    QVERIFY(glide.offsetAt(400).x() > atStop.x());
    // Done when the other axis slows down, though the stopped one would have been faster.
    glide.stopAxis(Qt::Horizontal, 400);
    QVERIFY(glide.finishedAt(400));
}

void TestGlide::wheelOneNotchIsOneStep()
{
    WheelAcceleration wheel;
    QCOMPARE(wheel.notch(1000), 1.0);
}

void TestGlide::wheelQuickNotchesGrow()
{
    // Each notch within 100 ms of the one before moves half a step further, up to six steps.
    WheelAcceleration wheel;
    const QList<qreal> expected{1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6, 6};
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(wheel.notch(1000 + 50 * i), expected.at(i));
    }
}

void TestGlide::wheelSlowNotchesStayOne()
{
    // Careful scrolling, notch by notch, stays exact.
    WheelAcceleration wheel;
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(wheel.notch(1000 + 200 * i), 1.0);
    }
}

void TestGlide::wheelPauseResets()
{
    WheelAcceleration wheel;
    wheel.notch(1000);
    wheel.notch(1050);
    QCOMPARE(wheel.notch(1100), 2.0);
    QCOMPARE(wheel.notch(1300), 2.0); // not quick: keeps its speed, without growing
    QCOMPARE(wheel.notch(1650), 1.0); // a pause: from the start
}

void TestGlide::glideStoppedDragDoesNotGlide()
{
    // A drag whose glide was stopped meanwhile, as by a zoom, lifts without one.
    Glide glide;
    glide.begin(0);
    for (int i = 1; i <= 10; ++i) {
        glide.moved(10 * i, QPointF(0, 10));
    }
    glide.stop();
    QVERIFY(!glide.release(100));
}

void TestGlide::glideLongCatchAddsNothing()
{
    // A glide held still for a while is gone: a flick after that starts afresh.
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, 10)));
    glide.begin(300);
    for (int i = 1; i <= 10; ++i) {
        glide.moved(800 + 10 * i, QPointF(0, 10));
    }
    QVERIFY(glide.release(900));
    QCOMPARE(glide.velocity(), QPointF(0, 1000));
}

void TestGlide::frameClockTicksWhileRunning()
{
    // Ticks come with the window's frames while the clock runs, and none once it stops.
    Window w;
    FrameClock clock(w.canvas);
    int ticks = 0;
    connect(&clock, &FrameClock::tick, &clock, [&ticks] {
        ++ticks;
    });
    QVERIFY(!clock.isRunning());
    clock.start();
    QVERIFY(clock.isRunning());
    QTRY_VERIFY(ticks >= 3);
    clock.stop();
    QVERIFY(!clock.isRunning());
    const int stopped = ticks;
    QTest::qWait(100);
    QCOMPARE(ticks, stopped);
}

void TestGlide::frameClockLeavesPaintingAlone()
{
    // The clock listens for the window's frames without taking them from the widgets: the canvas
    // still repaints while it runs, and the ticks go on.
    Window w;
    PaintRecorder recorder(w.canvas);
    FrameClock clock(w.canvas);
    int ticks = 0;
    connect(&clock, &FrameClock::tick, &clock, [&ticks] {
        ++ticks;
    });
    clock.start();
    QTRY_VERIFY(ticks >= 1);
    recorder.painted = QRegion();
    w.canvas->update();
    QTRY_VERIFY(!recorder.painted.isEmpty());
    const int painted = ticks;
    QTRY_VERIFY(ticks >= painted + 3);
}

void TestGlide::frameClockRepaintsNothing()
{
    // The frames the clock asks for are its own: Qt would repaint the whole window for each.
    Window w;
    FrameClock clock(w.canvas);
    int ticks = 0;
    connect(&clock, &FrameClock::tick, &clock, [&ticks] {
        ++ticks;
    });
    clock.start();
    QTRY_VERIFY(ticks >= 2);
    QTest::qWait(50);
    PaintRecorder canvas(w.canvas);
    PaintRecorder window(&w.window);
    const int before = ticks;
    QTRY_VERIFY(ticks >= before + 5);
    QVERIFY(canvas.painted.isEmpty());
    QVERIFY(window.painted.isEmpty());
}

void TestGlide::frameClockKeepsToTheScreensRate()
{
    // No faster than the screen shows frames, whatever the system's own timer.
    Window w;
    FrameClock clock(w.canvas);
    int ticks = 0;
    connect(&clock, &FrameClock::tick, &clock, [&ticks] {
        ++ticks;
    });
    const qreal rate = std::clamp<qreal>(w.canvas->screen()->refreshRate(), 30, 480);
    QElapsedTimer timer;
    timer.start();
    clock.start();
    QTest::qWait(300);
    clock.stop();
    QVERIFY(ticks > 0);
    QVERIFY2(ticks <= timer.elapsed() * rate / 1000 * 1.2 + 2, qPrintable(QString::number(ticks)));
}

void TestGlide::fingerFlickGlides()
{
    // The view goes on after a quick lift, slowing down until it stops.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();

    w.flickUp(screen);
    QCOMPARE(bar->value(), 600); // as far as the finger
    QVERIFY(w.canvas->isGliding());
    w.now += 100;
    QTRY_VERIFY(bar->value() > 600);
    const int midway = bar->value();
    QVERIFY(midway < 600 + 1000);
    w.glideOn();
    QVERIFY(qAbs(bar->value() - (600 + 1000)) <= 2); // 2000 pixels a second, slowing 2000 a second
    QVERIFY(w.elements().empty());
}

void TestGlide::slowDragDoesNotGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();

    w.fingerDrag(screen, QPoint(300, 400), QPoint(0, -20), 5, 200); // 100 pixels a second

    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(w.verticalScrollBar()->value(), 600);
}

void TestGlide::restBeforeLiftDoesNotGlide()
{
    // A finger held still before it lifts meant to stop there.
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();

    w.fingerDrag(screen, QPoint(300, 400), QPoint(0, -20), 5, 10, 60);

    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(w.verticalScrollBar()->value(), 600);
}

void TestGlide::fingerCatchesGlideAndDrags()
{
    // A finger landing during a glide stops it where it is, and drags the view from there.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    w.flickUp(screen);
    w.now += 100;
    QTRY_VERIFY(bar->value() > 600);

    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 400), viewport);
    QVERIFY(!w.canvas->isGliding());
    const int caught = bar->value();
    w.now += 500;
    QTest::qWait(50);
    QCOMPARE(bar->value(), caught);
    w.now += 10;
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 370), viewport);
    QCOMPARE(bar->value(), caught + 30);
    w.now += 200;
    QTest::touchEvent(viewport, screen).release(0, QPoint(300, 370), viewport);
    QVERIFY(!w.canvas->isGliding());
}

void TestGlide::catchingTapWritesNoText()
{
    // A finger that catches a glide only stops it: its tap opens no text.
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.canvas->setCurrentTool(Tool::TEXT);
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());

    tap(w, screen, w.canvas->fromView(QPoint(300, 300)));

    QVERIFY(!w.canvas->isGliding());
    QVERIFY(!shownEditor(w));
    // The next tap is a tap again.
    tap(w, screen, w.canvas->fromView(QPoint(300, 300)));
    QVERIFY(shownEditor(w));
}

void TestGlide::repeatedFlicksGoFurther()
{
    // A flick the same way during a glide adds to what is left of its speed.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    w.now += 100;
    QTRY_VERIFY(bar->value() > 600);

    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());
    const int lifted = bar->value();
    w.glideOn();
    QVERIFY(bar->value() - lifted > 1000 + 100); // more than a flick alone glides
}

void TestGlide::penStopsGlideAndDraws()
{
    // The pen landing during a glide stops it, and writes as ever.
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());

    const QPointF at = w.canvas->fromView(QPoint(300, 300));
    w.mouse(QEvent::MouseButtonPress, at);
    QVERIFY(!w.canvas->isGliding());
    const int stopped = w.verticalScrollBar()->value();
    w.mouse(QEvent::MouseMove, at + QPointF(40, 10));
    w.mouse(QEvent::MouseButtonRelease, at + QPointF(40, 10));
    w.now += 500;
    QTest::qWait(50);

    QCOMPARE(w.verticalScrollBar()->value(), stopped);
    size_t strokes = 0;
    for (const QInkDoc::Page &page : w.canvas->editor().document().pages) {
        strokes += page.elements().size();
    }
    QCOMPARE(strokes, size_t(1));
}

void TestGlide::penNearStopsGlide()
{
    // The pen coming near the screen stops a glide before it lands.
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());

    Window::proximity(true);
    const auto away = qScopeGuard([] {
        Window::proximity(false);
    });
    QVERIFY(!w.canvas->isGliding());
}

void TestGlide::palmStartsNoGlide()
{
    // The hand holding the pen near the screen neither moves the view nor flicks it.
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    Window::proximity(true);
    w.flickUp(screen);
    Window::proximity(false);

    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(w.verticalScrollBar()->value(), 500);
}

void TestGlide::pinchStartsNoGlide()
{
    // Two fingers moving quickly, as in a pinch, glide nowhere when they lift.
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 400), viewport).press(1, QPoint(400, 400), viewport);
    for (int i = 1; i <= 5; ++i) {
        w.now += 10;
        QTest::touchEvent(viewport, screen).move(0, QPoint(300 - 5 * i, 400 - 20 * i), viewport).move(1, QPoint(400 + 5 * i, 400 - 20 * i), viewport);
    }
    QTest::touchEvent(viewport, screen).release(0, QPoint(275, 300), viewport).stationary(1);
    // The last finger flicks on alone: still the pinch's touch.
    w.now += 10;
    QTest::touchEvent(viewport, screen).move(1, QPoint(425, 280), viewport);
    w.now += 10;
    QTest::touchEvent(viewport, screen).release(1, QPoint(425, 260), viewport);

    QVERIFY(!w.canvas->isGliding());
}

void TestGlide::rulerMoveStartsNoGlide()
{
    // A quick drag of the ruler leaves the view where it is.
    Window w;
    w.showPages(3);
    w.useTestClock();
    w.verticalScrollBar()->setValue(300);
    const QPoint centre = showRuler(w);
    QPointingDevice *screen = QTest::createTouchDevice();

    w.fingerDrag(screen, centre, QPoint(0, -20), 5);

    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(w.verticalScrollBar()->value(), 300);
}

void TestGlide::glideStopsAtTheEnd()
{
    // A glide stops at the document's end on that axis, and goes on along the other.
    Window w;
    w.showPages(3);
    w.canvas->zoomTo(3.0); // wider than the view
    w.useTestClock();
    QScrollBar *vertical = w.verticalScrollBar();
    QScrollBar *horizontal = w.scrollArea()->horizontalScrollBar();
    QVERIFY(horizontal->maximum() > 400);
    vertical->setValue(vertical->maximum() - 150);
    horizontal->setValue(0);
    QPointingDevice *screen = QTest::createTouchDevice();

    // 600 pixels a second sideways, 2000 downwards: 2088 along the flick, which slows evenly, so
    // 600 * 2088 / 4000 (313) pixels of glide sideways, 2000 * 2088 / 4000 (1044) downwards.
    w.fingerDrag(screen, QPoint(400, 400), QPoint(-6, -20), 5);
    QCOMPARE(horizontal->value(), 30);
    w.glideOn();

    QCOMPARE(vertical->value(), vertical->maximum());
    QVERIFY(qAbs(horizontal->value() - (30 + 313)) <= 2);
}

void TestGlide::newDocumentStopsGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());

    w.showPages(5);
    QVERIFY(!w.canvas->isGliding());
    const int shown = w.verticalScrollBar()->value();
    w.now += 500;
    QTest::qWait(50);
    QCOMPARE(w.verticalScrollBar()->value(), shown);
}

namespace
{

// The pen drags the view with the Hand tool from a point in the viewport, by step every interval
// milliseconds count times, and lifts where it is.
static void handDrag(Window &w, QPoint from, QPoint step, int count, int interval = 10)
{
    // Where the pen is on the canvas, which moves under it.
    const auto at = [&](QPoint inView) {
        return w.canvas->fromView(QPointF(inView));
    };
    QPoint pen = from;
    w.tablet(QEvent::TabletPress, at(pen));
    for (int i = 0; i < count; ++i) {
        w.now += interval;
        pen += step;
        w.tablet(QEvent::TabletMove, at(pen));
    }
    w.tablet(QEvent::TabletRelease, at(pen), 0.0);
}

}

void TestGlide::handToolFlickGlides()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.canvas->setCurrentTool(Tool::HAND);
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);

    handDrag(w, QPoint(300, 400), QPoint(0, -20), 5);
    QCOMPARE(bar->value(), 600);
    QVERIFY(w.canvas->isGliding());
    w.glideOn();
    QVERIFY(qAbs(bar->value() - (600 + 1000)) <= 2);
}

void TestGlide::handToolSlowDragDoesNotGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.canvas->setCurrentTool(Tool::HAND);
    w.verticalScrollBar()->setValue(500);

    handDrag(w, QPoint(300, 400), QPoint(0, -20), 5, 200);

    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(w.verticalScrollBar()->value(), 600);
}

namespace
{

// Two fingers on the touchpad moving the pages up 100 pixels in 50 ms (2000 pixels a second),
// still down.
static void touchpadFlickUp(Window &w)
{
    touchpad(w, Qt::ScrollBegin);
    for (int i = 0; i < 5; ++i) {
        w.now += 10;
        touchpad(w, Qt::ScrollUpdate, QPoint(0, -20));
    }
}

}

void TestGlide::touchpadFlickGlides()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);

    touchpadFlickUp(w);
    QCOMPARE(bar->value(), 600);
    touchpad(w, Qt::ScrollEnd);
    QVERIFY(w.canvas->isGliding());
    w.glideOn();
    QVERIFY(qAbs(bar->value() - (600 + 1000)) <= 2);
}

void TestGlide::touchpadMomentumReplacesGlide()
{
    // The system glides the view itself after the fingers lift: its glide, not QInk's.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    touchpadFlickUp(w);
    touchpad(w, Qt::ScrollEnd);
    QVERIFY(w.canvas->isGliding());

    touchpad(w, Qt::ScrollMomentum, QPoint(0, -30));
    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(bar->value(), 630);
    touchpad(w, Qt::ScrollMomentum, QPoint(0, -10));
    QCOMPARE(bar->value(), 640);
    touchpad(w, Qt::ScrollEnd);
    QVERIFY(!w.canvas->isGliding());
    w.now += 500;
    QTest::qWait(50);
    QCOMPARE(bar->value(), 640);
}

void TestGlide::momentumBeforeEndGetsNoGlide()
{
    // A system whose glide comes before the scroll's end gets no second one.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    touchpadFlickUp(w);

    w.now += 10;
    touchpad(w, Qt::ScrollMomentum, QPoint(0, -15));
    w.now += 10;
    touchpad(w, Qt::ScrollMomentum, QPoint(0, -15));
    touchpad(w, Qt::ScrollEnd);

    QVERIFY(!w.canvas->isGliding());
    QCOMPARE(bar->value(), 630);
}

void TestGlide::touchpadScrollFollowsOneToOne()
{
    // The view follows the fingers on the touchpad pixel for pixel, and a slow lift stops it there.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);

    touchpad(w, Qt::ScrollBegin);
    w.now += 200;
    touchpad(w, Qt::ScrollUpdate, QPoint(0, -7));
    w.now += 200;
    touchpad(w, Qt::ScrollUpdate, QPoint(0, -11));
    QCOMPARE(bar->value(), 518);
    w.now += 200;
    touchpad(w, Qt::ScrollUpdate, QPoint(0, 5));
    QCOMPARE(bar->value(), 513);
    w.now += 200;
    touchpad(w, Qt::ScrollEnd);
    QVERIFY(!w.canvas->isGliding());
}

namespace
{

// One notch of the mouse wheel over the canvas, down (the pages move up) or up.
static void notch(Window &w, bool down = true)
{
    const QPointF pos(300, 200);
    QWheelEvent event(onWidget(*w.canvas, pos),
                      w.canvas->toGlobal(pos),
                      QPoint(),
                      QPoint(0, down ? -120 : 120),
                      Qt::NoButton,
                      Qt::NoModifier,
                      Qt::NoScrollPhase,
                      false);
    QApplication::sendEvent(w.canvas, &event);
    QVERIFY(event.isAccepted());
}

// How far one notch of the wheel moves the view, as the scroll area would move it.
static int notchStep(Window &w)
{
    return w.verticalScrollBar()->singleStep() * QApplication::wheelScrollLines();
}

}

void TestGlide::wheelNotchScrollsOneStepSmoothly()
{
    // A notch moves the view the system's step, easing there instead of jumping.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    const int step = notchStep(w);
    QVERIFY(step > 8);

    notch(w);
    QCOMPARE(w.canvas->zoom(), 1.0);
    w.now += 50;
    QTRY_VERIFY(bar->value() > 500);
    QVERIFY(bar->value() < 500 + step);
    w.now += 100;
    QTRY_COMPARE(bar->value(), 500 + step);

    notch(w, false);
    w.now += 200;
    QTRY_COMPARE(bar->value(), 500);
}

void TestGlide::quickNotchesScrollFurther()
{
    // Notches in quick turns move further each: 1, 1.5, 2, 2.5 and 3 steps.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    const int step = notchStep(w);
    for (int i = 0; i < 5; ++i) {
        notch(w);
        w.now += 50;
    }
    w.now += 500;
    QTRY_COMPARE(bar->value(), 500 + 10 * step);

    // Slow ones a step each.
    bar->setValue(500);
    for (int i = 0; i < 5; ++i) {
        w.now += 400;
        notch(w);
    }
    w.now += 500;
    QTRY_COMPARE(bar->value(), 500 + 5 * step);
}

void TestGlide::fineWheelLeftToTheScrollArea()
{
    // A wheel turning in parts of a notch is the scroll area's, which scrolls by them as ever. Qt
    // passes a wheel event on only when it comes from the system, so a test can only see the
    // canvas let it go.
    Window w;
    w.showPages(3);
    const QPointF pos(300, 200);
    QWheelEvent fine(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), QPoint(), QPoint(0, -40), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w.canvas, &fine);
    QVERIFY(!fine.isAccepted());
    // A notch with Shift: the scroll area's, which moves a page.
    QWheelEvent
        shifted(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w.canvas, &shifted);
    QVERIFY(!shifted.isAccepted());
    QCOMPARE(w.canvas->zoom(), 1.0);
}

void TestGlide::wheelNotchWithPixelsIsANotch()
{
    // On Wayland Qt gives a notch pixels too (KDE's: 15 a notch), without a touchpad's phases: it
    // is a notch, easing the system's step as any other.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    const int step = notchStep(w);
    const QPointF pos(300, 200);
    QWheelEvent
        event(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), QPoint(0, -15), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w.canvas, &event);
    QVERIFY(event.isAccepted());
    w.now += 50;
    QTRY_VERIFY(bar->value() > 500);
    QVERIFY(bar->value() < 500 + step);
    w.now += 100;
    QTRY_COMPARE(bar->value(), 500 + step);
}

void TestGlide::wheelStopsGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());

    notch(w);
    QVERIFY(!w.canvas->isGliding());
    w.now += 1000;
    QTRY_COMPARE(bar->value(), 600 + notchStep(w)); // the notch's step from where the glide stopped
}

void TestGlide::newFileStopsGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());
    w.canvas->newFile();
    QVERIFY(!w.canvas->isGliding());
}

void TestGlide::pageJumpStopsGlide()
{
    // To a page tapped in the Pages tab, or by Page Down: the view stays at its top.
    Window w;
    w.showPages(12);
    w.useTestClock();
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());
    w.canvas->scrollDocumentToPageNum(5);
    QVERIFY(!w.canvas->isGliding());
    const int top = w.verticalScrollBar()->value();
    QCOMPARE(top, static_cast<int>(w.canvas->pageLayout().pageTop(5)));
    w.now += 500;
    QTest::qWait(50);
    QCOMPARE(w.verticalScrollBar()->value(), top);
}

namespace
{

// Counts the frames a window is asked for.
class FrameCounter : public QObject
{
public:
    int frames = 0;

    bool eventFilter(QObject *, QEvent *event) override
    {
        frames += event->type() == QEvent::UpdateRequest ? 1 : 0;
        return false;
    }
};

}

void TestGlide::frameClockAsksForOneFrameATick()
{
    // Where Qt's frame clock is its own timer, as here and on X11 and Windows, its frames come
    // early: the tick waits for the screen's, and does not cost another frame, which came late.
    Window w;
    QCoreApplication::processEvents();
    FrameClock clock(w.canvas);
    int ticks = 0;
    connect(&clock, &FrameClock::tick, &clock, [&ticks] {
        ++ticks;
    });
    clock.start();
    FrameCounter counter; // after the clock, whose own filter lets no frame through
    w.window.windowHandle()->installEventFilter(&counter);
    QTRY_VERIFY(ticks >= 20);
    clock.stop();
    QVERIFY2(counter.frames <= ticks + 3, qPrintable(QStringLiteral("%1 frames for %2 ticks").arg(counter.frames).arg(ticks)));
}

void TestGlide::hideStopsGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.flickUp(screen);
    QVERIFY(w.canvas->isGliding());

    w.window.hide();
    QVERIFY(!w.canvas->isGliding());
    w.now += 500;
    QTest::qWait(50);
    QCOMPARE(w.verticalScrollBar()->value(), 600);
}

void TestGlide::touchpadMovesAsTheScrollAreaDid()
{
    // A touchpad turning as a wheel does, in eighths of a degree, moves the view as far as the
    // scroll area moved it: a notch's worth (120) is the system's wheel lines. Its pixels, if any, are
    // left aside.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    const QPointF pos(300, 200);
    const auto send = [&](Qt::ScrollPhase phase, QPoint pixels, QPoint angle) {
        QWheelEvent event(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), pixels, angle, Qt::NoButton, Qt::NoModifier, phase, false);
        QApplication::sendEvent(w.canvas, &event);
    };
    send(Qt::ScrollBegin, QPoint(), QPoint());
    w.now += 200;
    send(Qt::ScrollUpdate, QPoint(0, -2), QPoint(0, -24)); // as Qt on Wayland sends it
    QCOMPARE(bar->value(), 500 + qRound(24 / 120.0 * notchStep(w)));
    w.now += 200;
    send(Qt::ScrollEnd, QPoint(), QPoint());
}

void TestGlide::touchpadBeginMoves()
{
    // A scroll whose first event already moves, as the system's glide can start on macOS.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    touchpad(w, Qt::ScrollBegin, QPoint(0, -10));
    QCOMPARE(bar->value(), 510);
}

void TestGlide::fineWheelStaysFine()
{
    // A wheel that has turned in parts of a notch is left to the scroll area, also when a quick
    // turn makes a whole notch of it at once.
    Window w;
    w.showPages(3);
    w.useTestClock();
    const QPointF pos(300, 200);
    QWheelEvent fine(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), QPoint(), QPoint(0, -40), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w.canvas, &fine);
    QVERIFY(!fine.isAccepted());
    w.now += 500;
    QWheelEvent whole(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w.canvas, &whole);
    QVERIFY(!whole.isAccepted());
    // Long after, it may be another wheel: its notches are the canvas's again.
    w.now += 5000;
    notch(w);
}

void TestGlide::scrollBarStopsWheelMove()
{
    // The scroll area scrolling meanwhile, as by the keys or a click on a scroll bar, ends a notch's
    // move where the scroll area put the view.
    Window w;
    w.showPages(5);
    w.useTestClock();
    QScrollBar *bar = w.verticalScrollBar();
    bar->setValue(500);
    notch(w);
    bar->triggerAction(QAbstractSlider::SliderPageStepAdd);
    const int moved = bar->value();
    QVERIFY(moved > 500);
    w.now += 500;
    QTest::qWait(50);
    QCOMPARE(bar->value(), moved);
}

QTEST_MAIN(TestGlide)

#include "tst_glide.moc"
