// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the eraser end, the pen's and the mouse's buttons, press and hold, and gestures whose
// end is lost.

#include "app/appsettings.h"
#include "app/canvas/widget.h"
#include "app/input/penbuttons.h"
#include "app/ui/mainwindow.h"
#include "app/ui/quickmenu.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "inputwindow.h"
#include "testaccess.h"

#include <QApplication>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

#include <utility>

using QInkDoc::Stroke;
using Tool = Widget::Tool;

class TestPenButtons : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void mouseDrawsAtFullPressure();
    void eraserEndErasesAndGivesThePenBack();
    void sideButtonOpensQuickMenu();
    void middleButtonScrolls();
    void penButtonCanUndo();
    void penButtonCanDoNothing();
    void penButtonCanOpenTheQuickMenu();
    void mouseButtonsFollowThePenButtons();
    void pressAndHoldOpensTheQuickMenu();
    void movingBeforeTheHoldDraws();
    void pressAndHoldSetToNothingDrawsADot();
    void mouseHoldDoesNothing();
    void pressAndHoldCanLendTheHand();
    void pressAndHoldWithTheHighlighterOpensTheQuickMenu();
    void zoomWhileHoldingIsNoHold();
    void sideButtonInTheAirLendsTheToolToTheTip();
    void sideButtonLetGoWhileDrawingLendsUntilTheTipLifts();
    void penGestureEndsWhenThePenLeaves();
    void sideButtonInTheAirThenLeavingGivesTheToolBack();
    void fingerScrollsAfterThePenLeftWithoutARelease();
    void mouseDrawsAfterThePenLeftWithoutARelease();
    void sideButtonWithTheEraserEndInTheAirErasesNothing();
    void sideButtonHeldLendsToTheEraserEndToo();
    void lentToolIsGivenBackWhenItsButtonIsLetGoUnderTheQuickMenu();
    void strokeEndsWhenTheCanvasIsHidden_data();
    void strokeEndsWhenTheCanvasIsHidden();
    void sideButtonLetGoOutsideTheWindowGivesTheToolBackAtTheNextPress();
    void releaseUnderAnotherButtonEndsTheStroke();
    void mouseStrokeOutlivesThePenLeaving();
    void holdingStillBeforeDraggingKeepsTheGesture_data();
    void holdingStillBeforeDraggingKeepsTheGesture();
    void holdOnASelectionThenDragMovesIt();
    void holdAndLiftOpensTheQuickMenu_data();
    void holdAndLiftOpensTheQuickMenu();
    void holdAndLiftOnASelectionLeavesItAsItWas();
    void holdAndLiftTakesBackThePolygonsCorner();
    void holdAndLiftErasesWhatIsThere();
    void holdAndLiftIsNoHold_data();
    void holdAndLiftIsNoHold();
    void penButtonsMenuShowsTheMapping();
    void penButtonsMenuSetsAndKeepsTheMapping();
    void penButtonsCannotLendThePolygon();
    void penButtonsListTheShapesInASubmenu();
    void polygonShowsWhileALentPenDraws();
    void mouseIsIgnoredWhileThePenIsNear();
    void mouseIsIgnoredWhileThePenIsDown();
    void mouseDrawsAfterThePenIsLifted();
    void temporaryToolsShowAndGiveTheToolBack_data();
    void temporaryToolsShowAndGiveTheToolBack();
    void temporaryEraserShowsOnTheEraserButton();
    void panningKeepsTheSelection_data();
    void panningKeepsTheSelection();
    void otherButtonsDuringAStrokeChangeNothing();
    void choosingAToolFinishesTheText();
    void choosingAToolEndsAStrokeWhoseReleaseWasLost();
    void pressAfterALostReleaseStartsANewStroke();
    void gesturesTellWhatHappensInOrder_data();
    void gesturesTellWhatHappensInOrder();
};

void TestPenButtons::initTestCase()
{
    prepareAppTests();
}

void TestPenButtons::init()
{
    settingsOfANewUser();
}

void TestPenButtons::mouseDrawsAtFullPressure()
{
    Window w;
    w.mouseStroke({{100, 100}, {150, 120}, {200, 140}});

    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke);
    QCOMPARE(stroke->points.first(), QPointF(100, 100));
    for (const qreal pressure : stroke->pressures) {
        QCOMPARE(pressure, 1.0);
    }
}

void TestPenButtons::eraserEndErasesAndGivesThePenBack()
{
    // Turning the stylus around erases with the eraser tool, as one undo step; putting the eraser
    // end down switches to the eraser tool, and lifting it switches back to the pen.
    Window w;
    w.tabletStroke({{100, 200}, {300, 200}}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(1));
    const int depth = w.canvas->editor().undoStack().count();

    // Down across the line, in steps a pen reports (the eraser takes a 10-point square off each
    // position it reports).
    const auto eraser = QPointingDevice::PointerType::Eraser;
    w.tablet(QEvent::TabletPress, {200, 180}, 1.0, eraser);
    QCOMPARE(w.canvas->currentTool(), Tool::ERASER);
    for (qreal y = 190; y <= 220; y += 10) {
        w.tablet(QEvent::TabletMove, {200, y}, 1.0, eraser);
    }
    w.tablet(QEvent::TabletRelease, {200, 220}, 0.0, eraser);

    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    // Cut in two where the eraser crossed it.
    QCOMPARE(w.elements().size(), size_t(2));
    for (size_t i = 0; i < 2; ++i) {
        const QRectF piece = w.stroke(i)->points.boundingRect();
        QVERIFY2(piece.right() <= 195 || piece.left() >= 205, qPrintable(QStringLiteral("a piece spans %1 to %2").arg(piece.left()).arg(piece.right())));
    }
    QCOMPARE(w.canvas->editor().undoStack().count(), depth + 1);
    w.canvas->editor().undoStack().undo();
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::sideButtonOpensQuickMenu()
{
    // The pen's side button (a right click) opens the quick menu where the pen is, and draws nothing.
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {300, 300}, 0.5, QPointingDevice::PointerType::Pen, Qt::RightButton);
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::RightButton);

    QCOMPARE(quickMenu.size(), 1);
    QCOMPARE(quickMenu.at(0).at(0).toPointF(), QPointF(300, 300));
    QVERIFY(w.elements().empty());
    auto menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    menu->close();
}

void TestPenButtons::middleButtonScrolls()
{
    // The pen's other button (a middle click) drags the view like the hand tool, and lifting it
    // gives the pen back.
    Window w;
    w.canvas->pageAddEnd();
    w.canvas->pageAddEnd();
    w.verticalScrollBar()->setValue(500);

    w.tablet(QEvent::TabletPress, {300, 700}, 0.5, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QCOMPARE(w.canvas->currentTool(), Tool::HAND);
    w.tablet(QEvent::TabletMove, {300, 600}, 0.5, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QCOMPARE(w.verticalScrollBar()->value(), 600);
    w.tablet(QEvent::TabletRelease, {300, 600}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);

    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    QVERIFY(w.elements().empty());
}

void TestPenButtons::penButtonCanUndo()
{
    Window w;
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(1));
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::Undo});

    w.tablet(QEvent::TabletPress, {300, 300}, 0.5, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);

    QVERIFY(w.elements().empty());
    QCOMPARE(w.canvas->editor().undoStack().index(), 0);
}

