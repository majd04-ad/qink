// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for zooming, by steps, the wheel and the touchpad, and for the real size that 100% is.

#include "app/appsettings.h"
#include "app/canvas/realsize.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "app/ui/realsizedialog.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/model/stroke.h"
#include "fingers.h"
#include "inputwindow.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QNativeGestureEvent>
#include <QPointingDevice>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSlider>
#include <QStatusBar>
#include <QTest>
#include <QWheelEvent>
#include <QWindow>

#include <utility>

class TestZoom : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void zoomStepsShowAtOnceAndSharpenOnce();
    void zoomKeepsTheMiddleOfTheViewInPlace();
    void zoomShowsPagesComingIntoViewAsPaper();
    void smallRepaintShowsLaterPagesInPlace();
    void penRightAfterAZoomStepDrawsWhereItTouches();
    void ctrlWheelZoomsAroundThePointer();
    void ctrlWheelZoomsTheWayTheSystemScrolls();
    void touchpadPinchZoomsAroundIt();
    void ctrlWheelBesideThePagesZooms();
    void touchpadPinchBesideThePagesZooms();
    void shownSelectionIsDrawnSharpWhenTheZoomSettles();
    void zoomTellsWhatHappensInOrder();
    void zoomStepsDrawNoPageBeforeTheySettle_data();
    void zoomStepsDrawNoPageBeforeTheySettle();
    void editDuringZoomStepsDrawsThePagesSharp();
    void zoomSettlesSomeTimeAfterItsLastStep();
    void zoomDrawnSharpEarlyIsNotDrawnAgain();
    void zoomToTheZoomShownEndsTheSteps();
    void zoomUnderAStrokeIsNotPreviewed();
    void zoomKeepsALaterPageInPlace();
    void zoomStopsAGlide();
    void zoomFitsThePageInView();
    void newDocumentIsDrawnAtTheZoomBefore();
    void screenDensityFallsBack_data();
    void screenDensityFallsBack();
    void calibrationIsKeptPerScreen();
    void screenIsKnownByItsMonitor_data();
    void screenIsKnownByItsMonitor();
    void calibrationOutOfRangeIsClamped();
    void zoomShownFollowsTheScreenDensity();
    void calibrationDialogCalibratesItsOwnScreen();
    void zoomIsKeptWhenTheWindowIsShownAgain();
    void scrollingReadsNoSettings();
    void realSizeIsReachedAboveTheZoomLimit();
    void zoomGoesFromATenthToTenTimes();
    void realSizeIsOneHundredPercent();
    void zoomShownFollowsTheScreen();
    void calibrationDialogMeasuresTenCentimetres();
    void calibrationShowsInEveryWindow();
};

void TestZoom::initTestCase()
{
    prepareAppTests();
}

void TestZoom::init()
{
    settingsOfANewUser();
}

void TestZoom::zoomStepsShowAtOnceAndSharpenOnce()
{
    // A zoom step shows at once, from the pages already drawn; the pages are drawn sharp at the
    // new zoom once, after the steps stop, not at every step.
    Window w;
    QSignalSpy settled(w.canvas, &Widget::zoomSettled);
    QElapsedTimer sinceFirst;
    sinceFirst.start();
    w.canvas->zoomIn();
    w.canvas->zoomIn();
    w.canvas->zoomIn();
    QCOMPARE(w.canvas->zoom(), 1.2 * 1.2 * 1.2);
    QCOMPARE(settled.count(), 0);
    QTRY_COMPARE(settled.count(), 1);
    QVERIFY(sinceFirst.elapsed() >= 120); // 150, but timers may fire early: by a tick on Windows
    QTest::qWait(300);
    QCOMPARE(settled.count(), 1);
}

void TestZoom::zoomKeepsTheMiddleOfTheViewInPlace()
{
    // Zooming in and out keeps what is in the middle of the view there.
    Window w;
    w.showPages(3);
    w.scrollArea()->verticalScrollBar()->setValue(100);
    const QPointF middle = w.middleOfView();
    for (const auto zoom : {&Widget::zoomIn, &Widget::zoomIn, &Widget::zoomOut}) {
        (w.canvas->*zoom)();
        const QPointF after = w.middleOfView();
        QVERIFY2(QLineF(after, middle).length() < 1.0,
                 qPrintable(QStringLiteral("(%1, %2) moved to (%3, %4)").arg(middle.x()).arg(middle.y()).arg(after.x()).arg(after.y())));
    }
}

