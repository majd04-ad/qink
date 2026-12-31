// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for fingers on the canvas: scrolling, pinching, taps with the Text tool, and touch left out
// near the pen; and for PointerInput, which tells pen, mouse and fingers apart.

#include "app/canvas/widget.h"
#include "app/input/pointerinput.h"
#include "apptests.h"
#include "core/model/text.h"
#include "fingers.h"
#include "inputwindow.h"

#include <QApplication>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTabletEvent>
#include <QTest>
#include <QTransform>

#include <optional>
#include <utility>

using Tool = Widget::Tool;

class TestTouch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void pointerInputTurnsTabletEventsIntoPhases();
    void pointerInputLeavesOutTheMouseWhileThePenIsDown();
    void pointerInputLeavesOutTheMouseWhileThePenIsNear();
    void pointerInputLeavesOutTheMouseAFingerMade();
    void pointerInputPinchesOnlyWithTwoFingers();
    void oneFingerScrolls();
    void twoFingersScroll();
    void pinchApartZoomsIn();
    void pinchTogetherZoomsOut();
    void pinchDrawsSharpWhenFingersLift();
    void pinchThenOneFingerScrolls();
    void pinchStopsAtTheZoomLimits();
    void pinchSurvivesAThirdFinger();
    void pinchBesideThePagesZooms();
    void pinchAcrossThePageEdgeZooms();
    void twoFingersScrollBesideThePages();
    void slowFingerScrollsAllTheWay();
    void slowTwoFingerDragScrollsAllTheWay();
    void slowPinchKeepsThePageUnderTheFingers();
    void pinchLeavesALetGoSelectionAlone();
    void touchIsIgnoredWhileThePenIsNear();
    void touchIsIgnoredWhileThePenIsDown();
    void pinchIsIgnoredWhileThePenIsDown();
    void touchStopsWhenThePenComesNear();
    void touchStartedWhileThePenWasNearStaysIgnored();
    void fingerJoiningAnIgnoredTouchIsIgnored();
    void fingerTapOpensTextWithTheTextTool();
    void fingerTapOnTextOpensIt();
    void fingerTapWithOtherToolsDoesNothing();
    void fingerDragDoesNotOpenText();
    void fingerTapWhileEditingEndsTheText();
    void fingerTapsOpenAndEndTextInTurn();
    void fingerTapIsIgnoredWhileThePenIsNear();
    void pointerInputTapIsQuickAndStill();
    void fingerTapInsideTheTextMovesTheCursor();
    void fingerTapThatScrollsOpensTextWhereItLifts();
    void pinchLiftedOneFingerAtATimeIsNoTap();
    void secondFingerOnItsOwnIsNoTap();
    void fingerTapBegunWhileThePenWasNearStaysIgnored();
};

void TestTouch::initTestCase()
{
    prepareAppTests();
}

void TestTouch::init()
{
    settingsOfANewUser();
}

void TestTouch::oneFingerScrolls()
{
    // A finger drags the view and never draws.
    Window w;
    w.canvas->pageAddEnd();
    w.canvas->pageAddEnd();
    w.verticalScrollBar()->setValue(500);
    // In the viewport, which stays where it is while the canvas in it moves, and on the test screen.
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 300), viewport);
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 250), viewport);
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 200), viewport);
    QTest::touchEvent(viewport, screen).release(0, QPoint(300, 200), viewport);

    QVERIFY(qAbs(w.verticalScrollBar()->value() - 600) <= 1); // as far as the finger
    QVERIFY(w.elements().empty());
}