void TestPenButtons::penButtonCanDoNothing()
{
    // Set to nothing, the eraser end neither erases nor draws.
    Window w;
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    w.canvas->setButtonAction(PenButtons::Button::EraserEnd, {PenButtons::Action::Kind::Nothing});

    w.tabletStroke({{100, 100}, {150, 100}, {200, 100}}, {1.0, 1.0, 1.0}, QPointingDevice::PointerType::Eraser);

    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.canvas->editor().undoStack().count(), 1);
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
}

void TestPenButtons::penButtonCanOpenTheQuickMenu()
{
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::QuickMenu});

    w.tablet(QEvent::TabletPress, {300, 300}, 0.5, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);

    QCOMPARE(quickMenu.size(), 1);
    QVERIFY(w.elements().empty());
    auto menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    menu->close();
}

void TestPenButtons::mouseButtonsFollowThePenButtons()
{
    // The mouse's right button does what the pen's first side button does.
    Window w;
    w.mouseStroke({{100, 100}, {200, 100}});
    QCOMPARE(w.elements().size(), size_t(1));
    w.canvas->setButtonAction(PenButtons::Button::First, {PenButtons::Action::Kind::Undo});

    w.mouse(QEvent::MouseButtonPress, {300, 300}, Qt::RightButton);
    w.mouse(QEvent::MouseButtonRelease, {300, 300}, Qt::RightButton);

    QVERIFY(w.elements().empty());
}

void TestPenButtons::pressAndHoldOpensTheQuickMenu()
{
    // The pen tip held still opens the quick menu where it is, and leaves no dot.
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    const QRect around(280, 280, 40, 40);
    const QImage blank = pictureOf(*w.canvas, around);
    w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
    w.tablet(QEvent::TabletMove, {302, 301}, 1.0); // a hand is never quite still
    w.tablet(QEvent::TabletMove, {302, 303}, 1.0); // 3.6 from where it landed: still held
    QVERIFY(pictureOf(*w.canvas, around) != blank); // the pen draws until it is known to be held
    QVERIFY(holdTimeOver(w.canvas));
    QCOMPARE(pictureOf(*w.canvas, around), blank);
    w.tablet(QEvent::TabletRelease, {302, 303}, 0.0);

    QCOMPARE(quickMenu.size(), 1);
    QCOMPARE(quickMenu.at(0).at(0).toPointF(), QPointF(300, 300));
    QVERIFY(w.elements().empty());
    QCOMPARE(w.canvas->editor().undoStack().count(), 0);
    auto menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    menu->close();
}

void TestPenButtons::movingBeforeTheHoldDraws()
{
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {300, 300}, 0.5);
    w.tablet(QEvent::TabletMove, {320, 300}, 0.5);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletRelease, {320, 300}, 0.0);

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::pressAndHoldSetToNothingDrawsADot()
{
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.canvas->setButtonAction(PenButtons::Button::PressAndHold, {PenButtons::Action::Kind::Nothing});
    w.tablet(QEvent::TabletPress, {300, 300}, 0.5);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0);

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::mouseHoldDoesNothing()
{
    // Press and hold is the pen tip's: the mouse held still draws a dot, as it always did.
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.mouse(QEvent::MouseButtonPress, {300, 300});
    QVERIFY(holdTimeOver(w.canvas));
    w.mouse(QEvent::MouseButtonRelease, {300, 300});

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::pressAndHoldCanLendTheHand()
{
    // Mapped to lend the hand, holding the pen still and then dragging moves the view.
    Window w;
    w.showPages(3);
    w.verticalScrollBar()->setValue(300);
    w.canvas->setButtonAction(PenButtons::Button::PressAndHold, {PenButtons::Action::Kind::LendTool, Tool::HAND});
    w.tablet(QEvent::TabletPress, {300, 700}, 0.5);
    QVERIFY(holdTimeOver(w.canvas));
    QCOMPARE(w.canvas->currentTool(), Tool::HAND);
    w.tablet(QEvent::TabletMove, {300, 600}, 0.5);
    QCOMPARE(w.verticalScrollBar()->value(), 400);
    w.tablet(QEvent::TabletRelease, {300, 600}, 0.0);

    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    QVERIFY(w.elements().empty());
}

void TestPenButtons::pressAndHoldWithTheHighlighterOpensTheQuickMenu()
{
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0);

    QCOMPARE(quickMenu.size(), 1);
    QVERIFY(w.elements().empty());
    auto menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    menu->close();
}

namespace
{

// A loop around a stroke from (100, 200) to (200, 200).
const QList<QPointF> loopAround{{80, 180}, {220, 180}, {220, 220}, {80, 220}, {80, 182}};

}

void TestPenButtons::sideButtonInTheAirLendsTheToolToTheTip()
{
    // The side button, pressed with the pen in the air, picks the tool; the tip draws with it, and
    // letting go of the button gives the tool back.
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::SELECT});
    const auto pen = QPointingDevice::PointerType::Pen;
    const auto side = Qt::MiddleButton;

    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, pen, side);
    w.tablet(QEvent::TabletMove, {320, 300}, 0.0, pen, side);
    QCOMPARE(w.canvas->currentTool(), Tool::SELECT);
    QCOMPARE(w.checkedTool(), QStringLiteral("Select"));
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE); // nothing drawn in the air

    w.tablet(QEvent::TabletPress, loopAround.first(), 1.0, pen, Qt::LeftButton, side);
    for (const QPointF &pos : loopAround) {
        w.tablet(QEvent::TabletMove, pos, 1.0, pen, Qt::LeftButton, side);
    }
    w.tablet(QEvent::TabletRelease, loopAround.last(), 0.0, pen, Qt::LeftButton, side);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED); // as soon as the tip lifts
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
    QCOMPARE(w.canvas->currentTool(), Tool::SELECT); // the button is still down

    w.tablet(QEvent::TabletRelease, {100, 300}, 0.0, pen, side);
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
}