void TestZoom::zoomShowsPagesComingIntoViewAsPaper()
{
    // Zooming out brings pages into view before they are drawn: they show as blank paper, not as
    // a hole, until they are drawn.
    Window w;
    w.showPages(4);
    w.canvas->zoomOut();
    w.canvas->zoomOut();
    w.canvas->zoomOut();
    const QPointF onPage1 = w.canvas->pageLayout().toCanvas(QPointF(300, 20), 1);
    QWidget *viewport = w.scrollArea()->viewport();
    QVERIFY(viewport->rect().contains(w.canvas->toView(onPage1).toPoint()));
    const QImage image = pictureOf(*w.canvas, QRect(onPage1.toPoint(), QSize(1, 1)));
    QCOMPARE(image.pixelColor(0, 0), w.canvas->editor().document().pages.at(1).backgroundColor());
}

void TestZoom::smallRepaintShowsLaterPagesInPlace()
{
    // Repainting a small area paints only the pages there, at their places, however many lie above.
    Window w;
    QInkDoc::Document document;
    document.pages.assign(5, QInkDoc::Page());
    QInkDoc::Stroke line;
    line.points = QPolygonF({QPointF(100, 400), QPointF(400, 400)});
    line.pressures = {1.0, 1.0};
    line.penWidth = 6.0;
    line.color = QInkDoc::black;
    line.pattern = QInkDoc::solidLinePattern;
    document.pages.edit(3).appendElement(line.clone());
    w.canvas->setDocument(document);
    w.canvas->zoomTo(1.0);
    QCoreApplication::processEvents();

    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    const QPointF onLine = layout.toCanvas(QPointF(250, 400), 3);
    w.verticalScrollBar()->setValue(qRound(onLine.y()) - 100);
    QTRY_VERIFY(showsInk(w.canvas, onLine));
    QVERIFY(!showsInk(w.canvas, layout.toCanvas(QPointF(250, 430), 3)));
}

void TestZoom::penRightAfterAZoomStepDrawsWhereItTouches()
{
    // The pen put down while a zoom step is not drawn sharp yet draws where it touches, on the
    // page at its new size.
    Window w;
    w.canvas->zoomIn();
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    w.tablet(QEvent::TabletPress, layout.toCanvas(QPointF(100, 100), 0));
    w.tablet(QEvent::TabletMove, layout.toCanvas(QPointF(200, 100), 0));
    QVERIFY(showsInk(w.canvas, layout.toCanvas(QPointF(150, 100), 0)));
    const QPointF nearRightEdge = layout.toCanvas(QPointF(590, 100), 0);
    QCOMPARE(pictureOf(*w.canvas, QRect(nearRightEdge.toPoint(), QSize(1, 1))).pixelColor(0, 0), w.canvas->editor().document().pages.at(0).backgroundColor());
    w.tablet(QEvent::TabletRelease, layout.toCanvas(QPointF(200, 100), 0), 0.0);
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.first(), QPointF(100, 100));
}

void TestZoom::ctrlWheelZoomsAroundThePointer()
{
    Window w;
    w.showPages(3);
    const QPointF pointer(300, 200); // on the canvas
    const QInkDoc::PageLayout before = w.canvas->pageLayout();
    const QPointF pagePos = before.toPage(pointer, before.pageAt(pointer.y()));
    const QPointF inView = w.canvas->toView(pointer);

    wheel(w.canvas, pointer, 1, Qt::ControlModifier);

    QCOMPARE(w.canvas->zoom(), 1.2);
    const QPointF under = w.canvas->fromView(inView);
    const QInkDoc::PageLayout after = w.canvas->pageLayout();
    QVERIFY(QLineF(after.toPage(under, after.pageAt(under.y())), pagePos).length() < 1.0);
}

void TestZoom::ctrlWheelZoomsTheWayTheSystemScrolls()
{
    // With natural scrolling the system turns the wheel's values round before QInk sees them, and
    // says so (inverted). QInk zooms by the values as they come, so the zoom turns with the scroll.
    Window w;
    w.showPages(3);
    const QPointF pos(300, 200);
    const auto turn = [&](int delta, bool inverted) {
        QWheelEvent event(onWidget(*w.canvas, pos),
                          w.canvas->toGlobal(pos),
                          QPoint(),
                          QPoint(0, delta),
                          Qt::NoButton,
                          Qt::ControlModifier,
                          Qt::NoScrollPhase,
                          inverted);
        QApplication::sendEvent(w.canvas, &event);
    };

    turn(120, true); // the wheel turned towards the user, with natural scrolling
    QCOMPARE(w.canvas->zoom(), 1.2);
    turn(-120, true);
    QCOMPARE(w.canvas->zoom(), 1.0);
}