void TestTouch::twoFingersScroll()
{
    // Two fingers never draw, and drag the view, on every system.
    Window w;
    w.canvas->pageAddEnd();
    w.verticalScrollBar()->setValue(500);
    // Touches at the left of the canvas, which is on the test screen (400 pixels wide at 200%).
    QPointingDevice *screen = QTest::createTouchDevice();

    QTest::touchEvent(w.canvas, screen).press(0, QPoint(100, 200), w.canvas).press(1, QPoint(150, 200), w.canvas);
    QTest::touchEvent(w.canvas, screen).move(0, QPoint(100, 100), w.canvas).move(1, QPoint(150, 100), w.canvas);
    QTest::touchEvent(w.canvas, screen).release(0, QPoint(100, 100), w.canvas).release(1, QPoint(150, 100), w.canvas);

    QVERIFY(w.elements().empty());
    QVERIFY(qAbs(w.verticalScrollBar()->value() - 600) <= 1); // as far as the fingers, once
}

namespace
{

// The page position at a position in the scroll area's viewport, which stays where it is while the
// canvas in it zooms and moves.
QPointF pageAtInView(Window &w, QPointF inView)
{
    const QPointF canvasPos = w.canvas->fromView(inView);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    return layout.toPage(canvasPos, layout.pageAt(canvasPos.y()));
}

}

void TestTouch::pinchApartZoomsIn()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    const QPointF pagePos = pageAtInView(w, QPointF(400, 200)); // between the fingers

    pinch(w, screen, {350, 200}, {450, 200}, {300, 200}, {500, 200});

    QCOMPARE(w.canvas->zoom(), 2.0);
    QVERIFY(QLineF(pageAtInView(w, QPointF(400, 200)), pagePos).length() < 1.0);
    QVERIFY(w.elements().empty());
    lift(w, screen, {300, 200}, {500, 200});
}

void TestTouch::pinchTogetherZoomsOut()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    pinch(w, screen, {300, 200}, {500, 200}, {350, 200}, {450, 200});
    QCOMPARE(w.canvas->zoom(), 0.5);
    lift(w, screen, {350, 200}, {450, 200});
}

void TestTouch::pinchDrawsSharpWhenFingersLift()
{
    Window w;
    w.showPages(3);
    w.useTestClock(); // which stands still: only the lift ends the zoom
    QPointingDevice *screen = QTest::createTouchDevice();
    QSignalSpy settled(w.canvas, &Widget::zoomSettled);
    pinch(w, screen, {350, 200}, {450, 200}, {300, 200}, {500, 200});
    QCOMPARE(settled.count(), 0); // stretched while the fingers move
    lift(w, screen, {300, 200}, {500, 200});
    QCOMPARE(settled.count(), 1); // sharp as soon as they lift
}

void TestTouch::pinchThenOneFingerScrolls()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    pinch(w, screen, {350, 300}, {450, 300}, {300, 300}, {500, 300});
    const qreal zoom = w.canvas->zoom();
    const int before = w.verticalScrollBar()->value();

    QTest::touchEvent(viewport, screen).move(0, {300, 300}, viewport).release(1, {500, 300}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 200}, viewport);

    QCOMPARE(w.canvas->zoom(), zoom);
    QVERIFY(qAbs(w.verticalScrollBar()->value() - (before + 100)) <= 1);
    QTest::touchEvent(viewport, screen).release(0, {300, 200}, viewport);
}

void TestTouch::pinchStopsAtTheZoomLimits()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    const QPointF pagePos = pageAtInView(w, QPointF(400, 200)); // between the fingers
    pinch(w, screen, {398, 200}, {402, 200}, {200, 200}, {600, 200});
    QCOMPARE(w.canvas->zoom(), Widget::MaxZoom);
    QVERIFY(QLineF(pageAtInView(w, QPointF(400, 200)), pagePos).length() < 1.0);
    lift(w, screen, {200, 200}, {600, 200});
}