void TestPenButtons::sideButtonLetGoWhileDrawingLendsUntilTheTipLifts()
{
    Window w;
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::LINE});
    const auto pen = QPointingDevice::PointerType::Pen;
    const auto side = Qt::MiddleButton;
    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, pen, side);
    w.tablet(QEvent::TabletPress, {100, 100}, 1.0, pen, Qt::LeftButton, side);
    w.tablet(QEvent::TabletMove, {150, 100}, 1.0, pen, Qt::LeftButton, side);

    w.tablet(QEvent::TabletRelease, {150, 100}, 1.0, pen, side, Qt::LeftButton); // the button, not the tip
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    w.tablet(QEvent::TabletMove, {200, 100}, 1.0, pen, Qt::LeftButton);
    w.tablet(QEvent::TabletRelease, {200, 100}, 0.0, pen, Qt::LeftButton);

    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    QCOMPARE(w.elements().size(), size_t(1)); // one ruler line
}

void TestPenButtons::penGestureEndsWhenThePenLeaves()
{
    // The tip draws a lasso lent by a side button, and the pen leaves the screen with the button
    // down: the releases never come. The lasso ends where the pen left, and the tool comes back.
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::SELECT});
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });
    const auto pen = QPointingDevice::PointerType::Pen;
    const auto side = Qt::MiddleButton;
    Window::proximity(true);
    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, pen, side);
    w.tablet(QEvent::TabletPress, loopAround.first(), 1.0, pen, Qt::LeftButton, side);
    for (const QPointF &pos : loopAround) {
        w.tablet(QEvent::TabletMove, pos, 1.0, pen, Qt::LeftButton, side);
    }

    Window::proximity(false);

    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
}

void TestPenButtons::sideButtonInTheAirThenLeavingGivesTheToolBack()
{
    Window w;
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::SELECT});
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });
    Window::proximity(true);
    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QCOMPARE(w.canvas->currentTool(), Tool::SELECT);
    Window::proximity(false);
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
}

void TestPenButtons::fingerScrollsAfterThePenLeftWithoutARelease()
{
    // The pen left in the middle of a stroke, as on Wayland when it runs off the window: its
    // release never comes, and a finger is a finger again, not the palm of a hand that writes.
    static QPointingDevice *screen = QTest::createTouchDevice();
    Window w;
    w.showPages(3);
    Window::proximity(true);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {150, 100});
    Window::proximity(false);
    QCOMPARE(w.elements().size(), size_t(1)); // the stroke is kept

    QScrollBar *bar = w.scrollArea()->verticalScrollBar();
    QWidget *viewport = w.scrollArea()->viewport();
    const int before = bar->value();
    QTest::touchEvent(viewport, screen).press(0, QPoint(300, 400), viewport);
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 350), viewport);
    QTest::touchEvent(viewport, screen).move(0, QPoint(300, 300), viewport);
    const int after = bar->value();
    QTest::touchEvent(viewport, screen).release(0, QPoint(300, 300), viewport);
    QCOMPARE(after, before + 100);
}

void TestPenButtons::mouseDrawsAfterThePenLeftWithoutARelease()
{
    Window w;
    Window::proximity(true);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {150, 100});
    Window::proximity(false);
    QCOMPARE(w.elements().size(), size_t(1));
    w.mouseStroke({{100, 300}, {200, 300}});
    QCOMPARE(w.elements().size(), size_t(2));
}

void TestPenButtons::sideButtonWithTheEraserEndInTheAirErasesNothing()
{
    // With the pen turned round, over ink: its side buttons do what they do with the tip.
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->setButtonAction(PenButtons::Button::First, {PenButtons::Action::Kind::LendTool, Tool::SELECT});
    const auto eraser = QPointingDevice::PointerType::Eraser;
    for (const auto &[button, tool] : {std::pair{Qt::RightButton, Tool::SELECT}, std::pair{Qt::MiddleButton, Tool::HAND}}) {
        w.tablet(QEvent::TabletPress, {150, 200}, 0.0, eraser, button);
        QCOMPARE(w.canvas->currentTool(), tool);
        w.tablet(QEvent::TabletMove, {152, 200}, 0.0, eraser, button);
        w.tablet(QEvent::TabletRelease, {152, 200}, 0.0, eraser, button);
        QCOMPARE(w.canvas->currentTool(), Tool::PEN);
        QCOMPARE(w.canvas->editor().undoStack().count(), 1);
    }
    // Touching the screen it erases, whatever button the driver names.
    w.tablet(QEvent::TabletPress, {150, 200}, 0.5, eraser, Qt::RightButton);
    w.tablet(QEvent::TabletRelease, {150, 200}, 0.0, eraser, Qt::RightButton);
    QCOMPARE(w.elements().size(), size_t(2)); // cut in two
}

void TestPenButtons::sideButtonHeldLendsToTheEraserEndToo()
{
    // What the toolbar shows is what draws: the tool the side button lends, not the eraser.
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::LINE});
    const auto eraser = QPointingDevice::PointerType::Eraser;
    const auto side = Qt::MiddleButton;
    w.tablet(QEvent::TabletPress, {150, 150}, 0.0, eraser, side);
    w.tablet(QEvent::TabletPress, {150, 150}, 1.0, eraser, Qt::LeftButton, side);
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    w.tablet(QEvent::TabletMove, {150, 250}, 1.0, eraser, Qt::LeftButton, side);
    w.tablet(QEvent::TabletRelease, {150, 250}, 0.0, eraser, Qt::LeftButton, side);
    QCOMPARE(w.elements().size(), size_t(2)); // the line drawn across
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    w.tablet(QEvent::TabletRelease, {150, 250}, 0.0, eraser, side);
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    // Without the button it erases again.
    w.tablet(QEvent::TabletPress, {150, 200}, 0.5, eraser);
    QCOMPARE(w.canvas->currentTool(), Tool::ERASER);
    w.tablet(QEvent::TabletRelease, {150, 200}, 0.0, eraser);
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
}

void TestPenButtons::lentToolIsGivenBackWhenItsButtonIsLetGoUnderTheQuickMenu()
{
    Window w;
    const auto pen = QPointingDevice::PointerType::Pen;
    const auto side = Qt::MiddleButton; // lends the Hand
    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, pen, side);
    QCOMPARE(w.canvas->currentTool(), Tool::HAND);
    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, pen, Qt::RightButton, side); // the quick menu
    const QPointer<QuickMenu> menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0, pen, Qt::RightButton, side);
    QCOMPARE(w.canvas->currentTool(), Tool::HAND); // still held
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0, pen, side);
    menu->close();
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    QCOMPARE(w.checkedTool(), QStringLiteral("Pen"));
}

void TestPenButtons::strokeEndsWhenTheCanvasIsHidden_data()
{
    QTest::addColumn<bool>("withPen");
    QTest::newRow("pen") << true;
    QTest::newRow("mouse") << false;
}