void TestZoom::touchpadPinchZoomsAroundIt()
{
    Window w;
    w.showPages(3);
    const QPointF pos(300, 200); // on the canvas
    const QInkDoc::PageLayout before = w.canvas->pageLayout();
    const QPointF pagePos = before.toPage(pos, before.pageAt(pos.y()));
    const QPointF inView = w.canvas->toView(pos);
    QSignalSpy settled(w.canvas, &Widget::zoomSettled);
    const QPointingDevice *touchpad = QPointingDevice::primaryPointingDevice();
    const auto gesture = [&](Qt::NativeGestureType type, qreal value) {
        QNativeGestureEvent event(type, touchpad, 2, onWidget(*w.canvas, pos), onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), value, QPointF());
        QApplication::sendEvent(w.canvas, &event);
    };

    gesture(Qt::BeginNativeGesture, 0.0);
    gesture(Qt::ZoomNativeGesture, 0.2);
    QCOMPARE(w.canvas->zoom(), 1.2);
    QCOMPARE(settled.count(), 0); // stretched while the fingers move
    gesture(Qt::EndNativeGesture, 0.0);

    QCOMPARE(settled.count(), 1); // sharp as soon as they lift
    const QPointF under = w.canvas->fromView(inView);
    const QInkDoc::PageLayout after = w.canvas->pageLayout();
    QVERIFY(QLineF(after.toPage(under, after.pageAt(under.y())), pagePos).length() < 1.0);
}

void TestZoom::ctrlWheelBesideThePagesZooms()
{
    Window w;
    w.showPages(3);
    QWidget *viewport = w.scrollArea()->viewport();
    const QPointF beside(50, 200);
    QVERIFY(!w.canvas->canvasRect().contains(beside.toPoint()));
    QWheelEvent event(beside, viewport->mapToGlobal(beside), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &event);
    QCOMPARE(w.canvas->zoom(), 1.2);
}

void TestZoom::touchpadPinchBesideThePagesZooms()
{
    Window w;
    w.showPages(3);
    QWidget *viewport = w.scrollArea()->viewport();
    const QPointF beside(50, 200);
    for (const auto &[type, value] : {std::pair(Qt::BeginNativeGesture, 0.0), std::pair(Qt::ZoomNativeGesture, 0.2), std::pair(Qt::EndNativeGesture, 0.0)}) {
        QNativeGestureEvent event(type, QPointingDevice::primaryPointingDevice(), 2, beside, beside, viewport->mapToGlobal(beside), value, QPointF());
        QApplication::sendEvent(viewport, &event);
    }
    QCOMPARE(w.canvas->zoom(), 1.2);
}

void TestZoom::shownSelectionIsDrawnSharpWhenTheZoomSettles()
{
    // While the fingers move, a selection shown is stretched with the pages; when they lift, it is
    // drawn again at the new zoom.
    Window w;
    w.showPages(3);
    w.useTestClock(); // which stands still: only the lift ends the zoom
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->selectAll();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    const QSize before = w.canvas->editor().selection().buffer().size();
    QPointingDevice *screen = QTest::createTouchDevice();

    pinch(w, screen, {350, 300}, {450, 300}, {300, 300}, {500, 300});
    QCOMPARE(w.canvas->zoom(), 2.0);
    QCOMPARE(w.canvas->editor().selection().buffer().size(), before);
    lift(w, screen, {300, 300}, {500, 300});
    QVERIFY(qAbs(w.canvas->editor().selection().buffer().width() - 2 * before.width()) <= 1);
}

void TestZoom::screenDensityFallsBack_data()
{
    QTest::addColumn<qreal>("reported");
    QTest::addColumn<qreal>("used");
    QTest::newRow("usual") << 96.0 << 96.0;
    QTest::newRow("laptop") << 163.0 << 163.0;
    QTest::newRow("lowest") << 50.0 << 50.0;
    QTest::newRow("highest") << 500.0 << 500.0;
    QTest::newRow("too low") << 49.0 << 96.0;
    QTest::newRow("too high") << 501.0 << 96.0;
    QTest::newRow("no size") << 0.0 << 96.0;
    QTest::newRow("infinite") << qInf() << 96.0;
    QTest::newRow("not a number") << qQNaN() << 96.0;
}