void TestTouch::pinchSurvivesAThirdFinger()
{
    // A third finger stops the pinch while it is down: three fingers neither zoom nor scroll. When
    // it lifts, the two left pinch again from where they are then.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    pinch(w, screen, {350, 200}, {450, 200}, {300, 200}, {500, 200});
    QCOMPARE(w.canvas->zoom(), 2.0);
    const int before = w.verticalScrollBar()->value();

    QTest::touchEvent(viewport, screen).move(0, {300, 200}, viewport).move(1, {500, 200}, viewport).press(2, {400, 400}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 250}, viewport).move(1, {500, 250}, viewport).move(2, {400, 450}, viewport);
    QCOMPARE(w.canvas->zoom(), 2.0);
    QCOMPARE(w.verticalScrollBar()->value(), before);
    const QPointF pagePos = pageAtInView(w, QPointF(400, 250)); // between the two that stay

    QTest::touchEvent(viewport, screen).move(0, {300, 250}, viewport).move(1, {500, 250}, viewport).release(2, {400, 450}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {250, 250}, viewport).move(1, {550, 250}, viewport);

    QCOMPARE(w.canvas->zoom(), 3.0);
    QVERIFY(QLineF(pageAtInView(w, QPointF(400, 250)), pagePos).length() < 1.0);
    lift(w, screen, {250, 250}, {550, 250});
}

void TestTouch::pinchBesideThePagesZooms()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    pinch(w, screen, {50, 200}, {150, 200}, {30, 200}, {170, 200});
    QCOMPARE(w.canvas->zoom(), 1.4);
    lift(w, screen, {30, 200}, {170, 200});
}

void TestTouch::pinchAcrossThePageEdgeZooms()
{
    // One finger beside the page, one on it: still one pinch.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    pinch(w, screen, {150, 200}, {250, 200}, {100, 200}, {300, 200});
    QCOMPARE(w.canvas->zoom(), 2.0);
    lift(w, screen, {100, 200}, {300, 200});
}

void TestTouch::twoFingersScrollBesideThePages()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.verticalScrollBar()->setValue(300);
    pinch(w, screen, {50, 300}, {100, 300}, {50, 200}, {100, 200});
    lift(w, screen, {50, 200}, {100, 200});
    QCOMPARE(w.canvas->zoom(), 1.0);
    QVERIFY(qAbs(w.verticalScrollBar()->value() - 400) <= 1);
}

namespace
{

// A touch event at positions in the viewport in fractions of a pixel, as touch screens report them,
// sent to the viewport as the system sends it.
void sendTouch(Window &w, QPointingDevice *screen, QEvent::Type type, QEventPoint::State state, const QList<std::pair<int, QPointF>> &fingers)
{
    QWidget *viewport = w.scrollArea()->viewport();
    QList<QEventPoint> points;
    for (const auto &[id, pos] : fingers) {
        const QPointF global = viewport->mapToGlobal(pos);
        points.append(QEventPoint(id, state, global, global));
    }
    QTouchEvent event(type, screen, Qt::NoModifier, points);
    QApplication::sendEvent(viewport, &event);
}

}

void TestTouch::slowFingerScrollsAllTheWay()
{
    // 250 moves of 0.4 pixels, each less than a pixel the view can move by: it follows them all.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.verticalScrollBar()->setValue(300);
    sendTouch(w, screen, QEvent::TouchBegin, QEventPoint::State::Pressed, {{0, {300, 300}}});
    for (int i = 1; i <= 250; ++i) {
        sendTouch(w, screen, QEvent::TouchUpdate, QEventPoint::State::Updated, {{0, {300, 300 - 0.4 * i}}});
    }
    sendTouch(w, screen, QEvent::TouchEnd, QEventPoint::State::Released, {{0, {300, 200}}});
    QVERIFY2(qAbs(w.verticalScrollBar()->value() - 400) <= 1, qPrintable(QString::number(w.verticalScrollBar()->value())));
}