void TestPenButtons::strokeEndsWhenTheCanvasIsHidden()
{
    // The release may go elsewhere then: the stroke is kept as it is, and the canvas is free.
    QFETCH(bool, withPen);
    Window w;
    if (withPen) {
        w.tablet(QEvent::TabletPress, {100, 100});
        w.tablet(QEvent::TabletMove, {150, 100});
    } else {
        w.mouse(QEvent::MouseButtonPress, {100, 100});
        w.mouse(QEvent::MouseMove, {150, 100});
    }
    QVERIFY(w.canvas->gestureUnderWay());
    w.window.hide();
    QVERIFY(!w.canvas->gestureUnderWay());
    QCOMPARE(w.elements().size(), size_t(1));
    w.window.show();
    w.mouseStroke({{100, 300}, {200, 300}});
    QCOMPARE(w.elements().size(), size_t(2));
}

void TestPenButtons::sideButtonLetGoOutsideTheWindowGivesTheToolBackAtTheNextPress()
{
    // Let go where the window gets no pen events, a side button never says so: the next press of
    // the tip alone, without it, tells.
    Window w;
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::SELECT});
    w.tablet(QEvent::TabletPress, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QCOMPARE(w.canvas->currentTool(), Tool::SELECT);
    w.tablet(QEvent::TabletPress, {100, 200});
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    w.tablet(QEvent::TabletMove, {200, 200});
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    QCOMPARE(w.elements().size(), size_t(1));
    QVERIFY(w.stroke(0));
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    QCOMPARE(w.checkedTool(), QStringLiteral("Pen"));
}

void TestPenButtons::releaseUnderAnotherButtonEndsTheStroke()
{
    // Some drivers report the tip's release under another button: with none left down, the stroke
    // has ended all the same.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 200});
    w.tablet(QEvent::TabletMove, {200, 200});
    QVERIFY(w.canvas->penGestureUnderway());
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QVERIFY(!w.canvas->penGestureUnderway());
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::mouseStrokeOutlivesThePenLeaving()
{
    Window w;
    w.mouse(QEvent::MouseButtonPress, {100, 100});
    w.mouse(QEvent::MouseMove, {150, 100});
    Window::proximity(false); // a pen elsewhere, leaving: not the mouse's gesture
    w.mouse(QEvent::MouseMove, {200, 100});
    w.mouse(QEvent::MouseButtonRelease, {200, 100});

    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.last(), QPointF(200, 100));
}

void TestPenButtons::zoomWhileHoldingIsNoHold()
{
    // A zoom puts what the pen drew so far into the document: holding on after it opens no quick
    // menu, and the dot drawn stays, as any stroke drawn across a zoom does.
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
    w.canvas->zoomTo(2.0);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0);

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::holdingStillBeforeDraggingKeepsTheGesture_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<size_t>("elements"); // after the drag

    QTest::newRow("ruler") << Tool::LINE << size_t(1);
    QTest::newRow("circle") << Tool::CIRCLE << size_t(1);
    QTest::newRow("rectangle") << Tool::RECT << size_t(1);
    QTest::newRow("select") << Tool::SELECT << size_t(0);
    QTest::newRow("rectangular select") << Tool::RECT_SELECT << size_t(0);
    QTest::newRow("hand") << Tool::HAND << size_t(0);
    QTest::newRow("eraser") << Tool::ERASER << size_t(0);
    QTest::newRow("text") << Tool::TEXT << size_t(0);
}

void TestPenButtons::holdingStillBeforeDraggingKeepsTheGesture()
{
    // With other tools than the writing ones, pausing to aim before dragging is part of the gesture,
    // which goes on.
    QFETCH(Tool, tool);
    QFETCH(size_t, elements);
    Window w;
    w.canvas->setCurrentTool(tool);
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);

    w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletMove, {400, 350}, 1.0);
    w.tablet(QEvent::TabletRelease, {400, 350}, 0.0);

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.elements().size(), elements);
}

void TestPenButtons::holdAndLiftOpensTheQuickMenu_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("line") << Tool::LINE;
    QTest::newRow("circle") << Tool::CIRCLE;
    QTest::newRow("polygon") << Tool::POLYGON;
    QTest::newRow("select") << Tool::SELECT;
    QTest::newRow("rectangular select") << Tool::RECT_SELECT;
    QTest::newRow("hand") << Tool::HAND;
    QTest::newRow("eraser") << Tool::ERASER;
    QTest::newRow("stroke eraser") << Tool::STROKE_ERASER;
    QTest::newRow("text") << Tool::TEXT;
}

void TestPenButtons::holdAndLiftOpensTheQuickMenu()
{
    // Held still and lifted, the pen does nothing of the tool's: the quick menu opens where it was.
    QFETCH(Tool, tool);
    Window w;
    w.tabletStroke({{305, 200}, {305, 292}}, {1.0, 1.0}); // a tap would select it
    w.canvas->setCurrentTool(tool);
    const int steps = w.canvas->editor().undoStack().count();
    const QRect around(260, 295, 80, 80);
    const QImage before = pictureOf(*w.canvas, around);
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
    w.tablet(QEvent::TabletMove, {302, 303}, 1.0);
    QVERIFY(holdTimeOver(w.canvas));
    QCOMPARE(quickMenu.size(), 0); // it may still go on
    w.tablet(QEvent::TabletMove, {303, 302}, 1.0);
    w.tablet(QEvent::TabletRelease, {303, 302}, 0.0);

    QCOMPARE(quickMenu.size(), 1);
    QCOMPARE(quickMenu.at(0).at(0).toPointF(), QPointF(300, 300));
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
    QCOMPARE(w.canvas->editor().undoStack().count(), steps);
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(pictureOf(*w.canvas, around), before);
    QCOMPARE(w.canvas->currentTool(), tool);
    auto menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    menu->close();
    QVERIFY(w.canvas->inputEnabled());
    // The next tap is only that.
    w.tablet(QEvent::TabletPress, {500, 300}, 1.0);
    w.tablet(QEvent::TabletRelease, {500, 300}, 0.0);
    QCOMPARE(quickMenu.size(), 1);
}

void TestPenButtons::holdAndLiftOnASelectionLeavesItAsItWas()
{
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->selectAll();
    const int steps = w.canvas->editor().undoStack().count();
    const QRectF box = w.canvas->editor().selection().boundingRect();
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {150, 200}, 1.0);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletMove, {152, 203}, 1.0);
    w.tablet(QEvent::TabletRelease, {152, 203}, 0.0);

    QCOMPARE(quickMenu.size(), 1); // to copy it, for one
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), box);
    QVERIFY(w.canvas->editor().selection().pendingTransform().isIdentity());
    QCOMPARE(w.canvas->editor().undoStack().count(), steps);
    auto menu = w.window.findChild<QuickMenu *>();
    QVERIFY(menu);
    menu->close();
}