void TestZoom::screenDensityFallsBack()
{
    // A screen that reports no believable size is taken to have the usual 96 pixels per inch.
    QFETCH(qreal, reported);
    QFETCH(qreal, used);
    QCOMPARE(RealSize::pixelsPerInch(reported), used);
}

void TestZoom::calibrationIsKeptPerScreen()
{
    // Real size is the screen's pixels per inch, corrected by its calibration, for 72 points an
    // inch. The calibration is kept in the settings; 1 is no calibration.
    const QScreen *screen = QGuiApplication::primaryScreen();
    QVERIFY(!RealSize::screenKey(screen).isEmpty());
    const qreal reported = RealSize::pixelsPerInch(screen->physicalDotsPerInch()) / 72.0;
    QCOMPARE(RealSize::calibration(screen), 1.0);
    QCOMPARE(RealSize::zoomFor(screen), reported);
    RealSize::setCalibration(screen, 1.05);
    QCOMPARE(RealSize::calibration(screen), 1.05);
    QCOMPARE(RealSize::zoomFor(screen), reported * 1.05);
    QVERIFY(AppSettings().childGroups().contains(QStringLiteral("realSizeCalibration")));
    RealSize::setCalibration(screen, 1.0);
    QCOMPARE(RealSize::calibration(screen), 1.0);
    QVERIFY(!AppSettings().childGroups().contains(QStringLiteral("realSizeCalibration")));
}

void TestZoom::realSizeIsOneHundredPercent()
{
    // 100% is the paper at its real size; View › Real Size, Ctrl+0, zooms to it.
    Window w;
    QAction *realSize = w.action(QStringLiteral("&Real Size"));
    QVERIFY(realSize);
    QCOMPARE(realSize->shortcut(), QKeySequence(QStringLiteral("Ctrl+0")));
    w.canvas->zoomTo(3.0);
    realSize->trigger();
    QCOMPARE(w.canvas->zoom(), RealSize::zoomFor(w.window.screen()));
    QTRY_VERIFY2(w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"))->text().endsWith(QStringLiteral(" · 100%")),
                 qPrintable(w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"))->text()));
}

void TestZoom::zoomShownFollowsTheScreen()
{
    // On another screen the page keeps its size on the screen, and the zoom shown is of that
    // screen's real size: here the same screen, as if another, with twice the pixels an inch.
    Window w;
    w.window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w.window));
    auto page = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"));
    QScreen *screen = w.window.screen();
    w.canvas->zoomTo(RealSize::zoomFor(screen));
    QTRY_VERIFY2(page->text().endsWith(QStringLiteral(" · 100%")), qPrintable(page->text()));
    const qreal zoom = w.canvas->zoom();
    RealSize::setCalibration(screen, 2.0);
    emit w.window.windowHandle()->screenChanged(screen);
    QCOMPARE(w.canvas->zoom(), zoom);
    QTRY_VERIFY2(page->text().endsWith(QStringLiteral(" · 50%")), qPrintable(page->text()));
}

void TestZoom::calibrationDialogMeasuresTenCentimetres()
{
    // A line of 10 cm as the screen reports it, which the slider lengthens or shortens until it
    // matches a ruler. OK keeps the correction for the screen, Cancel keeps nothing, and Restore
    // Defaults goes back to the screen's report.
    QScreen *screen = QGuiApplication::primaryScreen();
    const qreal reported = RealSize::pixelsPerInch(screen->physicalDotsPerInch()) * 100.0 / 25.4;
    RealSize::setCalibration(screen, 1.1);
    {
        RealSizeDialog dialog(screen);
        auto slider = dialog.findChild<QSlider *>();
        QVERIFY(slider);
        QCOMPARE(slider->value(), 1100); // where the screen's calibration left it
        QCOMPARE(dialog.lineLength(), reported * 1.1);
        slider->setValue(950);
        QCOMPARE(dialog.lineLength(), reported * 0.95);
        dialog.reject();
        QCOMPARE(RealSize::calibration(screen), 1.1);
    }
    {
        RealSizeDialog dialog(screen);
        auto slider = dialog.findChild<QSlider *>();
        slider->setValue(950);
        dialog.accept();
        QCOMPARE(RealSize::calibration(screen), 0.95);
    }
    {
        RealSizeDialog dialog(screen);
        auto slider = dialog.findChild<QSlider *>();
        auto box = dialog.findChild<QDialogButtonBox *>();
        box->button(QDialogButtonBox::RestoreDefaults)->click();
        QCOMPARE(slider->value(), 1000);
        QCOMPARE(dialog.lineLength(), reported);
        dialog.accept();
        QCOMPARE(RealSize::calibration(screen), 1.0);
    }
}