void TestTouch::slowTwoFingerDragScrollsAllTheWay()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.verticalScrollBar()->setValue(300);
    sendTouch(w, screen, QEvent::TouchBegin, QEventPoint::State::Pressed, {{0, {300, 300}}, {1, {400, 300}}});
    for (int i = 1; i <= 250; ++i) {
        sendTouch(w, screen, QEvent::TouchUpdate, QEventPoint::State::Updated, {{0, {300, 300 - 0.4 * i}}, {1, {400, 300 - 0.4 * i}}});
    }
    sendTouch(w, screen, QEvent::TouchEnd, QEventPoint::State::Released, {{0, {300, 200}}, {1, {400, 200}}});
    QCOMPARE(w.canvas->zoom(), 1.0);
    QVERIFY2(qAbs(w.verticalScrollBar()->value() - 400) <= 1, qPrintable(QString::number(w.verticalScrollBar()->value())));
}

void TestTouch::slowPinchKeepsThePageUnderTheFingers()
{
    // Fingers spreading slowly around a point that stays put: the page point there stays with it.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    const QPointF centre(400.5, 200.5);
    const QPointF pagePos = pageAtInView(w, centre);
    const auto fingers = [&](qreal half) {
        return QList<std::pair<int, QPointF>>{{0, centre - QPointF(half, 0)}, {1, centre + QPointF(half, 0)}};
    };
    sendTouch(w, screen, QEvent::TouchBegin, QEventPoint::State::Pressed, fingers(50));
    for (int i = 1; i <= 200; ++i) {
        sendTouch(w, screen, QEvent::TouchUpdate, QEventPoint::State::Updated, fingers(50 + 0.25 * i));
    }
    QCOMPARE(w.canvas->zoom(), 2.0);
    const QPointF now = pageAtInView(w, centre);
    QVERIFY2(QLineF(now, pagePos).length() < 1.0,
             qPrintable(QStringLiteral("(%1, %2) is now (%3, %4)").arg(pagePos.x()).arg(pagePos.y()).arg(now.x()).arg(now.y())));
    sendTouch(w, screen, QEvent::TouchEnd, QEventPoint::State::Released, fingers(100));
}

void TestTouch::pinchLeavesALetGoSelectionAlone()
{
    // A selection let go is not drawn again for each zoom step: its picture, at twice the zoom, is
    // as large as its page, and making it made a pinch close up slower with every step.
    Window w;
    w.showPages(3);
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->selectAll();
    w.canvas->letGoSelection();
    const QSize before = w.canvas->editor().selection().buffer().size();
    QPointingDevice *screen = QTest::createTouchDevice();

    pinch(w, screen, {350, 300}, {450, 300}, {300, 300}, {500, 300});
    QCOMPARE(w.canvas->editor().selection().buffer().size(), before);
    lift(w, screen, {300, 300}, {500, 300});
    QCOMPARE(w.canvas->editor().selection().buffer().size(), before);
}

void TestTouch::touchIsIgnoredWhileThePenIsNear()
{
    // A palm on the screen while the pen writes neither scrolls nor zooms.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    w.verticalScrollBar()->setValue(300);
    Window::proximity(true);
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });

    QTest::touchEvent(viewport, screen).press(0, {300, 300}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 200}, viewport);
    QTest::touchEvent(viewport, screen).release(0, {300, 200}, viewport);
    QCOMPARE(w.verticalScrollBar()->value(), 300);

    pinch(w, screen, {350, 200}, {450, 200}, {300, 200}, {500, 200});
    lift(w, screen, {300, 200}, {500, 200});
    QCOMPARE(w.canvas->zoom(), 1.0);
    QCOMPARE(w.verticalScrollBar()->value(), 300);
}

void TestTouch::touchIsIgnoredWhileThePenIsDown()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    w.verticalScrollBar()->setValue(300);
    w.tablet(QEvent::TabletPress, {100, 400});

    QTest::touchEvent(viewport, screen).press(0, {300, 300}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 200}, viewport);
    QTest::touchEvent(viewport, screen).release(0, {300, 200}, viewport);

    QCOMPARE(w.verticalScrollBar()->value(), 300);
    w.tablet(QEvent::TabletRelease, {100, 400}, 0.0);
}