void TestPenButtons::holdAndLiftTakesBackThePolygonsCorner()
{
    Window w;
    w.canvas->setCurrentTool(Tool::POLYGON);
    const auto tap = [&w](QPointF pos, bool held) {
        w.tablet(QEvent::TabletPress, pos, 1.0);
        QVERIFY(!held || holdTimeOver(w.canvas));
        w.tablet(QEvent::TabletRelease, pos, 0.0);
    };
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    tap({100, 100}, false);
    tap({200, 100}, false);
    tap({300, 300}, true);
    QCOMPARE(quickMenu.size(), 1);
    w.window.findChild<QuickMenu *>()->close();
    tap({200, 200}, false);
    // Held on its first corner, it closes: that was meant.
    tap({100, 100}, true);
    QCOMPARE(quickMenu.size(), 1);
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100), QPointF(200, 200), QPointF(100, 100)}));
}

void TestPenButtons::holdAndLiftErasesWhatIsThere()
{
    Window w;
    w.tabletStroke({{100, 300}, {500, 300}}, {1.0, 1.0});
    w.canvas->setCurrentTool(Tool::STROKE_ERASER);
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0);
    QCOMPARE(quickMenu.size(), 0);
    QVERIFY(w.elements().empty());
}

void TestPenButtons::holdAndLiftIsNoHold_data()
{
    QTest::addColumn<QString>("how");
    for (const char *how : {"moved away and back", "a mouse", "zoomed", "the pen left", "lends a tool", "nothing"}) {
        QTest::newRow(how) << QString::fromLatin1(how);
    }
}

void TestPenButtons::holdAndLiftIsNoHold()
{
    QFETCH(QString, how);
    Window w;
    w.canvas->setCurrentTool(Tool::LINE);
    if (how == u"lends a tool") {
        w.canvas->setButtonAction(PenButtons::Button::PressAndHold, {PenButtons::Action::Kind::LendTool, Tool::HAND});
    } else if (how == u"nothing") {
        w.canvas->setButtonAction(PenButtons::Button::PressAndHold, {PenButtons::Action::Kind::Nothing});
    }
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    if (how == u"a mouse") {
        w.mouse(QEvent::MouseButtonPress, {300, 300});
        QVERIFY(holdTimeOver(w.canvas));
        w.mouse(QEvent::MouseButtonRelease, {300, 300});
    } else {
        w.tablet(QEvent::TabletPress, {300, 300}, 1.0);
        QVERIFY(holdTimeOver(w.canvas));
        if (how == u"moved away and back") {
            w.tablet(QEvent::TabletMove, {340, 300}, 1.0);
            w.tablet(QEvent::TabletMove, {300, 300}, 1.0);
        } else if (how == u"zoomed") {
            w.canvas->zoomTo(2.0);
        } else if (how == u"the pen left") {
            TestAccess::gestures(w.canvas).penLeft();
        }
        w.tablet(QEvent::TabletRelease, {300, 300}, 0.0);
    }
    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
}

void TestPenButtons::holdOnASelectionThenDragMovesIt()
{
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->selectAll();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    const int steps = w.canvas->editor().undoStack().count();

    w.tablet(QEvent::TabletPress, {150, 200}, 1.0);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletMove, {150, 250}, 1.0);
    w.tablet(QEvent::TabletRelease, {150, 250}, 0.0);

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(w.canvas->editor().undoStack().count(), steps + 1); // moved
}

namespace
{

// The checked choice in Tools › Pen Buttons › the button's menu.
QString penButtonChoice(MainWindow &window, const QString &button)
{
    auto menu = window.findChild<QMenu *>(QStringLiteral("penButtonsMenu"));
    if (!menu) {
        return {};
    }
    for (QAction *entry : menu->actions()) {
        if (entry->menu() && entry->text() == button) {
            for (QAction *choice : allActions(entry->menu())) {
                if (choice->isChecked()) {
                    return choice->text();
                }
            }
        }
    }
    return {};
}

QAction *penButtonAction(MainWindow &window, const QString &button, const QString &choice)
{
    auto menu = window.findChild<QMenu *>(QStringLiteral("penButtonsMenu"));
    for (QAction *entry : menu ? menu->actions() : QList<QAction *>()) {
        if (entry->menu() && entry->text() == button) {
            for (QAction *action : allActions(entry->menu())) {
                if (action->text() == choice) {
                    return action;
                }
            }
        }
    }
    return nullptr;
}

}

void TestPenButtons::penButtonsMenuShowsTheMapping()
{
    Window w;
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("Eraser End")), QStringLiteral("Eraser"));
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("First Side Button")), QStringLiteral("Quick Menu"));
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("Second Side Button")), QStringLiteral("Hand"));
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("Press and Hold")), QStringLiteral("Quick Menu"));
}

void TestPenButtons::penButtonsCannotLendThePolygon()
{
    // The polygon keeps its corners between taps for the chosen tool only: no button lends it, and
    // every button lends the dragged shapes.
    Window w;
    for (const QString &button :
         {QStringLiteral("Eraser End"), QStringLiteral("First Side Button"), QStringLiteral("Second Side Button"), QStringLiteral("Press and Hold")}) {
        QVERIFY2(penButtonAction(w.window, button, QStringLiteral("Ellipse")), qPrintable(button));
        QVERIFY2(!penButtonAction(w.window, button, QStringLiteral("Polygon")), qPrintable(button));
    }
}

void TestPenButtons::penButtonsListTheShapesInASubmenu()
{
    // As in the Tools menu: each button's list has the shapes in a Shapes submenu after the
    // highlighter, the polygon left out.
    Window w;
    auto penButtons = w.window.findChild<QMenu *>(QStringLiteral("penButtonsMenu"));
    QVERIFY(penButtons);
    int buttons = 0;
    for (QAction *entry : penButtons->actions()) {
        QVERIFY(entry->menu());
        ++buttons;
        QStringList texts;
        QMenu *shapes = nullptr;
        for (QAction *action : entry->menu()->actions()) {
            texts.append(action->text());
            if (action->menu()) {
                shapes = action->menu();
            }
        }
        QVERIFY2(shapes, qPrintable(entry->text()));
        QCOMPARE(texts.indexOf(QStringLiteral("Shapes")), texts.indexOf(QStringLiteral("Highlighter")) + 1);
        QVERIFY(!texts.contains(QStringLiteral("Line")));
        QStringList inShapes;
        for (QAction *action : shapes->actions()) {
            inShapes.append(action->text());
        }
        // The fill is not the button's: it is chosen for every shape in Tools › Shapes.
        QCOMPARE(inShapes, QStringList({"Line", "Arrow", "Double Arrow", "Rectangle", "Square", "Ellipse", "Circle", "Triangle", "Right Triangle", "Axes"}));
    }
    QCOMPARE(buttons, 4);
}