void TestZoom::calibrationShowsInEveryWindow()
{
    // View › Calibrate Real Size… keeps the calibration for the window's screen; every window
    // shows its zoom by it.
    Window first;
    Window second;
    first.canvas->zoomTo(RealSize::zoomFor(first.window.screen()));
    second.canvas->zoomTo(RealSize::zoomFor(second.window.screen()));
    const auto percent = [](Window &w) {
        return w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"))->text().section(QStringLiteral(" · "), -1);
    };
    QTRY_COMPARE(percent(first), QStringLiteral("100%"));
    QTRY_COMPARE(percent(second), QStringLiteral("100%"));
    QAction *calibrate = first.action(QStringLiteral("Calibrate Real &Size…"));
    QVERIFY(calibrate);
    calibrate->trigger();
    auto dialog = first.window.findChild<RealSizeDialog *>();
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->isVisible());
    dialog->findChild<QSlider *>()->setValue(1250);
    dialog->accept();
    QCOMPARE(RealSize::calibration(first.window.screen()), 1.25);
    QCOMPARE(percent(first), QStringLiteral("80%"));
    QCOMPARE(percent(second), QStringLiteral("80%"));
}

void TestZoom::screenIsKnownByItsMonitor_data()
{
    QTest::addColumn<QString>("manufacturer");
    QTest::addColumn<QString>("model");
    QTest::addColumn<QString>("serial");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("key");
    QTest::newRow("all known") << "Dell" << "U2720Q" << "ABC123" << "DP-1" << "Dell U2720Q ABC123";
    // Wayland gives no serial: another monitor on the same port is another key.
    QTest::newRow("no serial") << "Dell" << "U2720Q" << "" << "DP-1" << "Dell U2720Q DP-1";
    QTest::newRow("only a name") << "" << "" << "" << "DP-1" << "DP-1";
    QTest::newRow("nothing") << "" << "" << "" << "" << "Unnamed";
    QTest::newRow("slashes") << "A/B" << "C\\D" << "" << "x" << "A_B C_D x";
}

void TestZoom::screenIsKnownByItsMonitor()
{
    // A calibration belongs to the monitor: its maker and model, and its serial number or, where
    // the system gives none, the port it is on.
    QFETCH(QString, manufacturer);
    QFETCH(QString, model);
    QFETCH(QString, serial);
    QFETCH(QString, name);
    QFETCH(QString, key);
    QCOMPARE(RealSize::screenKey(manufacturer, model, serial, name), key);
}

void TestZoom::calibrationOutOfRangeIsClamped()
{
    // A calibration from a damaged or hand-edited settings file stays within what the dialog
    // offers, half to twice the screen's report.
    const QScreen *screen = QGuiApplication::primaryScreen();
    const QString key = QStringLiteral("realSizeCalibration/") + RealSize::screenKey(screen);
    AppSettings().setValue(key, 1e-300);
    QCOMPARE(RealSize::calibration(screen), 0.5);
    AppSettings().setValue(key, 50.0);
    QCOMPARE(RealSize::calibration(screen), 2.0);
    AppSettings().setValue(key, QStringLiteral("nonsense"));
    QCOMPARE(RealSize::calibration(screen), 1.0);
}

void TestZoom::zoomShownFollowsTheScreenDensity()
{
    // A new resolution or scale for the same screen changes its pixels per inch: the zoom shown
    // follows at once, the page keeps its size.
    Window w;
    w.window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w.window));
    auto page = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"));
    QScreen *screen = w.window.screen();
    w.canvas->zoomTo(RealSize::zoomFor(screen));
    QTRY_VERIFY2(page->text().endsWith(QStringLiteral(" · 100%")), qPrintable(page->text()));
    RealSize::setCalibration(screen, 2.0); // as if the screen had twice the pixels an inch
    emit screen->physicalDotsPerInchChanged(screen->physicalDotsPerInch());
    QTRY_VERIFY2(page->text().endsWith(QStringLiteral(" · 50%")), qPrintable(page->text()));
}