void TestTouch::pinchIsIgnoredWhileThePenIsDown()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    w.verticalScrollBar()->setValue(300);
    w.tablet(QEvent::TabletPress, {100, 400});

    pinch(w, screen, {350, 200}, {450, 200}, {300, 250}, {500, 250});
    lift(w, screen, {300, 250}, {500, 250});

    QCOMPARE(w.canvas->zoom(), 1.0);
    QCOMPARE(w.verticalScrollBar()->value(), 300);
    w.tablet(QEvent::TabletRelease, {100, 400}, 0.0);
}

void TestTouch::touchStopsWhenThePenComesNear()
{
    // A scroll under way stops when the pen comes near, and stays stopped until the fingers lift:
    // the next touch scrolls again.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    w.verticalScrollBar()->setValue(300);
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });

    QTest::touchEvent(viewport, screen).press(0, {300, 400}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 350}, viewport);
    QCOMPARE(w.verticalScrollBar()->value(), 350);
    Window::proximity(true);
    QTest::touchEvent(viewport, screen).move(0, {300, 300}, viewport);
    Window::proximity(false);
    QTest::touchEvent(viewport, screen).move(0, {300, 250}, viewport);
    QTest::touchEvent(viewport, screen).release(0, {300, 250}, viewport);
    QCOMPARE(w.verticalScrollBar()->value(), 350);

    QTest::touchEvent(viewport, screen).press(0, {300, 400}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 350}, viewport);
    QTest::touchEvent(viewport, screen).release(0, {300, 350}, viewport);
    QCOMPARE(w.verticalScrollBar()->value(), 400);
}

void TestTouch::touchStartedWhileThePenWasNearStaysIgnored()
{
    // A palm put down while writing does not scroll once the pen is lifted away.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    w.verticalScrollBar()->setValue(300);
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });

    Window::proximity(true);
    QTest::touchEvent(viewport, screen).press(0, {300, 400}, viewport);
    Window::proximity(false);
    QTest::touchEvent(viewport, screen).move(0, {300, 300}, viewport);
    QTest::touchEvent(viewport, screen).release(0, {300, 300}, viewport);

    QCOMPARE(w.verticalScrollBar()->value(), 300);
}

void TestTouch::fingerJoiningAnIgnoredTouchIsIgnored()
{
    // A palm put down while writing, then a second finger after the pen has gone, beside the page:
    // the two do not pinch.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });

    Window::proximity(true);
    QTest::touchEvent(viewport, screen).press(0, {250, 200}, viewport);
    Window::proximity(false);
    QTest::touchEvent(viewport, screen).move(0, {250, 200}, viewport).press(1, {150, 200}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {300, 200}, viewport).move(1, {100, 200}, viewport);
    lift(w, screen, {300, 200}, {100, 200});

    QCOMPARE(w.canvas->zoom(), 1.0);
}

void TestTouch::fingerTapOpensTextWithTheTextTool()
{
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();

    tap(w, screen, {200, 200});

    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);
    QVERIFY(qAbs(w.canvas->fromView(edit->pos()).x() - 200) <= 1);
}

void TestTouch::fingerTapOnTextOpensIt()
{
    Window w;
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello");
    text.m_font.setPointSizeF(20);
    text.m_transform = QTransform::fromTranslate(100, 100);
    w.canvas->editor().document().pages.edit(0).appendElement(text.clone());
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();

    tap(w, screen, {110, 110});

    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    QVERIFY(w.elements().empty());
}

void TestTouch::fingerTapWithOtherToolsDoesNothing()
{
    Window w;
    QPointingDevice *screen = QTest::createTouchDevice();
    tap(w, screen, {200, 200});
    QVERIFY(w.elements().empty());
    QVERIFY(!shownEditor(w));
}

void TestTouch::fingerDragDoesNotOpenText()
{
    Window w;
    w.showPages(3);
    w.canvas->setCurrentTool(Tool::TEXT);
    w.verticalScrollBar()->setValue(300);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 400), viewport);
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 350), viewport);
    QTest::touchEvent(viewport, screen).release(0, QPoint(300, 350), viewport);

    QVERIFY(!shownEditor(w));
    QCOMPARE(w.verticalScrollBar()->value(), 350);
}