void TestPenButtons::polygonShowsWhileALentPenDraws()
{
    // A pen lent by a button draws while the polygon's corners wait: the polygon still shows where
    // the canvas repaints around the pen.
    Window w;
    w.canvas->setCurrentTool(Tool::POLYGON);
    for (const QPointF &corner : {QPointF(100, 300), QPointF(300, 300)}) {
        w.tablet(QEvent::TabletPress, corner, 1.0);
        w.tablet(QEvent::TabletRelease, corner, 0.0);
    }
    w.canvas->setButtonAction(PenButtons::Button::Second, {PenButtons::Action::Kind::LendTool, Tool::PEN});
    const auto pen = QPointingDevice::PointerType::Pen;
    const auto side = Qt::MiddleButton;
    w.tablet(QEvent::TabletPress, {150, 280}, 0.0, pen, side); // the button, in the air
    w.tablet(QEvent::TabletPress, {150, 280}, 1.0, pen, Qt::LeftButton, side);
    w.tablet(QEvent::TabletMove, {250, 320}, 1.0, pen, Qt::LeftButton, side); // across the polygon's edge
    QCOMPARE(w.canvas->currentState(), Widget::State::DRAWING);
    const CanvasPicture image = pictureOfAll(*w.canvas);
    w.tablet(QEvent::TabletRelease, {250, 320}, 0.0, pen, side, Qt::LeftButton);
    w.tablet(QEvent::TabletRelease, {250, 320}, 0.0, pen, Qt::NoButton, side);
    const qreal scale = image.devicePixelRatio();
    const QColor page = w.canvas->editor().document().pages.at(0).backgroundColor();
    QVERIFY(image.pixelColor((QPointF(120, 300) * scale).toPoint()) != page); // the edge, away from the pen's line
}

void TestPenButtons::penButtonsMenuSetsAndKeepsTheMapping()
{
    // A choice is kept as soon as it is made, and is every window's.
    using PenButtons::Action;
    using PenButtons::Button;
    Window w;
    Window other;
    const auto handBack = qScopeGuard([&] {
        AppSettings settings;
        PenButtons::save(settings, Button::Second, PenButtons::defaultAction(Button::Second));
    });
    QAction *undo = penButtonAction(w.window, QStringLiteral("Second Side Button"), QStringLiteral("Undo"));
    QVERIFY(undo);

    undo->trigger();

    QCOMPARE(w.canvas->buttonAction(Button::Second), Action{Action::Kind::Undo});
    QCOMPARE(other.canvas->buttonAction(Button::Second), Action{Action::Kind::Undo});
    QCOMPARE(penButtonChoice(other.window, QStringLiteral("Second Side Button")), QStringLiteral("Undo"));
    QCOMPARE(PenButtons::load(AppSettings(), Button::Second), Action{Action::Kind::Undo});
    Window later;
    QCOMPARE(later.canvas->buttonAction(Button::Second), Action{Action::Kind::Undo});
}

void TestPenButtons::mouseIsIgnoredWhileThePenIsNear()
{
    // While the pen hovers near the screen, mouse events (which a hand on a touch screen can
    // cause) draw nothing. Once it leaves, the mouse draws again.
    Window w;
    Window::proximity(true);
    const auto penAway = qScopeGuard([] {
        Window::proximity(false); // also if the test fails while the pen is near
    });
    w.mouseStroke({{100, 100}, {200, 100}});
    QVERIFY(w.elements().empty());

    Window::proximity(false);
    w.mouseStroke({{100, 100}, {200, 100}});
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestPenButtons::mouseIsIgnoredWhileThePenIsDown()
{
    // Mouse events that arrive while the pen is down add nothing to its stroke.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 100}, 1.0);
    w.tablet(QEvent::TabletMove, {150, 100}, 1.0);
    w.mouse(QEvent::MouseMove, {400, 400});
    w.tablet(QEvent::TabletMove, {200, 100}, 1.0);
    w.tablet(QEvent::TabletRelease, {200, 100}, 0.0);

    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke);
    for (const QPointF &point : stroke->points) {
        QCOMPARE(point.y(), 100.0);
    }
}

void TestPenButtons::mouseDrawsAfterThePenIsLifted()
{
    // Once the pen is lifted, the very next mouse stroke draws: QInk accepts the pen's events, so
    // no mouse release follows the pen's release. The pen hovering (moving without touching)
    // doesn't hold the mouse back either.
    Window w;
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    w.mouseStroke({{100, 200}, {200, 200}});
    QCOMPARE(w.elements().size(), size_t(2));

    w.tablet(QEvent::TabletMove, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::NoButton);
    w.mouseStroke({{100, 300}, {200, 300}});
    QCOMPARE(w.elements().size(), size_t(3));
}

void TestPenButtons::temporaryToolsShowAndGiveTheToolBack_data()
{
    QTest::addColumn<Tool>("chosen");
    QTest::addColumn<QPointingDevice::PointerType>("end");
    QTest::addColumn<Qt::MouseButton>("button");
    QTest::addColumn<int>("mapped"); // the button whose mapping is set to lend the tool, or -1: default
    QTest::addColumn<Tool>("temporary");
    QTest::addColumn<QString>("name");
    QTest::addColumn<Qt::CursorShape>("cursor");

    const auto pen = QPointingDevice::PointerType::Pen;
    const auto eraser = QPointingDevice::PointerType::Eraser;
    const auto bitmap = Qt::BitmapCursor; // the eraser's image
    const QString eraserName = QStringLiteral("Eraser");
    const QString hand = QStringLiteral("Hand");
    const int byDefault = -1;
    QTest::newRow("eraser end, pen") << Tool::PEN << eraser << Qt::LeftButton << byDefault << Tool::ERASER << eraserName << bitmap;
    QTest::newRow("eraser end, text") << Tool::TEXT << eraser << Qt::LeftButton << byDefault << Tool::ERASER << eraserName << bitmap;
    QTest::newRow("eraser end, select") << Tool::SELECT << eraser << Qt::LeftButton << byDefault << Tool::ERASER << eraserName << bitmap;
    QTest::newRow("eraser end, stroke eraser") << Tool::STROKE_ERASER << eraser << Qt::LeftButton << byDefault << Tool::ERASER << eraserName << bitmap;
    QTest::newRow("middle button, pen") << Tool::PEN << pen << Qt::MiddleButton << byDefault << Tool::HAND << hand << Qt::OpenHandCursor;
    QTest::newRow("middle button, text") << Tool::TEXT << pen << Qt::MiddleButton << byDefault << Tool::HAND << hand << Qt::OpenHandCursor;
    QTest::newRow("middle button, rectangular select") << Tool::RECT_SELECT << pen << Qt::MiddleButton << byDefault << Tool::HAND << hand << Qt::OpenHandCursor;
    QTest::newRow("eraser end mapped to select") << Tool::PEN << eraser << Qt::LeftButton << static_cast<int>(PenButtons::Button::EraserEnd) << Tool::SELECT
                                                 << QStringLiteral("Select") << Qt::CrossCursor;
    QTest::newRow("second button mapped to rectangular select") << Tool::PEN << pen << Qt::MiddleButton << static_cast<int>(PenButtons::Button::Second)
                                                                << Tool::RECT_SELECT << QStringLiteral("Rectangular Select") << Qt::CrossCursor;
    QTest::newRow("first button mapped to eraser") << Tool::PEN << pen << Qt::RightButton << static_cast<int>(PenButtons::Button::First) << Tool::ERASER
                                                   << eraserName << bitmap;
}