void TestZoom::calibrationDialogCalibratesItsOwnScreen()
{
    // The dialog calibrates the screen it is on, which may not be its window's: moved to another
    // screen, it shows that screen's line and calibration, and keeps the correction for it.
    QScreen *screen = QGuiApplication::primaryScreen();
    RealSizeDialog dialog(screen);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto slider = dialog.findChild<QSlider *>();
    QCOMPARE(slider->value(), 1000);
    RealSize::setCalibration(screen, 1.5); // as if the screen it moves to had this calibration
    emit dialog.windowHandle()->screenChanged(screen);
    QCOMPARE(slider->value(), 1500);
    QCOMPARE(dialog.lineLength(), RealSize::pixelsPerInch(screen->physicalDotsPerInch()) * 100.0 / 25.4 * 1.5);
}

void TestZoom::zoomIsKeptWhenTheWindowIsShownAgain()
{
    // A new window fits the page's width; shown again, as after being minimized, it keeps the zoom.
    Window w;
    w.window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w.window));
    w.canvas->zoomTo(2.0);
    w.window.hide();
    w.window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w.window));
    QCOMPARE(w.canvas->zoom(), 2.0);
}

void TestZoom::scrollingReadsNoSettings()
{
    // The zoom shown is worked out from the real size the window keeps, not from the settings file
    // at each scroll step: a calibration written to the file behind the window's back shows only
    // once the window learns of it.
    Window w;
    w.window.resize(800, 600);
    w.window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w.window));
    w.action(QStringLiteral("Add Page"))->trigger();
    auto page = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"));
    QScreen *screen = w.window.screen();
    w.canvas->zoomTo(RealSize::zoomFor(screen));
    QTRY_VERIFY2(page->text().endsWith(QStringLiteral(" · 100%")), qPrintable(page->text()));
    AppSettings().setValue(QStringLiteral("realSizeCalibration/") + RealSize::screenKey(screen), 2.0);
    auto bar = w.canvas->scrollArea()->verticalScrollBar();
    QVERIFY(bar->maximum() > 0);
    bar->setValue(bar->maximum());
    QTRY_VERIFY2(page->text().startsWith(QStringLiteral("Page 2 / 2")), qPrintable(page->text()));
    QVERIFY2(page->text().endsWith(QStringLiteral(" · 100%")), qPrintable(page->text()));
}

void TestZoom::realSizeIsReachedAboveTheZoomLimit()
{
    // On a screen of so many pixels an inch that real size lies above the zoom limit, the limit
    // rises to it, and no further.
    Window w;
    w.canvas->setMaxZoom(12.0);
    w.canvas->zoomTo(12.0);
    QCOMPARE(w.canvas->zoom(), 12.0);
    w.canvas->zoomIn();
    QCOMPARE(w.canvas->zoom(), 12.0);
    w.canvas->setMaxZoom(Widget::MaxZoom);
    w.canvas->zoomTo(12.0);
    QCOMPARE(w.canvas->zoom(), Widget::MaxZoom);
}

void TestZoom::zoomGoesFromATenthToTenTimes()
{
    Window w;
    w.canvas->setMaxZoom(Widget::MaxZoom);
    w.canvas->zoomTo(0.001);
    QCOMPARE(w.canvas->zoom(), 0.1);
    w.canvas->zoomOut();
    QCOMPARE(w.canvas->zoom(), 0.1);
    w.canvas->zoomTo(1000.0);
    QCOMPARE(w.canvas->zoom(), 10.0);
}