void TestTouch::fingerTapWhileEditingEndsTheText()
{
    // As the pen: a tap while text is being written puts it on the page; the next tap starts more.
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    tap(w, screen, {200, 200});
    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);
    QTest::keyClicks(edit, QStringLiteral("Hi"));

    tap(w, screen, {300, 400});

    QVERIFY(!shownEditor(w));
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestTouch::fingerTapsOpenAndEndTextInTurn()
{
    // Quick taps in a row leave nothing stuck: open, end, open.
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    tap(w, screen, {200, 200});
    QVERIFY(shownEditor(w));
    tap(w, screen, {150, 200}); // beside the text: a tap on it would be the editor's
    QVERIFY(!shownEditor(w));
    tap(w, screen, {200, 200});
    QVERIFY(shownEditor(w));
}

void TestTouch::fingerTapIsIgnoredWhileThePenIsNear()
{
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });
    Window::proximity(true);
    tap(w, screen, {200, 200});
    QVERIFY(!shownEditor(w));
}

void TestTouch::fingerTapInsideTheTextMovesTheCursor()
{
    // Tapping into the text being written puts the cursor there, as in any text field; it does not
    // end the text.
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    tap(w, screen, {200, 200});
    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);
    QTest::keyClicks(edit, QStringLiteral("Hello world"));
    QTest::keyClick(edit, Qt::Key_Home);
    QCOMPARE(edit->textCursor().position(), 0);

    // At the text's end, away from the tap that opened it: two taps in one place are a double tap,
    // which selects a word.
    const QPoint inside(edit->viewport()->contentsRect().right() - 2, edit->viewport()->height() / 2);
    QTest::touchEvent(edit->viewport(), screen).press(0, inside, edit->viewport());
    QTest::touchEvent(edit->viewport(), screen).release(0, inside, edit->viewport());

    QVERIFY(shownEditor(w));
    QVERIFY(w.elements().empty());
    QVERIFY(!edit->textCursor().hasSelection());
    QCOMPARE(edit->textCursor().position(), 11);
}

void TestTouch::fingerTapThatScrollsOpensTextWhereItLifts()
{
    // A tap that moved a few pixels scrolled the view by as much: the text opens under the finger.
    Window w;
    w.showPages(3);
    w.canvas->setCurrentTool(Tool::TEXT);
    w.verticalScrollBar()->setValue(300);
    w.useTestClock();
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 200), viewport);
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 195), viewport);
    QTest::touchEvent(viewport, screen).release(0, QPoint(300, 195), viewport);

    QCOMPARE(w.verticalScrollBar()->value(), 305);
    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);

    // The same place tapped still, in a view scrolled as far.
    Window still;
    still.useTestClock();
    still.showPages(3);
    still.canvas->setCurrentTool(Tool::TEXT);
    still.verticalScrollBar()->setValue(305);
    QWidget *stillViewport = still.scrollArea()->viewport();
    QTest::touchEvent(stillViewport, screen).press(0, QPoint(300, 195), stillViewport);
    QTest::touchEvent(stillViewport, screen).release(0, QPoint(300, 195), stillViewport);
    QPlainTextEdit *stillEdit = shownEditor(still);
    QVERIFY(stillEdit);
    QCOMPARE(edit->pos(), stillEdit->pos());
}

void TestTouch::pinchLiftedOneFingerAtATimeIsNoTap()
{
    Window w;
    w.showPages(3);
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    // One finger lands first, as a hand does, and the other joins it.
    QTest::touchEvent(viewport, screen).press(0, {350, 300}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {350, 300}, viewport).press(1, {450, 300}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {348, 300}, viewport).move(1, {452, 300}, viewport);
    QTest::touchEvent(viewport, screen).move(0, {348, 300}, viewport).release(1, {452, 300}, viewport);
    QTest::touchEvent(viewport, screen).release(0, {348, 300}, viewport);

    QVERIFY(!shownEditor(w));
}