void TestPenButtons::temporaryToolsShowAndGiveTheToolBack()
{
    // The eraser end and the pen's buttons lend a tool for as long as they are down (by default the
    // eraser end the eraser and the middle button the hand): the toolbar and the cursor show it, and
    // lifting gives back the tool chosen before, whichever it is.
    QFETCH(Tool, chosen);
    QFETCH(QPointingDevice::PointerType, end);
    QFETCH(Qt::MouseButton, button);
    QFETCH(int, mapped);
    QFETCH(Tool, temporary);
    QFETCH(QString, name);
    QFETCH(Qt::CursorShape, cursor);

    Window w;
    if (mapped >= 0) {
        w.canvas->setButtonAction(static_cast<PenButtons::Button>(mapped), {PenButtons::Action::Kind::LendTool, temporary});
    }
    w.canvas->setCurrentTool(chosen);
    w.window.updateGUI();
    const QString chosenName = w.checkedTool();
    const Qt::CursorShape chosenCursor = w.canvas->cursor().shape();
    QVERIFY(!chosenName.isEmpty());

    w.tablet(QEvent::TabletPress, {300, 300}, 1.0, end, button);
    QCOMPARE(w.canvas->currentTool(), temporary);
    QCOMPARE(w.checkedTool(), name);
    QCOMPARE(w.canvas->cursor().shape(), cursor);
    w.tablet(QEvent::TabletMove, {300, 320}, 1.0, end, button);
    w.tablet(QEvent::TabletRelease, {300, 320}, 0.0, end, button);

    QCOMPARE(w.canvas->currentTool(), chosen);
    QCOMPARE(w.checkedTool(), chosenName);
    QCOMPARE(w.canvas->cursor().shape(), chosenCursor);
    QVERIFY(w.elements().empty());
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(!edit || !edit->isVisible()); // the text tool did not start text
}

void TestPenButtons::temporaryEraserShowsOnTheEraserButton()
{
    // The eraser button shows the eraser or the stroke eraser, whichever was chosen last. While the
    // eraser end is down it shows the eraser, and afterwards the one it showed before.
    Window w;
    QAction *eraser = w.action(QStringLiteral("Eraser"));
    QAction *strokeEraser = w.action(QStringLiteral("Stroke Eraser"));
    QToolButton *button = w.menuButton(eraser);
    QVERIFY(eraser && strokeEraser && button);
    strokeEraser->trigger();
    w.action(QStringLiteral("Pen"))->trigger();
    QCOMPARE(button->defaultAction(), strokeEraser);

    const auto end = QPointingDevice::PointerType::Eraser;
    w.tablet(QEvent::TabletPress, {300, 300}, 1.0, end);
    QCOMPARE(button->defaultAction(), eraser);
    QVERIFY(eraser->isChecked());
    w.tablet(QEvent::TabletRelease, {300, 300}, 0.0, end);

    QCOMPARE(button->defaultAction(), strokeEraser);
    QVERIFY(!strokeEraser->isChecked());
    QCOMPARE(w.checkedTool(), QStringLiteral("Pen"));
}

void TestPenButtons::panningKeepsTheSelection_data()
{
    QTest::addColumn<Tool>("chosen");
    QTest::addColumn<Qt::MouseButton>("button");

    QTest::newRow("middle button, select") << Tool::SELECT << Qt::MiddleButton;
    QTest::newRow("middle button, pen") << Tool::PEN << Qt::MiddleButton;
    QTest::newRow("hand tool") << Tool::HAND << Qt::LeftButton;
}

void TestPenButtons::panningKeepsTheSelection()
{
    // Dragging the view, with the hand tool or the pen's middle button, leaves the selection as it
    // is, also where the drag starts away from it.
    QFETCH(Tool, chosen);
    QFETCH(Qt::MouseButton, button);

    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->setCurrentTool(chosen);
    w.canvas->selectAll();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));

    w.tablet(QEvent::TabletPress, {400, 500}, 1.0, QPointingDevice::PointerType::Pen, button);
    w.tablet(QEvent::TabletMove, {400, 480}, 1.0, QPointingDevice::PointerType::Pen, button);
    w.tablet(QEvent::TabletRelease, {400, 480}, 0.0, QPointingDevice::PointerType::Pen, button);

    QCOMPARE(w.canvas->currentTool(), chosen);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
    QVERIFY(w.elements().empty());
}

void TestPenButtons::otherButtonsDuringAStrokeChangeNothing()
{
    // A right click while the mouse draws opens no quick menu and does not end the stroke, which
    // goes on until the button that started it is released.
    Window w;
    QSignalSpy quickMenu(w.canvas, &Widget::quickmenu);
    w.mouse(QEvent::MouseButtonPress, {100, 100});
    w.mouse(QEvent::MouseMove, {150, 100});
    QMouseEvent rightPress(QEvent::MouseButtonPress,
                           onWidget(*w.canvas, {150, 100}),
                           w.canvas->toGlobal(QPointF(150, 100)),
                           Qt::RightButton,
                           Qt::LeftButton | Qt::RightButton,
                           Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &rightPress);
    QMouseEvent rightRelease(QEvent::MouseButtonRelease,
                             onWidget(*w.canvas, {150, 100}),
                             w.canvas->toGlobal(QPointF(150, 100)),
                             Qt::RightButton,
                             Qt::LeftButton,
                             Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &rightRelease);
    w.mouse(QEvent::MouseMove, {200, 100});
    w.mouse(QEvent::MouseButtonRelease, {200, 100});

    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.last(), QPointF(200, 100));
}

void TestPenButtons::choosingAToolFinishesTheText()
{
    // Choosing another tool while writing text finishes the text, as touching elsewhere does, and
    // chooses the tool.
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    w.tablet(QEvent::TabletPress, {100, 100}, 1.0);
    w.tablet(QEvent::TabletRelease, {100, 100}, 0.0);
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello"));

    w.action(QStringLiteral("Pen"))->trigger();
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    QCOMPARE(w.checkedTool(), QStringLiteral("Pen"));
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
    QVERIFY(!edit->isVisible());
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(w.elements().at(0).get())->m_text, QStringLiteral("Hello"));
}