void TestZoom::zoomTellsWhatHappensInOrder()
{
    // A step tells of the zoom once the canvas is laid out for it and before the view scrolls; when
    // the pages are drawn sharp, zoomSettled comes before settled.
    Window w;
    w.showPages(3);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    QStringList told;
    const QObject listening;
    connect(w.canvas, &Widget::zoomChanged, &listening, [&] {
        QCOMPARE(w.canvas->canvasRect().size(), w.canvas->pageLayout().canvasSize());
        told << QStringLiteral("zoom %1 at %2").arg(w.canvas->zoom()).arg(w.verticalScrollBar()->value());
    });
    connect(w.canvas, &Widget::zoomSettled, &listening, [&] {
        told << QStringLiteral("sharp");
    });
    connect(w.canvas, &Widget::settled, &listening, [&] {
        told << QStringLiteral("settled");
    });

    w.canvas->zoomIn();
    QCOMPARE(told, QStringList({QStringLiteral("zoom 1.2 at 500")}));
    QVERIFY(w.verticalScrollBar()->value() > 500);
    w.now += 200;
    QTRY_COMPARE(told.size(), 3);
    QCOMPARE(told, QStringList({QStringLiteral("zoom 1.2 at 500"), QStringLiteral("sharp"), QStringLiteral("settled")}));

    told.clear();
    const int at = w.verticalScrollBar()->value();
    w.canvas->zoomTo(2.0);
    QCOMPARE(told, QStringList({QStringLiteral("zoom 2 at %1").arg(at), QStringLiteral("sharp"), QStringLiteral("settled")}));
}

void TestZoom::zoomStepsDrawNoPageBeforeTheySettle_data()
{
    QTest::addColumn<QString>("by");
    QTest::newRow("zoom in") << "in";
    QTest::newRow("zoom out") << "out";
    QTest::newRow("wheel") << "wheel";
}

void TestZoom::zoomStepsDrawNoPageBeforeTheySettle()
{
    // Zoom steps stretch the pages' pictures, also as the view scrolls with them and after; the
    // canvas is busy until the pages are drawn sharp.
    QFETCH(QString, by);
    Window w;
    w.showPages(3);
    w.useTestClock();
    w.verticalScrollBar()->setValue(300);
    QCOMPARE(w.canvas->paintZoom(0), 1.0);
    QVERIFY(!w.canvas->busy());

    if (by == QLatin1String("wheel")) {
        wheel(w.canvas, QPointF(300, 400), 1, Qt::ControlModifier);
    } else if (by == QLatin1String("in")) {
        w.canvas->zoomIn();
    } else {
        w.canvas->zoomOut();
    }
    QVERIFY(w.canvas->zoom() != 1.0);
    QVERIFY(w.verticalScrollBar()->value() != 300);
    QCOMPARE(w.canvas->paintZoom(0), 1.0);
    w.verticalScrollBar()->setValue(w.verticalScrollBar()->value() + 10);
    QCOMPARE(w.canvas->paintZoom(0), 1.0);
    QVERIFY(w.canvas->busy());

    w.canvas->settleZoomSteps();
    QCOMPARE(w.canvas->paintZoom(0), w.canvas->zoom());
    QVERIFY(!w.canvas->busy());
}

void TestZoom::editDuringZoomStepsDrawsThePagesSharp()
{
    // An edit draws into pictures of the canvas's zoom, so it ends the steps first.
    Window w;
    w.useTestClock();
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    QCoreApplication::processEvents();
    QSignalSpy sharp(w.canvas, &Widget::zoomSettled);
    w.canvas->zoomIn();
    w.canvas->undo();
    QTRY_COMPARE(sharp.count(), 1);
    QCOMPARE(w.canvas->paintZoom(0), w.canvas->zoom());
}

void TestZoom::zoomSettlesSomeTimeAfterItsLastStep()
{
    // 150 ms after the last step by the canvas's clock, and once.
    Window w;
    w.useTestClock();
    QSignalSpy sharp(w.canvas, &Widget::zoomSettled);
    w.now = 1000;
    w.canvas->zoomIn();
    w.now += 100;
    w.canvas->zoomIn();
    w.now += 149;
    QTest::qWait(400);
    QCOMPARE(sharp.count(), 0);
    w.now += 1;
    QTRY_COMPARE(sharp.count(), 1);
    w.now += 1000;
    QTest::qWait(400);
    QCOMPARE(sharp.count(), 1);
}

void TestZoom::zoomDrawnSharpEarlyIsNotDrawnAgain()
{
    Window w;
    w.showPages(1);
    QSignalSpy sharp(w.canvas, &Widget::zoomSettled);
    w.canvas->zoomIn();
    w.canvas->settleZoomSteps();
    QCOMPARE(sharp.count(), 1);
    QTest::qWait(400);
    QCOMPARE(sharp.count(), 1);
}