void TestTouch::secondFingerOnItsOwnIsNoTap()
{
    // Qt can send a finger landing beside another as a touch of its own: the two are no tap, even
    // when the second lands too close to the first for the distance to tell.
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    sendTouch(w, screen, QEvent::TouchBegin, QEventPoint::State::Pressed, {{0, {300, 300}}});
    sendTouch(w, screen, QEvent::TouchBegin, QEventPoint::State::Pressed, {{1, {305, 300}}});
    sendTouch(w, screen, QEvent::TouchEnd, QEventPoint::State::Released, {{0, {300, 300}}});
    sendTouch(w, screen, QEvent::TouchEnd, QEventPoint::State::Released, {{1, {305, 300}}});
    QVERIFY(!shownEditor(w));
}

void TestTouch::fingerTapBegunWhileThePenWasNearStaysIgnored()
{
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });
    Window::proximity(true);
    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 300), viewport);
    Window::proximity(false);
    QTest::touchEvent(viewport, screen).release(0, QPoint(300, 300), viewport);
    QVERIFY(!shownEditor(w));
}

void TestTouch::pointerInputTapIsQuickAndStill()
{
    // A tap: one finger, down and up within 500 ms, moving less than 8 pixels.
    QPointingDevice *screen = QTest::createTouchDevice();
    const auto tapOf = [&](QPointF to, quint64 after) {
        PointerInput input;
        QTouchEvent begin(QEvent::TouchBegin, screen, Qt::NoModifier, {QEventPoint(0, QEventPoint::State::Pressed, {100, 100}, {100, 100})});
        begin.setTimestamp(1000);
        input.touchTap(begin);
        input.touchSeen(begin);
        QTouchEvent end(QEvent::TouchEnd, screen, Qt::NoModifier, {QEventPoint(0, QEventPoint::State::Released, to, to)});
        end.setTimestamp(1000 + after);
        const auto at = input.touchTap(end);
        input.touchSeen(end);
        return at;
    };
    QCOMPARE(tapOf({103, 102}, 100), std::optional<QPointF>(QPointF(103, 102)));
    QVERIFY(!tapOf({100, 100}, 600)); // too slow: a finger resting
    QVERIFY(!tapOf({110, 100}, 100)); // too far: a drag
}

// PointerInput on its own, without a canvas.