void TestPenButtons::choosingAToolEndsAStrokeWhoseReleaseWasLost()
{
    // Qt on Wayland drops tablet events it has no window for ("Can't send tablet event with no
    // proximity surface"), so the pen's release may never come. Choosing a tool then still
    // chooses it, ending the stroke where the pen was last seen and keeping it.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 100}, 1.0);
    w.tablet(QEvent::TabletMove, {150, 120}, 1.0);
    w.tablet(QEvent::TabletMove, {200, 100}, 1.0);

    w.action(QStringLiteral("Line"))->trigger();
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    QCOMPARE(w.checkedTool(), QStringLiteral("Line"));
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.last(), QPointF(200, 100));

    // The next stroke is the chosen tool's: a straight line of its own.
    w.tabletStroke({{100, 300}, {150, 330}, {200, 300}}, {1.0, 1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(2));
    QCOMPARE(w.stroke(1)->points.size(), 2);
}

void TestPenButtons::pressAfterALostReleaseStartsANewStroke()
{
    // The pen going down again while a stroke is under way means its release was lost: that
    // stroke ends where the pen was last seen, and a new one starts, with no line between them.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 100}, 1.0);
    w.tablet(QEvent::TabletMove, {200, 100}, 1.0);
    w.tabletStroke({{100, 300}, {200, 300}}, {1.0, 1.0});

    QCOMPARE(w.elements().size(), size_t(2));
    QCOMPARE(w.stroke(0)->points.last(), QPointF(200, 100));
    QCOMPARE(w.stroke(1)->points.first(), QPointF(100, 300));
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
}

void TestPenButtons::gesturesTellWhatHappensInOrder_data()
{
    QTest::addColumn<QString>("gesture");
    QTest::addColumn<QString>("told");
    QTest::newRow("stroke") << "stroke" << "drawing pen down, idle pen up, settled pen up";
    QTest::newRow("hold lends the eraser") << "hold lends"
                                           << "drawing pen down, idle pen up, settled pen up, tool eraser up, finished eraser up, tool pen up, settled pen up";
    QTest::newRow("hold opens the quick menu") << "hold menu" << "drawing pen down, idle pen up, settled pen up, menu pen up";
    QTest::newRow("hold undoes") << "hold undo" << "drawing pen down, idle pen up, settled pen up";
    QTest::newRow("lost release") << "lost release" << "drawing pen down, idle pen up, settled pen up, drawing pen down, idle pen up, settled pen up";
    QTest::newRow("pen leaves while a button lends") << "pen leaves"
                                                     << "tool line up, tool line up, shaping line down, idle line up, tool pen up, settled pen up";
    QTest::newRow("pen leaves with a button held in the air") << "button leaves" << "tool line up, tool pen up";
    QTest::newRow("zoom in mid-stroke") << "zoom" << "drawing pen down, zoom pen down, settled pen down, idle pen up, settled pen up";
    QTest::newRow("tool chosen in mid-stroke") << "tool" << "drawing pen down, idle pen up, settled pen up, tool line up";
}

void TestPenButtons::gesturesTellWhatHappensInOrder()
{
    // What the canvas tells during a gesture, in order, and what others see of it as they are told:
    // the tool in use, and whether the gesture is still under way.
    QFETCH(QString, gesture);
    QFETCH(QString, told);
    Window w;
    w.tabletStroke({{100, 500}, {200, 500}}, {1.0, 1.0}); // for undo
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });
    QStringList seen;
    const auto note = [&w, &seen](const QString &what) {
        const Tool tool = w.canvas->currentTool();
        const QString name = tool == Tool::PEN ? QStringLiteral("pen") : tool == Tool::ERASER ? QStringLiteral("eraser") : QStringLiteral("line");
        seen << what + QLatin1Char(' ') + name + (w.canvas->penGestureUnderway() ? QStringLiteral(" down") : QStringLiteral(" up"));
    };
    const QObject listening; // gone before what it notes: a failed check ends the gesture after
    connect(w.canvas, &Widget::toolChanged, &listening, [&note] {
        note(QStringLiteral("tool"));
    });
    connect(w.canvas, &Widget::stateChanged, &listening, [&note, &w] {
        const Widget::State state = w.canvas->currentState();
        note(state == Widget::State::IDLE ? QStringLiteral("idle") : state == Widget::State::DRAWING ? QStringLiteral("drawing") : QStringLiteral("shaping"));
    });
    connect(w.canvas, &Widget::settled, &listening, [&note] {
        note(QStringLiteral("settled"));
    });
    connect(w.canvas, &Widget::gestureFinished, &listening, [&note] {
        note(QStringLiteral("finished"));
    });
    connect(w.canvas, &Widget::quickmenu, &listening, [&note] {
        note(QStringLiteral("menu"));
    });
    connect(w.canvas, &Widget::zoomChanged, &listening, [&note] {
        note(QStringLiteral("zoom"));
    });

    using Kind = PenButtons::Action::Kind;
    const auto pen = QPointingDevice::PointerType::Pen;
    const auto side = Qt::MiddleButton;
    w.canvas->setButtonAction(PenButtons::Button::Second, {Kind::LendTool, Tool::LINE});
    if (gesture.startsWith(QLatin1String("hold"))) {
        w.canvas->setButtonAction(PenButtons::Button::PressAndHold,
                                  {gesture == QLatin1String("hold lends")      ? Kind::LendTool
                                       : gesture == QLatin1String("hold menu") ? Kind::QuickMenu
                                                                               : Kind::Undo,
                                   Tool::ERASER});
    }
    if (gesture == QLatin1String("pen leaves") || gesture == QLatin1String("button leaves")) {
        Window::proximity(true);
        w.tablet(QEvent::TabletPress, {300, 300}, 0.0, pen, side);
        if (gesture == QLatin1String("pen leaves")) {
            w.tablet(QEvent::TabletPress, {100, 100}, 1.0, pen, Qt::LeftButton, side);
            w.tablet(QEvent::TabletMove, {200, 100}, 1.0, pen, Qt::LeftButton, side);
        }
        Window::proximity(false);
        QCOMPARE(seen.join(QStringLiteral(", ")), told);
        return;
    }
    w.tablet(QEvent::TabletPress, {100, 100}, 1.0);
    if (gesture.startsWith(QLatin1String("hold"))) {
        QVERIFY(holdTimeOver(w.canvas));
    } else {
        w.tablet(QEvent::TabletMove, {200, 100}, 1.0);
        if (gesture == QLatin1String("lost release")) {
            w.tablet(QEvent::TabletPress, {100, 300}, 1.0);
        } else if (gesture == QLatin1String("zoom")) {
            w.canvas->zoomTo(2.0);
        } else if (gesture == QLatin1String("tool")) {
            w.canvas->setCurrentTool(Tool::LINE);
        }
    }
    w.tablet(QEvent::TabletRelease, {200, 100}, 0.0);
    QCOMPARE(seen.join(QStringLiteral(", ")), told);
    if (gesture == QLatin1String("hold undo")) {
        QVERIFY(w.elements().empty()); // the stroke from before
    }
    if (auto menu = w.window.findChild<QuickMenu *>()) {
        menu->close();
    }
}

QTEST_MAIN(TestPenButtons)

#include "tst_penbuttons.moc"