void TestZoom::zoomToTheZoomShownEndsTheSteps()
{
    // Zooming to the zoom the steps reached draws the pages sharp at once; without steps it does
    // nothing, and a step that cannot go further leaves the steps as they are.
    Window w;
    w.useTestClock();
    w.canvas->setMaxZoom(Widget::MaxZoom);
    QSignalSpy sharp(w.canvas, &Widget::zoomSettled);
    w.canvas->zoomIn();
    QCOMPARE(sharp.count(), 0);
    w.canvas->zoomTo(w.canvas->zoom());
    QCOMPARE(sharp.count(), 1);
    w.canvas->zoomTo(w.canvas->zoom());
    QCOMPARE(sharp.count(), 1);

    w.canvas->zoomTo(9.9);
    QCOMPARE(sharp.count(), 2);
    w.canvas->zoomIn();
    w.canvas->zoomIn();
    QCOMPARE(w.canvas->zoom(), Widget::MaxZoom);
    QCOMPARE(sharp.count(), 2);
    QVERIFY(w.canvas->busy());
}

void TestZoom::zoomUnderAStrokeIsNotPreviewed()
{
    // The page drawn on gets its sharp picture when the pen lifts.
    Window w;
    w.useTestClock();
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {200, 100});
    QSignalSpy sharp(w.canvas, &Widget::zoomSettled);
    w.canvas->zoomIn();
    QCOMPARE(sharp.count(), 1);
    QCOMPARE(w.canvas->paintZoom(0), 1.0);
    w.tablet(QEvent::TabletRelease, {200, 100}, 0.0);
    QCOMPARE(w.canvas->paintZoom(0), w.canvas->zoom());
}

void TestZoom::zoomKeepsALaterPageInPlace()
{
    // The gaps between pages do not grow with the zoom: what is kept in place is a place on the
    // page there, not on the canvas.
    Window w;
    w.showPages(12);
    w.verticalScrollBar()->setValue(w.verticalScrollBar()->maximum() - 600);
    const QPointF middle = w.middleOfView();
    w.canvas->zoomTo(2.0);
    QVERIFY(QLineF(w.middleOfView(), middle).length() < 1.0);
}

void TestZoom::zoomStopsAGlide()
{
    Window w;
    w.showPages(5);
    w.useTestClock();
    w.verticalScrollBar()->setValue(500);
    w.flickUp(QTest::createTouchDevice());
    QVERIFY(w.canvas->isGliding());
    w.canvas->zoomIn();
    QVERIFY(!w.canvas->isGliding());
}

void TestZoom::zoomFitsThePageInView()
{
    // To the width and the height of the page in view, not the first, with the pages' middle in
    // the view's.
    Window w;
    QInkDoc::Document document;
    document.pages.assign(3, QInkDoc::Page());
    document.pages.edit(1).setWidth(400.0);
    document.pages.edit(1).setHeight(300.0);
    w.canvas->setDocument(document);
    w.canvas->setMaxZoom(Widget::MaxZoom);
    const QSize view = w.canvas->parentWidget()->size();
    QScrollBar *sideways = w.scrollArea()->horizontalScrollBar();
    const auto toSecondPage = [&] {
        w.canvas->zoomTo(4.0); // wider than the view
        w.canvas->scrollDocumentToPageNum(1);
        QCOMPARE(w.canvas->currentPage(), size_t(1));
        sideways->setValue(0);
    };

    toSecondPage();
    w.canvas->zoomFitWidth();
    QCOMPARE(w.canvas->zoom(), view.width() / 400.0);
    QCOMPARE(sideways->value(), sideways->maximum() / 2);

    toSecondPage();
    const int height = w.canvas->parentWidget()->height();
    w.canvas->zoomFitHeight();
    QCOMPARE(w.canvas->zoom(), height / 300.0);
    QVERIFY(sideways->maximum() > 0);
    QCOMPARE(sideways->value(), sideways->maximum() / 2);
}

void TestZoom::newDocumentIsDrawnAtTheZoomBefore()
{
    // A document that fits the width at the zoom shown before it is drawn all the same.
    Window w;
    w.showPages(3);
    w.canvas->zoomFitWidth();
    const qreal fits = w.canvas->zoom();
    QSignalSpy sharp(w.canvas, &Widget::zoomSettled);
    w.canvas->setDocument(QInkDoc::Document());
    QCOMPARE(w.canvas->zoom(), fits);
    QCOMPARE(sharp.count(), 1);
}

QTEST_MAIN(TestZoom)

#include "tst_zoom.moc"