namespace
{

QTabletEvent tabletEvent(QEvent::Type type, QPointF pos, qreal pressure, Qt::MouseButtons buttons)
{
    const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
    return QTabletEvent(type, stylus(QPointingDevice::PointerType::Pen), pos, pos, pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
}

QMouseEvent mouseEvent(QEvent::Type type)
{
    const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(Qt::LeftButton);
    return QMouseEvent(type, QPointF(10, 10), QPointF(10, 10), changed, buttons, Qt::NoModifier);
}

}

void TestTouch::pointerInputTurnsTabletEventsIntoPhases()
{
    PointerInput input;
    const auto press = input.fromTablet(tabletEvent(QEvent::TabletPress, {5, 6}, 0.5, Qt::LeftButton));
    QVERIFY(press);
    QCOMPARE(press->phase, PointerEvent::Phase::Press);
    QCOMPARE(press->pos, QPointF(5, 6));
    QCOMPARE(press->pressure, 0.5);
    QCOMPARE(press->button, Qt::LeftButton);
    QCOMPARE(press->pointerType, QPointingDevice::PointerType::Pen);
    QVERIFY(press->fromTablet);
    QVERIFY(input.penDown());

    QCOMPARE(input.fromTablet(tabletEvent(QEvent::TabletMove, {7, 8}, 0.7, Qt::LeftButton))->phase, PointerEvent::Phase::Move);
    QCOMPARE(input.fromTablet(tabletEvent(QEvent::TabletRelease, {7, 8}, 0.0, Qt::NoButton))->phase, PointerEvent::Phase::Release);
    QVERIFY(!input.penDown());

    QVERIFY(!input.fromTablet(tabletEvent(QEvent::TabletEnterProximity, {}, 0.0, Qt::NoButton)));
}

void TestTouch::pointerInputLeavesOutTheMouseWhileThePenIsDown()
{
    PointerInput input;
    const auto mouse = input.fromMouse(mouseEvent(QEvent::MouseButtonPress));
    QVERIFY(mouse);
    QCOMPARE(mouse->pressure, 1.0);
    QCOMPARE(mouse->pointerType, QPointingDevice::PointerType::Pen);
    QVERIFY(!mouse->fromTablet);

    input.fromTablet(tabletEvent(QEvent::TabletPress, {5, 6}, 0.5, Qt::LeftButton));
    QVERIFY(!input.fromMouse(mouseEvent(QEvent::MouseMove)));
    input.fromTablet(tabletEvent(QEvent::TabletRelease, {5, 6}, 0.0, Qt::NoButton));
    QVERIFY(input.fromMouse(mouseEvent(QEvent::MouseMove)));

    // Hovering doesn't count as down.
    input.fromTablet(tabletEvent(QEvent::TabletMove, {5, 6}, 0.0, Qt::NoButton));
    QVERIFY(input.fromMouse(mouseEvent(QEvent::MouseMove)));

    // If the pen's release never comes, a mouse release ends its press.
    input.fromTablet(tabletEvent(QEvent::TabletPress, {5, 6}, 0.5, Qt::LeftButton));
    QVERIFY(!input.fromMouse(mouseEvent(QEvent::MouseButtonRelease)));
    QVERIFY(!input.penDown());
    QVERIFY(input.fromMouse(mouseEvent(QEvent::MouseButtonPress)));
}

void TestTouch::pointerInputLeavesOutTheMouseWhileThePenIsNear()
{
    PointerInput input;
    Window::proximity(true);
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });
    QVERIFY(!input.fromMouse(mouseEvent(QEvent::MouseButtonPress)));
    Window::proximity(false);
    QVERIFY(input.fromMouse(mouseEvent(QEvent::MouseButtonPress)));
}

void TestTouch::pointerInputLeavesOutTheMouseAFingerMade()
{
    // Windows passes the mouse messages a finger makes on with the touch screen as their device,
    // and Qt does the same with the mouse events it makes from touches no one took.
    PointerInput input;
    const QPointingDevice *screen = QTest::createTouchDevice();
    for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseMove, QEvent::MouseButtonRelease}) {
        const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(Qt::LeftButton);
        const QMouseEvent event(type, QPointF(10, 10), QPointF(10, 10), changed, buttons, Qt::NoModifier, screen);
        QVERIFY(!input.fromMouse(event));
    }
    QVERIFY(input.fromMouse(mouseEvent(QEvent::MouseButtonPress)));
}

void TestTouch::pointerInputPinchesOnlyWithTwoFingers()
{
    // Exactly two points pinch; one scrolls instead, and three do neither.
    QPointingDevice *screen = QTest::createTouchDevice();
    const auto points = [](int count) {
        QList<QEventPoint> list;
        for (int i = 0; i < count; ++i) {
            list.append(QEventPoint(i, QEventPoint::State::Updated, QPointF(10.0 * i, 0), QPointF(10.0 * i, 0)));
        }
        return list;
    };
    const PointerInput input;
    QVERIFY(!input.touchPinch(QTouchEvent(QEvent::TouchUpdate, screen, Qt::NoModifier, points(1))));
    QVERIFY(input.touchPinch(QTouchEvent(QEvent::TouchUpdate, screen, Qt::NoModifier, points(2))));
    QVERIFY(!input.touchPinch(QTouchEvent(QEvent::TouchUpdate, screen, Qt::NoModifier, points(3))));
}

QTEST_MAIN(TestTouch)

#include "tst_touch.moc"
