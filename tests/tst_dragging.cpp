// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the pen, the mouse and fingers in the side panel's lists: taps, holds, their menus, and
// pages and saved items dragged; and for selections dragged on the canvas and onto the panel.

#include "answermodals.h"
#include "app/appsettings.h"
#include "app/canvas/widget.h"
#include "app/panels/dragpicture.h"
#include "app/panels/listgesture.h"
#include "app/panels/pagelist.h"
#include "app/panels/panellist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/model/stroke.h"
#include "dragevents.h"
#include "inputwindow.h"
#include "testaccess.h"

#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QMenu>
#include <QPointingDevice>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>

#include <algorithm>
#include <functional>
#include <optional>

using QInkDoc::Stroke;
using Tool = Widget::Tool;

class TestDragging : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void listGesturePenTapsAndDragsAtOnce();
    void listGestureMouseDragsAtOnce();
    void listGestureFingerScrollsWhenQuick();
    void listGestureFingerTapsWhenQuick();
    void listGestureFingerDragsAfterHold();
    void listGestureFingerHoldWithoutMoveIsMenu();
    void listGestureCancelDoesNothing();
    void panelListReadsPenMouseAndFinger();
    void panelListReadsAMouseCalledATouchpad();
    void panelListIgnoresAFingersMouseEvents();
    void penDragsAPageToANewPlace();
    void pageHeldWhileThePagesChangeIsLetGo();
    void mouseDragsAPage();
    void quickFingerScrollsTheList();
    void heldFingerDragsAPage();
    void fingerDoesNothingWhileThePenIsNear();
    void heldFingerOpensThePageMenu();
    void penSideButtonOpensThePageMenu();
    void rightClickOpensThePageMenu();
    void eraserEndDoesNothingInTheList();
    void savedListMenuByButtonsNotByEraser();
    void palmDoesNotEndAPenDrag();
    void lostPenReleaseEndsTheDrag();
    void releaseWithoutAButtonDrops();
    void penLeavingCancelsTheDrag();
    void penComingNearEndsAFingerHold();
    void heldPageIsFramed();
    void pageDroppedOutsideTheListStays();
    void pageHeldAtTheEdgeKeepsScrolling();
    void penDragsASavedItemOntoThePage();
    void heldFingerDragsASavedItem();
    void savedItemsPictureFollowsThePen();
    void savedItemsPictureFitsTheWindow();
    void savedItemDroppedOutsideTheViewDoesNothing();
    void savedItemDroppedOnTheDeskLandsOnTheNearestPage();
    void selectionDraggedOntoSavedIsKept();
    void selectionDraggedOverTheSavedTabSwitches();
    void selectionDraggedOutAndBackMoves();
    void selectionDraggedOntoSavedInANarrowWindow();
    void selectionOverThePanelLeavesAScrolledPage();
    void selectionTouchingThePanelGoesToIt();
    void selectionTouchingThePanelAndBackMoves();
    void selectionNearTheViewsEdgeMovesWithThePanelClosed();
    void selectionStartingAtThePanelMoves();
    void selectionTouchingThePanelOnPagesMoves();
    void selectionDraggedOutWithTheDockClosedGoesBack();
    void selectionDroppedOnTheSavedTabIsKept();
    void selectionDraggedOutAgainShowsItsPicture();
    void selectionsPictureFitsTheWindow();
    void sweepingOverTheSavedTabDoesNotSwitch();
    void selectionDraggedOutGoesBackExactly();
    void dragOfASelectionIsShownThenDone_data();
    void dragOfASelectionIsShownThenDone();
    void selectionLetGoKeepsNoPicture();
    void pageMenuActsOnThatPage();
    void pageGoneMeanwhileIsLeftAlone();
    void panelListIgnoresEraserAndFingersNearThePen();
    void shortcutDuringAGestureKeepsTheInk_data();
    void shortcutDuringAGestureKeepsTheInk();
    void imageDroppedDuringAGestureIsShown();
    void deleteDuringADragDeletesTheSelection();
    void selectToolPressLetsGoAShownSelection();
    void writingOnAnotherPageLeavesTheSelection();
    void selectionReachingOverTheNextPageMovesFromThere();
    void selectionLetGoOutsideItsPageComesBack_data();
    void selectionLetGoOutsideItsPageComesBack();
    void everyElementLetGoMeetsItsPage();
    void resizedOrRotatedSelectionMeetsItsPage();
    void pastedOutsideItsPageComesBack();
    void imageDroppedOutsideItsPageComesBack();
    void zoomDuringADragKeepsItsStart_data();
    void zoomDuringADragKeepsItsStart();
};

void TestDragging::initTestCase()
{
    prepareAppTests();
}

void TestDragging::init()
{
    settingsOfANewUser();
}

// The side panel's lists: ListGesture alone, then PanelList with real events.

namespace
{

using Source = ListGesture::Source;

// Every signal of a gesture, in order, as "tapped 10,10".
struct GestureLog {
    QStringList events;

    explicit GestureLog(ListGesture &gesture)
    {
        auto log = [this](const char *name) {
            return [this, name](QPointF pos) {
                events << QStringLiteral("%1 %2,%3").arg(QLatin1StringView(name)).arg(pos.x()).arg(pos.y());
            };
        };
        QObject::connect(&gesture, &ListGesture::tapped, log("tapped"));
        QObject::connect(&gesture, &ListGesture::menuRequested, log("menu"));
        QObject::connect(&gesture, &ListGesture::dragStarted, log("dragStarted"));
        QObject::connect(&gesture, &ListGesture::dragMoved, log("dragMoved"));
        QObject::connect(&gesture, &ListGesture::dropped, log("dropped"));
        QObject::connect(&gesture, &ListGesture::scrolled, log("scrolled"));
    }
};

}

void TestDragging::listGesturePenTapsAndDragsAtOnce()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Pen, {10, 10});
    gesture.move({12, 12}); // within the slop: still a tap
    gesture.release({12, 12});
    QCOMPARE(log.events, QStringList({"tapped 12,12"}));

    log.events.clear();
    gesture.press(Source::Pen, {10, 10});
    gesture.move({30, 10});
    gesture.move({40, 10});
    gesture.release({40, 10});
    QCOMPARE(log.events, QStringList({"dragStarted 10,10", "dragMoved 30,10", "dragMoved 40,10", "dropped 40,10"}));
}

void TestDragging::listGestureMouseDragsAtOnce()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Mouse, {10, 10});
    gesture.move({10, 30});
    gesture.release({10, 30});
    QCOMPARE(log.events, QStringList({"dragStarted 10,10", "dragMoved 10,30", "dropped 10,30"}));
}

void TestDragging::listGestureFingerScrollsWhenQuick()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    gesture.move({10, 40});
    gesture.move({10, 50});
    gesture.release({10, 50});
    QCOMPARE(log.events, QStringList({"scrolled 0,30", "scrolled 0,10"}));
    // A scroll does not turn into a drag when the finger then rests.
    log.events.clear();
    gesture.press(Source::Finger, {10, 10});
    gesture.move({10, 40});
    QVERIFY(holdTimeOver(gesture));
    gesture.move({10, 60});
    gesture.release({10, 60});
    QCOMPARE(log.events, QStringList({"scrolled 0,30", "scrolled 0,20"}));
}

void TestDragging::listGestureFingerTapsWhenQuick()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    gesture.release({13, 10});
    QCOMPARE(log.events, QStringList({"tapped 13,10"}));
}

void TestDragging::listGestureFingerDragsAfterHold()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    QVERIFY(holdTimeOver(gesture));
    gesture.move({12, 10}); // within the slop
    gesture.move({40, 10});
    gesture.release({40, 10});
    QCOMPARE(log.events, QStringList({"dragStarted 10,10", "dragMoved 40,10", "dropped 40,10"}));
}

void TestDragging::listGestureFingerHoldWithoutMoveIsMenu()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    QVERIFY(holdTimeOver(gesture));
    gesture.release({14, 10});
    QCOMPARE(log.events, QStringList({"menu 14,10"}));
}

void TestDragging::listGestureCancelDoesNothing()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    QVERIFY(holdTimeOver(gesture));
    gesture.cancel();
    gesture.move({40, 10});
    gesture.release({40, 10});
    gesture.press(Source::Pen, {10, 10});
    gesture.move({40, 10});
    gesture.cancel(); // a drag under way just stops
    gesture.release({40, 10});
    QCOMPARE(log.events, QStringList({"dragStarted 10,10", "dragMoved 40,10"}));
}

namespace
{

// A PanelList that notes what it is asked, in its own coordinates.
class TestList : public PanelList
{
public:
    QStringList events;

    TestList()
    {
        resize(300, 300);
        auto log = [this](const char *name) {
            return [this, name](QPointF globalPos) {
                const QPointF pos = mapFromGlobal(globalPos);
                events << QStringLiteral("%1 %2,%3").arg(QLatin1StringView(name)).arg(qRound(pos.x())).arg(qRound(pos.y()));
            };
        };
        connect(&gesture(), &ListGesture::tapped, this, log("tapped"));
        connect(&gesture(), &ListGesture::menuRequested, this, log("menu"));
        connect(&gesture(), &ListGesture::dragStarted, this, log("dragStarted"));
        connect(&gesture(), &ListGesture::dropped, this, log("dropped"));
    }

protected:
    void menuAt(QPointF globalPos) override
    {
        const QPointF pos = mapFromGlobal(globalPos);
        events << QStringLiteral("menuAt %1,%2").arg(qRound(pos.x())).arg(qRound(pos.y()));
    }
};

void sendTablet(QWidget *widget,
                QEvent::Type type,
                QPointF pos,
                QPointingDevice::PointerType end = QPointingDevice::PointerType::Pen,
                Qt::MouseButton button = Qt::LeftButton)
{
    const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(button);
    const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : button;
    QTabletEvent event(type, stylus(end), pos, widget->mapToGlobal(pos), 0.5, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
    QApplication::sendEvent(widget, &event);
}

void sendMouse(QWidget *widget,
               QEvent::Type type,
               QPointF pos,
               Qt::MouseButton button = Qt::LeftButton,
               const QPointingDevice *device = QPointingDevice::primaryPointingDevice())
{
    const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : button;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(button);
    QMouseEvent event(type, pos, widget->mapToGlobal(pos), changed, buttons, Qt::NoModifier, device);
    QApplication::sendEvent(widget, &event);
}

// One finger, at a position in the widget.
void sendFinger(QWidget *widget, QPointingDevice *screen, QEvent::Type type, QPointF pos)
{
    const QEventPoint::State state = type == QEvent::TouchBegin ? QEventPoint::State::Pressed
        : type == QEvent::TouchEnd                              ? QEventPoint::State::Released
                                                                : QEventPoint::State::Updated;
    const QPointF global = widget->mapToGlobal(pos);
    QTouchEvent event(type, screen, Qt::NoModifier, {QEventPoint(0, state, global, global)});
    QApplication::sendEvent(widget, &event);
}

}

void TestDragging::panelListReadsPenMouseAndFinger()
{
    TestList list;
    list.show();
    QVERIFY(QTest::qWaitForWindowExposed(&list));
    QPointingDevice *screen = QTest::createTouchDevice();

    sendTablet(&list, QEvent::TabletPress, {50, 50});
    sendTablet(&list, QEvent::TabletRelease, {50, 50});
    sendMouse(&list, QEvent::MouseButtonPress, {60, 60});
    sendMouse(&list, QEvent::MouseMove, {60, 100});
    sendMouse(&list, QEvent::MouseButtonRelease, {60, 100});
    sendFinger(&list, screen, QEvent::TouchBegin, {70, 70});
    sendFinger(&list, screen, QEvent::TouchEnd, {70, 70});
    sendMouse(&list, QEvent::MouseButtonPress, {80, 80}, Qt::RightButton);
    sendMouse(&list, QEvent::MouseButtonRelease, {80, 80}, Qt::RightButton);
    sendTablet(&list, QEvent::TabletPress, {90, 90}, QPointingDevice::PointerType::Pen, Qt::RightButton);
    sendTablet(&list, QEvent::TabletRelease, {90, 90}, QPointingDevice::PointerType::Pen, Qt::RightButton);
    QCOMPARE(list.events, QStringList({"tapped 50,50", "dragStarted 60,60", "dropped 60,100", "tapped 70,70", "menuAt 80,80", "menuAt 90,90"}));
}

// On Wayland, Qt gives the events of every mouse a touchpad as their device, where the compositor
// knows touchpad gestures.
void TestDragging::panelListReadsAMouseCalledATouchpad()
{
    TestList list;
    list.show();
    QVERIFY(QTest::qWaitForWindowExposed(&list));
    const QPointingDevice touchpad(QStringLiteral("touchpad"),
                                   0,
                                   QInputDevice::DeviceType::TouchPad,
                                   QPointingDevice::PointerType::Finger,
                                   QInputDevice::Capability::Position,
                                   10,
                                   0);

    sendMouse(&list, QEvent::MouseButtonPress, {50, 50}, Qt::LeftButton, &touchpad);
    sendMouse(&list, QEvent::MouseButtonRelease, {50, 50}, Qt::LeftButton, &touchpad);
    sendMouse(&list, QEvent::MouseButtonPress, {60, 60}, Qt::LeftButton, &touchpad);
    sendMouse(&list, QEvent::MouseMove, {60, 100}, Qt::LeftButton, &touchpad);
    sendMouse(&list, QEvent::MouseButtonRelease, {60, 100}, Qt::LeftButton, &touchpad);
    sendMouse(&list, QEvent::MouseButtonPress, {80, 80}, Qt::RightButton, &touchpad);
    sendMouse(&list, QEvent::MouseButtonRelease, {80, 80}, Qt::RightButton, &touchpad);
    QCOMPARE(list.events, QStringList({"tapped 50,50", "dragStarted 60,60", "dropped 60,100", "menuAt 80,80"}));
}

void TestDragging::panelListIgnoresAFingersMouseEvents()
{
    TestList list;
    list.show();
    QVERIFY(QTest::qWaitForWindowExposed(&list));
    const QPointingDevice *screen = QTest::createTouchDevice();

    sendMouse(&list, QEvent::MouseButtonPress, {60, 60}, Qt::LeftButton, screen);
    sendMouse(&list, QEvent::MouseMove, {60, 100}, Qt::LeftButton, screen);
    sendMouse(&list, QEvent::MouseButtonRelease, {60, 100}, Qt::LeftButton, screen);
    QCOMPARE(list.events, QStringList());
}

void TestDragging::panelListIgnoresEraserAndFingersNearThePen()
{
    TestList list;
    list.show();
    QVERIFY(QTest::qWaitForWindowExposed(&list));
    QPointingDevice *screen = QTest::createTouchDevice();
    auto farAgain = qScopeGuard([] {
        Window::proximity(false);
    });

    sendTablet(&list, QEvent::TabletPress, {50, 50}, QPointingDevice::PointerType::Eraser);
    sendTablet(&list, QEvent::TabletMove, {50, 120}, QPointingDevice::PointerType::Eraser);
    sendTablet(&list, QEvent::TabletRelease, {50, 120}, QPointingDevice::PointerType::Eraser);
    sendTablet(&list, QEvent::TabletPress, {50, 50}, QPointingDevice::PointerType::Eraser, Qt::RightButton);
    sendTablet(&list, QEvent::TabletRelease, {50, 50}, QPointingDevice::PointerType::Eraser, Qt::RightButton);

    Window::proximity(true);
    sendFinger(&list, screen, QEvent::TouchBegin, {70, 70});
    sendFinger(&list, screen, QEvent::TouchEnd, {70, 70});
    Window::proximity(false);

    // The pen comes near while a finger is held: the finger does nothing more.
    sendFinger(&list, screen, QEvent::TouchBegin, {70, 70});
    QVERIFY(holdTimeOver(&list));
    Window::proximity(true);
    sendFinger(&list, screen, QEvent::TouchUpdate, {70, 150});
    sendFinger(&list, screen, QEvent::TouchEnd, {70, 150});
    QCOMPARE(list.events, QStringList());
}

namespace
{

// A main window with its Pages list open on pages told apart by their widths (101, 102, …), 60 high
// so that a few fit in the list.
struct PagesWindow {
    MainWindow window;
    Widget *canvas;
    PageList *list;

    explicit PagesWindow(int count)
        : canvas(window.findChild<Widget *>())
        , list(window.findChild<PageList *>())
    {
        QInkDoc::Document document;
        document.pages.clear();
        for (int i = 0; i < count; ++i) {
            QInkDoc::Page page;
            page.setWidth(101 + i);
            page.setHeight(60);
            document.pages.push_back(page);
        }
        canvas->setDocument(document);
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *panel = window.findChild<SidePanel *>();
        panel->show();
        panel->tabs()->setCurrentIndex(0); // whatever tab the last window left open
        QTRY_VERIFY(list->isVisible());
        // The first page in view: the list shows the top, where the tests drop pages.
        canvas->scrollDocumentToPageNum(0);
        QTRY_COMPARE(list->currentPage(), size_t(0));
    }

    QList<int> order() const
    {
        QList<int> widths;
        for (const QInkDoc::Page &page : canvas->editor().document().pages) {
            widths.append(qRound(page.width()) - 101);
        }
        return widths;
    }

    QPointF centre(size_t pageNum) const
    {
        return list->thumbnailRect(pageNum).center();
    }

    // A point in the gap before the page (or after the last one).
    QPointF gap(size_t gapNum) const
    {
        if (gapNum == 0) {
            return list->thumbnailRect(0).topLeft() + QPointF(20, -PageList::Margin / 2.0);
        }
        return list->thumbnailRect(gapNum - 1).bottomLeft() + QPointF(20, 4);
    }

    // The menu the list opened, if any.
    QMenu *menu() const
    {
        for (QMenu *menu : window.findChildren<QMenu *>()) {
            if (menu->isVisible() && menu->objectName() == QStringLiteral("pageMenu")) {
                return menu;
            }
        }
        return nullptr;
    }

    QStringList menuTexts() const
    {
        QStringList texts;
        if (QMenu *shown = menu()) {
            for (QAction *action : shown->actions()) {
                texts << (action->isSeparator() ? QStringLiteral("-") : action->text());
            }
        }
        return texts;
    }

    // Chooses a menu entry, which closes the menu as a click does.
    void choose(const QString &text) const
    {
        QMenu *shown = menu();
        QVERIFY(shown);
        QAction *action = menuAction(text);
        QVERIFY(action);
        shown->close();
        action->trigger();
    }

    QAction *menuAction(const QString &text) const
    {
        if (QMenu *shown = menu()) {
            for (QAction *action : shown->actions()) {
                if (action->text() == text) {
                    return action;
                }
            }
        }
        return nullptr;
    }
};

const QStringList pageMenuTexts =
    {"Add Page Before", "Add Page After", "Duplicate", "Delete", "-", "Copy Page", "Paste Page Before", "Paste Page After", "-", "Page Settings…"};

}

void TestDragging::penDragsAPageToANewPlace()
{
    PagesWindow w(4);
    QCOMPARE(w.list->dropIndexAt(w.gap(3)), size_t(3));
    const int steps = w.canvas->editor().undoStack().count();
    sendTablet(w.list, QEvent::TabletPress, w.centre(0));
    sendTablet(w.list, QEvent::TabletMove, w.centre(1));
    sendTablet(w.list, QEvent::TabletMove, w.gap(3));
    sendTablet(w.list, QEvent::TabletRelease, w.gap(3));
    QCOMPARE(w.order(), QList<int>({1, 2, 0, 3}));
    QCOMPARE(w.canvas->editor().undoStack().count(), steps + 1);
    // Dropped back where it was: nothing.
    sendTablet(w.list, QEvent::TabletPress, w.centre(1));
    sendTablet(w.list, QEvent::TabletMove, w.centre(1) + QPointF(0, 20));
    sendTablet(w.list, QEvent::TabletRelease, w.gap(2));
    QCOMPARE(w.order(), QList<int>({1, 2, 0, 3}));
    QCOMPARE(w.canvas->editor().undoStack().count(), steps + 1);
}

void TestDragging::pageHeldWhileThePagesChangeIsLetGo()
{
    // Ctrl+Z brings a page back above the one held: another page is where it was, and is not moved
    // in its place.
    PagesWindow w(4);
    w.canvas->removePageAt(0);
    QCoreApplication::processEvents();
    const auto drag = [&w](const std::function<void()> &meanwhile, qsizetype last) {
        const QPointF grabbed = w.centre(0);
        sendTablet(w.list, QEvent::TabletPress, grabbed);
        sendTablet(w.list, QEvent::TabletMove, grabbed + QPointF(0, 20));
        meanwhile();
        QCoreApplication::processEvents();
        const QPointF end = w.gap(size_t(last));
        sendTablet(w.list, QEvent::TabletMove, end);
        sendTablet(w.list, QEvent::TabletRelease, end);
    };
    drag(
        [&w] {
            QTest::keyClick(&w.window, Qt::Key_Z, Qt::ControlModifier);
        },
        4);
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
    // The page held goes away.
    drag(
        [&w] {
            w.canvas->removePageAt(0);
        },
        3);
    QCOMPARE(w.order(), QList<int>({1, 2, 3}));
    // One added below leaves it where it is: the drag goes on.
    drag(
        [&w] {
            w.canvas->removePageAt(2);
        },
        2);
    QCOMPARE(w.order(), QList<int>({2, 1}));
}

void TestDragging::mouseDragsAPage()
{
    PagesWindow w(4);
    sendMouse(w.list, QEvent::MouseButtonPress, w.centre(2));
    sendMouse(w.list, QEvent::MouseMove, w.centre(1));
    sendMouse(w.list, QEvent::MouseMove, w.gap(0));
    sendMouse(w.list, QEvent::MouseButtonRelease, w.gap(0));
    QCOMPARE(w.order(), QList<int>({2, 0, 1, 3}));
    // To the end.
    sendMouse(w.list, QEvent::MouseButtonPress, w.centre(0));
    sendMouse(w.list, QEvent::MouseMove, w.gap(4));
    sendMouse(w.list, QEvent::MouseButtonRelease, w.gap(4));
    QCOMPARE(w.order(), QList<int>({0, 1, 3, 2}));
}

void TestDragging::quickFingerScrollsTheList()
{
    PagesWindow w(20);
    QPointingDevice *screen = QTest::createTouchDevice();
    auto *bar = qobject_cast<QScrollArea *>(w.list->parentWidget()->parentWidget())->verticalScrollBar(); // the Pages tab's
    QVERIFY(bar->maximum() > 200);
    bar->setValue(0);
    const QPointF start = w.centre(1);
    sendFinger(w.list, screen, QEvent::TouchBegin, start);
    // One finger swipes up 200 pixels on the screen; the list moves under it.
    const QPointF globalStart = w.list->mapToGlobal(start);
    for (int i = 1; i <= 10; ++i) {
        const QPointF global = globalStart - QPointF(0, 20.0 * i);
        QTouchEvent event(QEvent::TouchUpdate, screen, Qt::NoModifier, {QEventPoint(0, QEventPoint::State::Updated, global, global)});
        QApplication::sendEvent(w.list, &event);
    }
    const QPointF globalEnd = globalStart - QPointF(0, 200);
    QTouchEvent end(QEvent::TouchEnd, screen, Qt::NoModifier, {QEventPoint(0, QEventPoint::State::Released, globalEnd, globalEnd)});
    QApplication::sendEvent(w.list, &end);
    QCOMPARE(bar->value(), 200);
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19}));
}

void TestDragging::heldFingerDragsAPage()
{
    PagesWindow w(4);
    QPointingDevice *screen = QTest::createTouchDevice();
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(3));
    QVERIFY(holdTimeOver(w.list));
    sendFinger(w.list, screen, QEvent::TouchUpdate, w.centre(1));
    sendFinger(w.list, screen, QEvent::TouchUpdate, w.gap(0));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.gap(0));
    QCOMPARE(w.order(), QList<int>({3, 0, 1, 2}));
    QVERIFY(!w.menu());
}

void TestDragging::fingerDoesNothingWhileThePenIsNear()
{
    PagesWindow w(4);
    QPointingDevice *screen = QTest::createTouchDevice();
    auto farAgain = qScopeGuard([] {
        Window::proximity(false);
    });
    Window::proximity(true);
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(3));
    QVERIFY(holdTimeOver(w.list));
    sendFinger(w.list, screen, QEvent::TouchUpdate, w.gap(0));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.gap(0));
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(2));
    QVERIFY(holdTimeOver(w.list));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.centre(2));
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
    QVERIFY(!w.menu());
}

void TestDragging::heldFingerOpensThePageMenu()
{
    PagesWindow w(1);
    QGuiApplication::clipboard()->clear();
    QPointingDevice *screen = QTest::createTouchDevice();
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(0));
    QVERIFY(holdTimeOver(w.list));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.centre(0));
    QTRY_VERIFY(w.menu());
    QCOMPARE(w.menuTexts(), pageMenuTexts);
    QVERIFY(!w.menuAction("Delete")->isEnabled()); // the only page
    QVERIFY(!w.menuAction("Paste Page Before")->isEnabled());
    QVERIFY(!w.menuAction("Paste Page After")->isEnabled());
    w.menu()->close();
}

void TestDragging::penSideButtonOpensThePageMenu()
{
    PagesWindow w(2);
    sendTablet(w.list, QEvent::TabletPress, w.centre(1), QPointingDevice::PointerType::Pen, Qt::RightButton);
    sendTablet(w.list, QEvent::TabletRelease, w.centre(1), QPointingDevice::PointerType::Pen, Qt::RightButton);
    QTRY_VERIFY(w.menu());
    QCOMPARE(w.menuTexts(), pageMenuTexts);
    QVERIFY(w.menuAction("Delete")->isEnabled());
    w.menu()->close();
    // Beside the pages: no menu.
    const QPointF below = w.list->thumbnailRect(1).bottomLeft() + QPointF(0, 60);
    sendTablet(w.list, QEvent::TabletPress, below, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    sendTablet(w.list, QEvent::TabletRelease, below, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QTest::qWait(50);
    QVERIFY(!w.menu());
}

void TestDragging::rightClickOpensThePageMenu()
{
    PagesWindow w(2);
    sendMouse(w.list, QEvent::MouseButtonPress, w.centre(0), Qt::RightButton);
    sendMouse(w.list, QEvent::MouseButtonRelease, w.centre(0), Qt::RightButton);
    QTRY_VERIFY(w.menu());
    QCOMPARE(w.menuTexts(), pageMenuTexts);
    w.menu()->close();
}

void TestDragging::eraserEndDoesNothingInTheList()
{
    PagesWindow w(4);
    w.canvas->scrollDocumentToPageNum(0);
    const auto eraser = QPointingDevice::PointerType::Eraser;
    sendTablet(w.list, QEvent::TabletPress, w.centre(2), eraser);
    sendTablet(w.list, QEvent::TabletMove, w.gap(0), eraser);
    sendTablet(w.list, QEvent::TabletRelease, w.gap(0), eraser);
    sendTablet(w.list, QEvent::TabletPress, w.centre(3), eraser);
    sendTablet(w.list, QEvent::TabletRelease, w.centre(3), eraser);
    sendTablet(w.list, QEvent::TabletPress, w.centre(3), eraser, Qt::RightButton);
    sendTablet(w.list, QEvent::TabletRelease, w.centre(3), eraser, Qt::RightButton);
    QTest::qWait(50);
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
    QCOMPARE(w.canvas->currentPage(), size_t(0));
    QVERIFY(!w.menu());
}

void TestDragging::palmDoesNotEndAPenDrag()
{
    PagesWindow w(4);
    QPointingDevice *screen = QTest::createTouchDevice();
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(1));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.centre(1));
    sendTablet(w.list, QEvent::TabletRelease, w.gap(0));
    QCOMPARE(w.order(), QList<int>({3, 0, 1, 2}));
}

void TestDragging::releaseWithoutAButtonDrops()
{
    PagesWindow w(4);
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    sendTablet(w.list, QEvent::TabletRelease, w.gap(0), QPointingDevice::PointerType::Pen, Qt::NoButton);
    QCOMPARE(w.order(), QList<int>({3, 0, 1, 2}));
}

void TestDragging::penLeavingCancelsTheDrag()
{
    PagesWindow w(4);
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    Window::proximity(false);
    sendTablet(w.list, QEvent::TabletRelease, w.gap(0));
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
}

void TestDragging::penComingNearEndsAFingerHold()
{
    PagesWindow w(4);
    QPointingDevice *screen = QTest::createTouchDevice();
    auto farAgain = qScopeGuard([] {
        Window::proximity(false);
    });
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(2));
    Window::proximity(true);
    QVERIFY(holdTimeOver(w.list));
    Window::proximity(false);
    sendFinger(w.list, screen, QEvent::TouchEnd, w.centre(2));
    QTest::qWait(50);
    QVERIFY(!w.menu());
}

// A finger held long enough to drag frames the page it holds.
void TestDragging::heldPageIsFramed()
{
    PagesWindow w(4);
    w.canvas->scrollDocumentToPageNum(0);
    QPointingDevice *screen = QTest::createTouchDevice();
    const QRectF rect = w.list->thumbnailRect(2);
    const auto frame = [&w, rect] {
        const QImage image = w.list->grab().toImage();
        return image.pixelColor((QPointF(rect.left() - 1, rect.center().y()) * image.devicePixelRatio()).toPoint());
    };
    const QColor highlight = w.list->palette().color(QPalette::Highlight);
    QVERIFY(frame() != highlight);
    sendFinger(w.list, screen, QEvent::TouchBegin, w.centre(2));
    QVERIFY(holdTimeOver(w.list));
    QCOMPARE(frame(), highlight);
    sendFinger(w.list, screen, QEvent::TouchEnd, w.centre(2));
    QTRY_VERIFY(w.menu());
    w.menu()->close();
    QVERIFY(frame() != highlight);
}

void TestDragging::pageDroppedOutsideTheListStays()
{
    PagesWindow w(4);
    const QPointF overCanvas = w.list->mapFromGlobal(w.canvas->toGlobal(QPointF(300, 100)));
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    sendTablet(w.list, QEvent::TabletMove, overCanvas);
    sendTablet(w.list, QEvent::TabletRelease, overCanvas);
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
}

void TestDragging::pageHeldAtTheEdgeKeepsScrolling()
{
    PagesWindow w(20);
    auto *area = qobject_cast<QScrollArea *>(w.list->parentWidget()->parentWidget());
    QScrollBar *bar = area->verticalScrollBar();
    bar->setValue(0);
    const QPointF nearBottom = w.list->mapFromGlobal(area->viewport()->mapToGlobal(QPointF(40, area->viewport()->height() - 5)));
    sendTablet(w.list, QEvent::TabletPress, w.centre(0));
    sendTablet(w.list, QEvent::TabletMove, nearBottom);
    const int after = bar->value();
    QTRY_VERIFY(bar->value() > after + 2 * PageList::ScrollEdge);
    sendTablet(w.list, QEvent::TabletRelease, w.list->mapFromGlobal(area->viewport()->mapToGlobal(QPointF(40, area->viewport()->height() - 5))));
}

void TestDragging::savedListMenuByButtonsNotByEraser()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(0, 0), QPointF(30, 30)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    QInkDoc::Selection elements;
    elements.appendElement(stroke.clone());
    elements.finalize();
    QVERIFY(store.add(elements));
    MainWindow window(store);
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    panel->show();
    panel->tabs()->setCurrentIndex(1);
    auto *list = window.findChild<SavedList *>();
    QTRY_VERIFY(list->isVisible());
    const QPointF item = list->itemRect(0).center();
    const auto menu = [&window]() -> QMenu * {
        for (QMenu *shown : window.findChildren<QMenu *>()) {
            if (shown->isVisible() && shown->objectName() == QStringLiteral("savedMenu")) {
                return shown;
            }
        }
        return nullptr;
    };
    const auto texts = [&menu] {
        QStringList result;
        for (QAction *action : menu()->actions()) {
            result << action->text();
        }
        return result;
    };
    const QStringList expected({"Copy", "Delete…"});

    sendMouse(list, QEvent::MouseButtonPress, item, Qt::RightButton);
    sendMouse(list, QEvent::MouseButtonRelease, item, Qt::RightButton);
    QTRY_VERIFY(menu());
    QCOMPARE(texts(), expected);
    menu()->close();

    sendTablet(list, QEvent::TabletPress, item, QPointingDevice::PointerType::Pen, Qt::RightButton);
    sendTablet(list, QEvent::TabletRelease, item, QPointingDevice::PointerType::Pen, Qt::RightButton);
    QTRY_VERIFY(menu());
    menu()->close();

    QPointingDevice *screen = QTest::createTouchDevice();
    sendFinger(list, screen, QEvent::TouchBegin, item);
    QVERIFY(holdTimeOver(list));
    sendFinger(list, screen, QEvent::TouchEnd, item);
    QTRY_VERIFY(menu());
    menu()->close();

    const auto eraser = QPointingDevice::PointerType::Eraser;
    sendTablet(list, QEvent::TabletPress, item, eraser, Qt::RightButton);
    sendTablet(list, QEvent::TabletRelease, item, eraser, Qt::RightButton);
    sendTablet(list, QEvent::TabletPress, item, eraser);
    sendTablet(list, QEvent::TabletRelease, item, eraser);
    QTest::qWait(50);
    QVERIFY(!menu());
    QCOMPARE(store.snippets().size(), 1);
}

namespace
{

// A selection of one straight stroke.
QInkDoc::Selection lineSelection(QPointF from, QPointF to)
{
    Stroke stroke;
    stroke.points = QPolygonF({from, to});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    QInkDoc::Selection selection;
    selection.appendElement(stroke.clone());
    selection.finalize();
    return selection;
}

// A main window with two pages of 400 by 300 and one drawing kept, 50 by 40, its Saved tab open.
struct SavedDragWindow {
    QTemporaryDir dir;
    SnippetStore store{dir.path()};
    MainWindow window{store};
    Widget *canvas;
    SavedList *list;
    QSizeF itemSize;

    SavedDragWindow()
        : canvas(window.findChild<Widget *>())
        , list(window.findChild<SavedList *>())
    {
        QInkDoc::Stroke stroke;
        stroke.points = QPolygonF({QPointF(0, 0), QPointF(50, 40)});
        stroke.pressures = {1.0, 1.0};
        stroke.penWidth = 2;
        QInkDoc::Selection elements;
        elements.appendElement(stroke.clone());
        elements.finalize();
        QVERIFY(store.add(elements));
        itemSize = store.snippets().front().elements.boundingRect().size();
        QInkDoc::Document document;
        document.pages.clear();
        for (int i = 0; i < 2; ++i) {
            QInkDoc::Page page;
            page.setWidth(400);
            page.setHeight(300);
            document.pages.push_back(page);
        }
        canvas->setDocument(document);
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        canvas->zoomTo(1);
        auto *panel = window.findChild<SidePanel *>();
        panel->show();
        panel->tabs()->setCurrentIndex(1);
        QTRY_VERIFY(list->isVisible());
    }

    QPointF item() const
    {
        return list->itemRect(0).center();
    }

    // A point of a page, in the list (where the list's pointer events are).
    QPointF onPage(QPointF pagePos, size_t pageNum) const
    {
        return list->mapFromGlobal(canvas->toGlobal(canvas->pageLayout().toCanvas(pagePos, pageNum)));
    }

    // Drags the item with the pen to pos (in the list).
    void penDragTo(QPointF pos) const
    {
        sendTablet(list, QEvent::TabletPress, item());
        sendTablet(list, QEvent::TabletMove, item() + QPointF(20, 0));
        sendTablet(list, QEvent::TabletMove, pos);
        sendTablet(list, QEvent::TabletRelease, pos);
    }

    bool shown() const
    {
        return canvas->editor().isSelectionShown();
    }

    QRectF selectionBox() const
    {
        return canvas->editor().selection().boundingRect();
    }
};

}

// A pen release Wayland never delivered: the next press ends the drag.
void TestDragging::lostPenReleaseEndsTheDrag()
{
    SavedDragWindow w;
    auto *picture = w.window.findChild<DragPicture *>();
    sendTablet(w.list, QEvent::TabletPress, w.item());
    sendTablet(w.list, QEvent::TabletMove, w.item() + QPointF(40, 0));
    QVERIFY(picture->isVisible());
    sendTablet(w.list, QEvent::TabletPress, w.item());
    QVERIFY(!picture->isVisible());
    sendTablet(w.list, QEvent::TabletRelease, w.item());
    QVERIFY(!w.shown());
}

void TestDragging::penDragsASavedItemOntoThePage()
{
    SavedDragWindow w;
    w.canvas->scrollDocumentToPageNum(0);
    w.penDragTo(w.onPage(QPointF(200, 150), 0));
    QVERIFY(w.shown());
    QCOMPARE(w.canvas->editor().selection().pageNum(), size_t(0));
    QVERIFY(QLineF(w.selectionBox().center(), QPointF(200, 150)).length() <= 1);
    QVERIFY(qAbs(w.selectionBox().width() - w.itemSize.width()) <= 1);
    QVERIFY(qAbs(w.selectionBox().height() - w.itemSize.height()) <= 1);
    QCOMPARE(w.canvas->editor().undoStack().count(), 1);
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());

    // At twice the size on the screen, the same size on the page.
    w.canvas->editor().releaseSelection();
    w.canvas->zoomTo(2);
    w.canvas->scrollDocumentToPageNum(0);
    w.penDragTo(w.onPage(QPointF(100, 80), 0));
    QVERIFY(w.shown());
    QVERIFY(QLineF(w.selectionBox().center(), QPointF(100, 80)).length() <= 1);
    QVERIFY(qAbs(w.selectionBox().width() - w.itemSize.width()) <= 1);
    QVERIFY(qAbs(w.selectionBox().height() - w.itemSize.height()) <= 1);
}

void TestDragging::heldFingerDragsASavedItem()
{
    SavedDragWindow w;
    w.canvas->scrollDocumentToPageNum(0);
    QPointingDevice *screen = QTest::createTouchDevice();
    // A quick swipe scrolls the list and pastes nothing.
    sendFinger(w.list, screen, QEvent::TouchBegin, w.item());
    sendFinger(w.list, screen, QEvent::TouchUpdate, w.onPage(QPointF(200, 150), 0));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.onPage(QPointF(200, 150), 0));
    QVERIFY(!w.shown());
    QCOMPARE(w.canvas->editor().undoStack().count(), 0);
    // Held, it drags.
    sendFinger(w.list, screen, QEvent::TouchBegin, w.item());
    QVERIFY(holdTimeOver(w.list));
    sendFinger(w.list, screen, QEvent::TouchUpdate, w.item() + QPointF(20, 0));
    QTRY_VERIFY(w.window.findChild<DragPicture *>()->isVisible());
    sendFinger(w.list, screen, QEvent::TouchUpdate, w.onPage(QPointF(200, 150), 0));
    sendFinger(w.list, screen, QEvent::TouchEnd, w.onPage(QPointF(200, 150), 0));
    QVERIFY(w.shown());
    QVERIFY(QLineF(w.selectionBox().center(), QPointF(200, 150)).length() <= 1);
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());
}

void TestDragging::savedItemsPictureFollowsThePen()
{
    SavedDragWindow w;
    const auto *picture = w.window.findChild<DragPicture *>();
    sendTablet(w.list, QEvent::TabletPress, w.item());
    for (const QPointF by : {QPointF(30, 0), QPointF(60, 40), QPointF(150, 90)}) {
        sendTablet(w.list, QEvent::TabletMove, w.item() + by);
        QVERIFY(picture->isVisible());
        const QPointF middle(picture->mapToGlobal(picture->rect().center()));
        QVERIFY(QLineF(middle, w.list->mapToGlobal(w.item() + by)).length() <= 2);
    }
    sendTablet(w.list, QEvent::TabletRelease, w.item());
    QVERIFY(!picture->isVisible());
}

// Drawn as large as it lands, but no larger than the window, and as sharp as the screen.
void TestDragging::savedItemsPictureFitsTheWindow()
{
    SavedDragWindow w;
    const auto *picture = w.window.findChild<DragPicture *>();
    const auto drag = [&w] {
        sendTablet(w.list, QEvent::TabletPress, w.item());
        sendTablet(w.list, QEvent::TabletMove, w.item() + QPointF(30, 0));
    };
    drag();
    QVERIFY(qAbs(picture->width() - w.itemSize.width()) <= 1); // the zoom is 1
    QCOMPARE(TestAccess::picture(picture).devicePixelRatio(), w.window.devicePixelRatioF());
    sendTablet(w.list, QEvent::TabletRelease, w.item());

    for (const QPointF size : {QPointF(3000, 200), QPointF(200, 3000)}) {
        const QString id = *w.store.add(lineSelection(QPointF(0, 0), size));
        QTRY_COMPARE(w.list->itemAt(w.item()), id); // the newest is first
        drag();
        QVERIFY(picture->isVisible());
        const bool wide = size.x() > size.y();
        QVERIFY(qAbs(wide ? picture->width() - w.window.width() : picture->height() - w.window.height()) <= 1);
        sendTablet(w.list, QEvent::TabletRelease, w.item());
    }
}

void TestDragging::savedItemDroppedOutsideTheViewDoesNothing()
{
    SavedDragWindow w;
    auto *toolBar = w.window.findChild<QToolBar *>();
    QVERIFY(toolBar && toolBar->isVisible());
    w.penDragTo(w.list->mapFromGlobal(toolBar->mapToGlobal(toolBar->rect().center())));
    QVERIFY(!w.shown());
    QCOMPARE(w.canvas->editor().undoStack().count(), 0);
    // Back on its own list: nothing either.
    w.penDragTo(w.item() + QPointF(0, 1));
    QVERIFY(!w.shown());
    QCOMPARE(w.canvas->editor().undoStack().count(), 0);
}

void TestDragging::savedItemDroppedOnTheDeskLandsOnTheNearestPage()
{
    SavedDragWindow w;
    w.canvas->scrollDocumentToPageNum(0);
    // In the gap between the pages, nearer the second.
    const QPointF nearSecond = w.onPage(QPointF(200, -2), 1);
    QCOMPARE(w.canvas->pageLayout().pageAt(w.canvas->fromGlobal(w.list->mapToGlobal(nearSecond)).y()), size_t(0)); // the gap is the first page's
    w.penDragTo(nearSecond);
    QVERIFY(w.shown());
    QCOMPARE(w.canvas->editor().selection().pageNum(), size_t(1));
    // Centred on the page's edge nearest where it was let go.
    QVERIFY(QLineF(w.selectionBox().center(), QPointF(200, 0)).length() <= 1);
    w.canvas->editor().releaseSelection();
    // Right of the first page: on it.
    w.penDragTo(w.onPage(QPointF(430, 100), 0));
    QVERIFY(w.shown());
    QCOMPARE(w.canvas->editor().selection().pageNum(), size_t(0));
    QVERIFY(QLineF(w.selectionBox().center(), QPointF(400, 100)).length() <= 1);
}

namespace
{

// A main window with a store of its own and a stroke selected on its first page, at zoom 1.
struct KeepWindow {
    QTemporaryDir dir;
    SnippetStore store{dir.path()};
    MainWindow window{store};
    Widget *canvas;
    SidePanel *panel;
    SavedList *list;
    QRectF box; // the selection's, in page units
    int steps = 0; // undo steps, the selection made

    // across: how far the page is scrolled across, at zoom.
    explicit KeepWindow(std::optional<int> tab, int width = 1000, qreal zoom = 1.0, int across = 0)
        : canvas(window.findChild<Widget *>())
        , panel(window.findChild<SidePanel *>())
        , list(window.findChild<SavedList *>())
    {
        window.resize(width, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        if (tab) {
            panel->show();
            panel->tabs()->setCurrentIndex(*tab);
            QTRY_VERIFY(panel->isVisible());
        } else {
            panel->hide();
        }
        canvas->zoomTo(zoom);
        canvas->scrollDocumentToPageNum(0);
        if (across > 0) {
            canvas->scrollArea()->horizontalScrollBar()->setValue(across);
        }
        canvas->setCurrentTool(Widget::Tool::PEN);
        const QPointF from = canvasPos(viewport(), viewport()->rect().center()) - QPointF(50, 0);
        tablet(QEvent::TabletPress, from);
        tablet(QEvent::TabletMove, from + QPointF(50, 0));
        tablet(QEvent::TabletMove, from + QPointF(100, 20));
        tablet(QEvent::TabletRelease, from + QPointF(100, 20));
        canvas->selectAll();
        QCOMPARE(canvas->currentState(), Widget::State::SELECTED);
        box = canvas->editor().selection().boundingRect();
        steps = canvas->editor().undoStack().count();
    }

    QWidget *viewport() const
    {
        return canvas->scrollArea()->viewport();
    }

    // A position in a widget, on the canvas.
    QPointF canvasPos(QWidget *widget, QPointF pos) const
    {
        return canvas->fromGlobal(widget->mapToGlobal(pos));
    }

    // The middle of the selection, on the canvas.
    QPointF selectionMiddle() const
    {
        return canvas->pageLayout().toCanvas(canvas->editor().selection().boundingRect().center(), 0);
    }

    void tablet(QEvent::Type type, QPointF pos) const
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type,
                           stylus(QPointingDevice::PointerType::Pen),
                           onWidget(*canvas, pos),
                           canvas->toGlobal(pos),
                           1.0,
                           0,
                           0,
                           0,
                           0,
                           0,
                           Qt::NoModifier,
                           changed,
                           buttons);
        QApplication::sendEvent(canvas, &event);
    }

    // Presses the pen in the middle of the selection and starts moving it.
    QPointF grab() const
    {
        const QPointF middle = selectionMiddle();
        tablet(QEvent::TabletPress, middle);
        tablet(QEvent::TabletMove, middle + QPointF(5, 0));
        return middle;
    }

    QPointF overList() const
    {
        return canvasPos(list, QPointF(list->width() / 2.0, 40));
    }
};

}

// The bug seen on a 2-in-1 turned upright: zoomed in, the page scrolled across, the pen over the
// panel was taken for a pen over the page, and the selection went under the panel.
void TestDragging::selectionOverThePanelLeavesAScrolledPage()
{
    KeepWindow w(1, 520, 2.0, 400);
    QCOMPARE(w.canvas->canvasRect().x(), -400); // scrolled across
    const QPointF middle = w.grab();
    const QPointF target(w.overList().x(), middle.y()); // straight across onto the list
    for (int i = 1; i <= 10; ++i) {
        w.tablet(QEvent::TabletMove, middle + (target - middle) * (i / 10.0));
    }
    QVERIFY(w.window.findChild<DragPicture *>()->isVisible());
    w.tablet(QEvent::TabletRelease, target);
    QCOMPARE(w.store.snippets().size(), 1);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
}

// A narrow window (a 2-in-1 turned upright): the page is wider than its view and goes on behind the
// panel. Dragged across the view's edge onto the panel, the selection leaves the page.
void TestDragging::selectionDraggedOntoSavedInANarrowWindow()
{
    KeepWindow w(1, 520);
    const QPointF middle = w.grab();
    // Across the edge of the view, a step at a time, as a pen goes.
    const QPointF target = w.overList();
    for (int i = 1; i <= 10; ++i) {
        w.tablet(QEvent::TabletMove, middle + (target - middle) * (i / 10.0));
    }
    w.tablet(QEvent::TabletRelease, target);
    QCOMPARE(w.store.snippets().size(), 1);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
}

namespace
{

// Just inside the left edge of the pages' view, level with the selection, on the canvas.
QPointF insideTheViewsEdge(const KeepWindow &w)
{
    return QPointF(w.canvas->fromView(QPoint(3, 0)).x(), w.selectionMiddle().y());
}

}

// What is seen decides: a selection whose picture reaches the panel goes to it, though the pen is
// still over the page.
void TestDragging::selectionTouchingThePanelGoesToIt()
{
    KeepWindow w(1, 520);
    // Held right of its middle: the picture stays where the selection is, not centred on the pen.
    const QPointF held = w.selectionMiddle() + QPointF(20, 0);
    w.tablet(QEvent::TabletPress, held);
    w.tablet(QEvent::TabletMove, held + QPointF(5, 0));
    const QPointF edge = insideTheViewsEdge(w) + QPointF(20, 0);
    QVERIFY(w.canvas->parentWidget()->rect().contains(w.canvas->toView(edge).toPoint()));
    for (int i = 1; i <= 5; ++i) {
        w.tablet(QEvent::TabletMove, held + (edge - held) * (i / 5.0));
    }
    auto *picture = w.window.findChild<DragPicture *>();
    QVERIFY(picture->isVisible());
    const QPointF seenMiddle = w.canvas->toGlobal(edge - QPointF(20, 0));
    QVERIFY(QLineF(QPointF(picture->mapToGlobal(picture->rect().center())), seenMiddle).length() <= 2);
    w.tablet(QEvent::TabletRelease, edge);
    QCOMPARE(w.store.snippets().size(), 1);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
    QCOMPARE(w.canvas->editor().undoStack().count(), w.steps);
}

// Pulled back off the panel, it moves on the page again, as far as the pen went.
void TestDragging::selectionTouchingThePanelAndBackMoves()
{
    KeepWindow w(1, 520);
    const QPointF middle = w.grab();
    w.tablet(QEvent::TabletMove, insideTheViewsEdge(w));
    QVERIFY(w.window.findChild<DragPicture *>()->isVisible());
    const QPointF back = middle + QPointF(0, 30);
    w.tablet(QEvent::TabletMove, back);
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());
    w.tablet(QEvent::TabletRelease, back);
    QVERIFY(w.store.snippets().empty());
    QVERIFY(QLineF(w.canvas->editor().selection().boundingRect().center(), w.box.center() + QPointF(0, 30)).length() <= 1);
}

// With the panel closed only the view counts: near its edge, on a page scrolled across, the pen is
// over the page and the selection moves.
void TestDragging::selectionNearTheViewsEdgeMovesWithThePanelClosed()
{
    KeepWindow w(std::nullopt, 520, 2.0, 600);
    QCOMPARE(w.canvas->canvasRect().x(), -600);
    const QPointF middle = w.grab();
    const QPointF nearEdge(w.canvas->fromView(QPoint(10, 0)).x(), middle.y());
    w.tablet(QEvent::TabletMove, nearEdge);
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());
    w.tablet(QEvent::TabletRelease, nearEdge);
    QVERIFY(w.canvas->editor().selection().boundingRect().center().x() < w.box.center().x() - 50);
}

// A selection already reaching under the panel when the pen goes down moves as any other: only the
// pen going over the panel takes it there.
void TestDragging::selectionStartingAtThePanelMoves()
{
    KeepWindow w(1, 520, 2.0, 400);
    QScrollBar *across = w.canvas->scrollArea()->horizontalScrollBar();
    across->setValue(across->value() + w.canvas->toView(w.selectionMiddle()).toPoint().x() - 20);
    QVERIFY(w.canvas->toView(w.canvas->pageLayout().toCanvas(w.box.topLeft(), 0)).x() < 0);
    const QPointF middle = w.grab();
    // A nudge away from the panel: still reaching under it.
    QVERIFY(w.canvas->toGlobal(w.canvas->pageLayout().toCanvas(w.box.topLeft(), 0)).x() + 15 < w.panel->mapToGlobal(QPoint(w.panel->width(), 0)).x());
    w.tablet(QEvent::TabletMove, middle + QPointF(10, 0));
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());
    w.tablet(QEvent::TabletRelease, middle + QPointF(10, 0));
    QVERIFY(w.store.snippets().empty());
    // 10 pixels at zoom 2.
    QVERIFY(qAbs(w.canvas->editor().selection().boundingRect().center().x() - (w.box.center().x() + 5)) < 0.5);
}

// With the Pages tab showing nothing is dropped on the panel: a selection reaching it moves.
void TestDragging::selectionTouchingThePanelOnPagesMoves()
{
    KeepWindow w(0, 520);
    const QPointF middle = w.grab();
    const QPointF edge = insideTheViewsEdge(w);
    w.tablet(QEvent::TabletMove, edge);
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());
    w.tablet(QEvent::TabletRelease, edge);
    QVERIFY(w.store.snippets().empty());
    QVERIFY(QLineF(w.canvas->editor().selection().boundingRect().center(), w.box.center()).length() > 50);
    Q_UNUSED(middle)
}

void TestDragging::selectionDraggedOntoSavedIsKept()
{
    KeepWindow w(1);
    w.grab();
    w.tablet(QEvent::TabletMove, w.overList());
    QVERIFY(w.window.findChild<DragPicture *>()->isVisible());
    w.tablet(QEvent::TabletRelease, w.overList());
    QCOMPARE(w.store.snippets().size(), 1);
    QCOMPARE(w.store.snippets().front().elements.elements().size(), size_t(1));
    QVERIFY(qAbs(SavedList::box(w.store.snippets().front().elements).width() - w.box.width()) <= 1);
    QVERIFY(w.canvas->editor().isSelectionShown());
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
    QCOMPARE(w.canvas->editor().undoStack().count(), w.steps);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QVERIFY(!w.window.findChild<DragPicture *>()->isVisible());
}

void TestDragging::selectionDraggedOverTheSavedTabSwitches()
{
    KeepWindow w(0);
    QTabBar *tabBar = w.panel->tabs()->tabBar();
    const QPointF overTab = w.canvasPos(tabBar, tabBar->tabRect(1).center());
    w.grab();
    w.tablet(QEvent::TabletMove, overTab);
    for (int i = 0; i < 6; ++i) {
        QTest::qWait(100);
        w.tablet(QEvent::TabletMove, overTab);
    }
    QTRY_COMPARE(w.panel->tabs()->currentIndex(), 1);
    w.tablet(QEvent::TabletMove, w.overList());
    w.tablet(QEvent::TabletRelease, w.overList());
    QCOMPARE(w.store.snippets().size(), 1);
}

void TestDragging::selectionDraggedOutAndBackMoves()
{
    KeepWindow w(1);
    const QPointF from = w.grab();
    w.tablet(QEvent::TabletMove, w.overList());
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box); // put back while out
    const QPointF to = from + QPointF(40, 60);
    w.tablet(QEvent::TabletMove, to);
    w.tablet(QEvent::TabletRelease, to);
    QCOMPARE(w.store.snippets().size(), 0);
    const QRectF moved = w.canvas->editor().selection().boundingRect();
    QVERIFY(QLineF(moved.topLeft(), w.box.topLeft() + QPointF(40, 60)).length() < 0.01);
    QCOMPARE(w.canvas->editor().undoStack().count(), w.steps + 1);
}

void TestDragging::selectionDraggedOutWithTheDockClosedGoesBack()
{
    KeepWindow w(std::nullopt);
    auto *toolBar = w.window.findChild<QToolBar *>();
    const QPointF overToolBar = w.canvasPos(toolBar, toolBar->rect().center());
    w.grab();
    w.tablet(QEvent::TabletMove, overToolBar);
    w.tablet(QEvent::TabletRelease, overToolBar);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
    QCOMPARE(w.canvas->editor().selection().boxAngle(), 0.0);
    QCOMPARE(w.canvas->editor().undoStack().count(), w.steps);
    QCOMPARE(w.store.snippets().size(), 0);
    QVERIFY(!w.panel->isVisible());
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
}

void TestDragging::selectionDroppedOnTheSavedTabIsKept()
{
    KeepWindow w(0);
    QTabBar *tabBar = w.panel->tabs()->tabBar();
    const QPointF overTab = w.canvasPos(tabBar, tabBar->tabRect(1).center());
    w.grab();
    w.tablet(QEvent::TabletMove, overTab);
    w.tablet(QEvent::TabletRelease, overTab);
    QCOMPARE(w.store.snippets().size(), 1);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
    // Let go is no rest: the tab does not show later.
    QTest::qWait(MainWindow::TabSwitchMilliseconds * 3 / 2);
    QCOMPARE(w.panel->tabs()->currentIndex(), 0);
}

void TestDragging::selectionDraggedOutAgainShowsItsPicture()
{
    KeepWindow w(1);
    const auto *picture = w.window.findChild<DragPicture *>();
    for (int kept = 1; kept <= 2; ++kept) {
        w.grab();
        w.tablet(QEvent::TabletMove, w.overList());
        QVERIFY(picture->isVisible());
        w.tablet(QEvent::TabletRelease, w.overList());
        QVERIFY(!picture->isVisible());
        QCOMPARE(w.store.snippets().size(), kept);
    }
}

// Drawn as large as it is on the page, but no larger than the window, and as sharp as the screen.
void TestDragging::selectionsPictureFitsTheWindow()
{
    KeepWindow w(1);
    const auto *picture = w.window.findChild<DragPicture *>();
    w.grab();
    w.tablet(QEvent::TabletMove, w.overList());
    QVERIFY(qAbs(picture->width() - w.box.width()) <= 2); // the zoom is 1
    QCOMPARE(TestAccess::picture(picture).devicePixelRatio(), w.window.devicePixelRatioF());
    w.tablet(QEvent::TabletRelease, w.overList());

    w.canvas->editor().releaseSelection();
    w.canvas->zoomTo(3.0);
    for (const bool wide : {true, false}) {
        w.canvas->editor().paste(wide ? lineSelection(QPointF(10, 200), QPointF(580, 220)) : lineSelection(QPointF(290, 10), QPointF(310, 830)), 0, QPointF());
        w.grab();
        w.tablet(QEvent::TabletMove, w.overList());
        QVERIFY(picture->isVisible());
        QVERIFY(qAbs(wide ? picture->width() - w.window.width() : picture->height() - w.window.height()) <= 1);
        w.tablet(QEvent::TabletRelease, w.overList());
        w.canvas->editor().releaseSelection();
    }
}

// Moving on over the tab's name is no rest: it does not switch.
void TestDragging::sweepingOverTheSavedTabDoesNotSwitch()
{
    // On a slow machine two moves can come as far apart as a rest is long: that was no sweep, and
    // another is tried.
    for (int attempt = 0; attempt < 5; ++attempt) {
        KeepWindow w(0);
        QTabBar *tabBar = w.panel->tabs()->tabBar();
        const QRect tab = tabBar->tabRect(1);
        w.grab();
        qint64 longestRest = 0;
        QElapsedTimer sweeping;
        sweeping.start();
        QElapsedTimer rest;
        rest.start();
        for (int i = 0; sweeping.elapsed() < MainWindow::TabSwitchMilliseconds * 3 / 2; ++i) {
            w.tablet(QEvent::TabletMove, w.canvasPos(tabBar, QPointF(tab.left() + 2 + (i % 2) * (tab.width() - 4), tab.center().y())));
            longestRest = std::max(longestRest, rest.restart());
            QTest::qWait(50);
        }
        longestRest = std::max(longestRest, rest.elapsed());
        const int shown = w.panel->tabs()->currentIndex();
        w.tablet(QEvent::TabletRelease, w.canvasPos(w.panel, QPointF(w.panel->width() / 2.0, w.panel->height() / 2.0)));
        if (longestRest < MainWindow::TabSwitchMilliseconds) {
            QCOMPARE(shown, 0);
            return;
        }
    }
    QSKIP("this machine is too slow to sweep");
}

// Moved before, then dragged out: back to the very same points.
void TestDragging::selectionDraggedOutGoesBackExactly()
{
    KeepWindow w(std::nullopt);
    w.canvas->zoomTo(1.37);
    w.canvas->scrollDocumentToPageNum(0);
    QCoreApplication::processEvents();
    const QPointF from = w.grab();
    w.tablet(QEvent::TabletMove, from + QPointF(13.3, 7.1));
    w.tablet(QEvent::TabletRelease, from + QPointF(13.3, 7.1));
    const auto points = [&w] {
        return static_cast<const Stroke *>(w.canvas->editor().selection().elements().front().get())->points;
    };
    const QPolygonF before = points();
    const QPointF again = w.grab();
    for (int i = 1; i <= 9; ++i) {
        w.tablet(QEvent::TabletMove, again + QPointF(1.7 * i, 0.9 * i));
    }
    auto *toolBar = w.window.findChild<QToolBar *>();
    const QPointF overToolBar = w.canvasPos(toolBar, toolBar->rect().center());
    w.tablet(QEvent::TabletMove, overToolBar);
    w.tablet(QEvent::TabletRelease, overToolBar);
    const QPolygonF after = points();
    QCOMPARE(after.size(), before.size());
    for (qsizetype i = 0; i < after.size(); ++i) {
        QVERIFY2(after.at(i).x() == before.at(i).x() && after.at(i).y() == before.at(i).y(), qPrintable(QString::number(i)));
    }
}

void TestDragging::pageMenuActsOnThatPage()
{
    PagesWindow w(4);
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(10, 10), QPointF(50, 50)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    w.canvas->editor().undoStack().push(new AddElementCommand(&w.canvas->editor(), 2, stroke.clone()));
    const auto openMenu = [&w](size_t pageNum) {
        sendMouse(w.list, QEvent::MouseButtonPress, w.centre(pageNum), Qt::RightButton);
        sendMouse(w.list, QEvent::MouseButtonRelease, w.centre(pageNum), Qt::RightButton);
        QTRY_VERIFY(w.menu());
    };
    openMenu(2);
    w.choose("Duplicate");
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 2, 3}));
    QCOMPARE(w.canvas->editor().document().pages.at(3).elements().size(), size_t(1));

    openMenu(2);
    w.choose("Copy Page");
    openMenu(0);
    QVERIFY(w.menuAction("Paste Page Before")->isEnabled());
    w.choose("Paste Page Before");
    QCOMPARE(w.order(), QList<int>({2, 0, 1, 2, 2, 3}));
    QCOMPARE(w.canvas->editor().document().pages.at(0).elements().size(), size_t(1));

    openMenu(5);
    w.choose("Paste Page After");
    QCOMPARE(w.order(), QList<int>({2, 0, 1, 2, 2, 3, 2}));

    openMenu(1);
    w.choose("Delete");
    QCOMPARE(w.order(), QList<int>({2, 1, 2, 2, 3, 2}));

    openMenu(0);
    w.choose("Add Page Before");
    QCOMPARE(w.canvas->editor().document().pages.size(), size_t(7));
    QCOMPARE(w.canvas->editor().document().pages.at(0).elements().size(), size_t(0));
    openMenu(6);
    w.choose("Add Page After");
    QCOMPARE(w.canvas->editor().document().pages.size(), size_t(8));
    QCOMPARE(w.canvas->editor().document().pages.at(7).elements().size(), size_t(0));

    // Page Settings of that page, not of the page in view.
    w.canvas->scrollDocumentToPageNum(0);
    openMenu(5); // the only page 104 wide
    QSizeF shownSize;
    const auto answering = answerModals({[&shownSize](QWidget *modal) {
        auto *dialog = qobject_cast<PageSettingsDialog *>(modal);
        QVERIFY(dialog);
        shownSize = dialog->currentPageSize;
        dialog->reject();
    }});
    w.choose("Page Settings…");
    QCOMPARE(shownSize, QSizeF(104, 60));
}

// Removed while its menu shows, as by a shortcut.
void TestDragging::pageGoneMeanwhileIsLeftAlone()
{
    PagesWindow w(4);
    sendMouse(w.list, QEvent::MouseButtonPress, w.centre(3), Qt::RightButton);
    sendMouse(w.list, QEvent::MouseButtonRelease, w.centre(3), Qt::RightButton);
    QTRY_VERIFY(w.menu());
    const auto answering = answerModals({}); // a dialog fails the test
    w.canvas->removePageAt(3);
    w.choose("Page Settings…");
    QCOMPARE(w.order(), QList<int>({0, 1, 2}));
}

void TestDragging::dragOfASelectionIsShownThenDone_data()
{
    QTest::addColumn<QPointF>("grab"); // from the box's corner, in its size
    QTest::newRow("moved") << QPointF(0.5, 0.5);
    QTest::newRow("resized") << QPointF(1.0, 1.0);
}

void TestDragging::dragOfASelectionIsShownThenDone()
{
    // The pen's moves cost the same however much is selected: the elements are changed once, when
    // the pen is lifted, by one undo step (F-063).
    QFETCH(QPointF, grab);
    Window w;
    w.showPages(1);
    w.tabletStroke({{100, 200}, {200, 300}}, {1.0, 1.0});
    w.canvas->selectAll();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    const QInkDoc::Selection &selection = w.canvas->editor().selection();
    const QUndoStack &stack = w.canvas->editor().undoStack();
    const QRectF before = selection.elements()[0]->boundingRect();
    const QRectF box = selection.boundingRect();
    const int steps = stack.count();
    QPointF at = box.topLeft() + QPointF(box.width() * grab.x(), box.height() * grab.y());
    if (grab.x() == 1.0) {
        at += QPointF(5, 5); // on the corner's handle
    }

    w.tablet(QEvent::TabletPress, at);
    for (int i = 1; i <= 10; ++i) {
        w.tablet(QEvent::TabletMove, at + QPointF(5 * i, 3 * i));
    }
    QCOMPARE(stack.count(), steps);
    QCOMPARE(selection.elements()[0]->boundingRect(), before);
    QVERIFY(selection.boundingRect() != box);
    // A copy of the document written now has it where it is seen.
    const QInkDoc::Document copy = w.canvas->snapshot();
    const QRectF seen = copy.pages.at(0).elements()[0]->boundingRect();
    QVERIFY(seen != before);

    w.tablet(QEvent::TabletRelease, at + QPointF(50, 30), 0.0);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(stack.count(), steps + 1);
    QVERIFY(selection.pendingTransform().isIdentity());
    const QRectF after = selection.elements()[0]->boundingRect();
    QVERIFY(QLineF(after.topLeft(), seen.topLeft()).length() < 1e-6 && QLineF(after.bottomRight(), seen.bottomRight()).length() < 1e-6);
    w.canvas->undo();
    QCOMPARE(selection.elements()[0]->boundingRect(), before);
    QCOMPARE(stack.index(), steps);
}

void TestDragging::selectionLetGoKeepsNoPicture()
{
    Window w;
    w.tabletStroke({{100, 200}, {200, 300}}, {1.0, 1.0});
    w.canvas->selectAll();
    QVERIFY(!w.canvas->editor().selection().buffer().isNull());
    w.canvas->letGoSelection();
    QVERIFY(w.canvas->editor().selection().buffer().isNull());
    w.canvas->undo(); // selected again
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QVERIFY(!w.canvas->editor().selection().buffer().isNull());
}

namespace
{

// The elements the document has, those of a selection shown among them: what Save writes.
size_t savedElements(const Widget *canvas)
{
    size_t count = 0;
    for (const QInkDoc::Page &page : canvas->snapshot().pages) {
        count += page.elements().size();
    }
    return count;
}

// Whether each element of the selection shown meets its page, so that some of it can be seen.
bool selectionMeetsItsPage(const Widget *canvas)
{
    const QInkDoc::Selection &selection = canvas->editor().selection();
    const QInkDoc::Page &page = canvas->editor().document().pages.at(selection.pageNum());
    const QRectF paper(0.0, 0.0, page.width(), page.height());
    return std::all_of(selection.elements().begin(), selection.elements().end(), [&paper](const auto &element) {
        return element->boundingRect().intersects(paper);
    });
}

}

void TestDragging::shortcutDuringAGestureKeepsTheInk_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<bool>("onSelection"); // the gesture drags a selection of the first stroke
    QTest::addColumn<Qt::Key>("key");
    QTest::addColumn<size_t>("elements");
    QTest::newRow("Select All while writing") << Tool::PEN << false << Qt::Key_A << size_t(3);
    QTest::newRow("Paste while writing") << Tool::PEN << false << Qt::Key_V << size_t(4);
    QTest::newRow("Select All while highlighting") << Tool::HIGHLIGHTER << false << Qt::Key_A << size_t(3);
    QTest::newRow("Select All while drawing a shape") << Tool::LINE << false << Qt::Key_A << size_t(3);
    QTest::newRow("Select All in a lasso") << Tool::SELECT << false << Qt::Key_A << size_t(2);
    QTest::newRow("Paste in a lasso") << Tool::SELECT << false << Qt::Key_V << size_t(3);
    QTest::newRow("Select All in a rectangle") << Tool::RECT_SELECT << false << Qt::Key_A << size_t(2);
    QTest::newRow("Select All while erasing") << Tool::STROKE_ERASER << false << Qt::Key_A << size_t(2);
    QTest::newRow("Paste while scrolling") << Tool::HAND << false << Qt::Key_V << size_t(3);
    QTest::newRow("Select All while a selection is dragged") << Tool::RECT_SELECT << true << Qt::Key_A << size_t(2);
    QTest::newRow("Paste while a selection is dragged") << Tool::RECT_SELECT << true << Qt::Key_V << size_t(3);
}

void TestDragging::shortcutDuringAGestureKeepsTheInk()
{
    // Key shortcuts arrive while the pen is down too: the gesture ends there, and the canvas and
    // the editor agree about the selection, so that no later press can throw its elements away.
    QFETCH(Tool, tool);
    QFETCH(bool, onSelection);
    QFETCH(Qt::Key, key);
    QFETCH(size_t, elements);
    Window w;
    w.tabletStroke({{100, 100}, {150, 101}, {200, 100}}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(&w.window, Qt::Key_C, Qt::ControlModifier);
    w.canvas->letGoSelection();
    w.tabletStroke({{100, 200}, {150, 201}, {200, 200}}, {1, 1, 1});
    if (onSelection) {
        w.canvas->setCurrentTool(Tool::RECT_SELECT);
        w.tabletStroke({{50, 80}, {250, 120}}, {1, 1});
        QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    }
    w.canvas->setCurrentTool(tool);
    const QPointF from = onSelection ? QPointF(150, 100) : QPointF(100, 300);
    w.tablet(QEvent::TabletPress, from);
    w.tablet(QEvent::TabletMove, from + QPointF(40, 10));
    QTest::keyClick(&w.window, key, Qt::ControlModifier);
    w.tablet(QEvent::TabletMove, from + QPointF(80, 15));
    w.tablet(QEvent::TabletRelease, from + QPointF(80, 15), 0.0);

    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QVERIFY(w.canvas->editor().isSelectionShown());
    QCOMPARE(savedElements(w.canvas), elements);

    // Another selection on empty paper, then the first one again: all is still there.
    w.canvas->setCurrentTool(Tool::RECT_SELECT);
    w.tabletStroke({{450, 600}, {500, 650}}, {1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    QCOMPARE(savedElements(w.canvas), elements);
    QCOMPARE(w.canvas->editor().selection().elements().size(), elements);
}

void TestDragging::imageDroppedDuringAGestureIsShown()
{
    // As a drawing from the Saved tab, dropped with a finger while the pen writes.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 300});
    w.tablet(QEvent::TabletMove, {150, 300});
    QMimeData data;
    QImage image(40, 40, QImage::Format_RGB32);
    image.fill(Qt::red);
    data.setImageData(image);
    QApplication::sendEvent(w.canvas, dragEnter(QPointF(300, 300), &data).get());
    QDropEvent drop(QPointF(300, 300), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &drop);
    w.tablet(QEvent::TabletRelease, {200, 300}, 0.0);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(savedElements(w.canvas), size_t(2));
    w.canvas->letGoSelection();

    w.canvas->setCurrentTool(Tool::PEN);
    w.tablet(QEvent::TabletPress, {100, 400});
    w.tablet(QEvent::TabletMove, {150, 400});
    w.canvas->pasteSelectionAt(QInkDoc::Editor::imageSelection(image), QPointF(300, 400));
    w.tablet(QEvent::TabletRelease, {200, 400}, 0.0);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(savedElements(w.canvas), size_t(4));
}

void TestDragging::deleteDuringADragDeletesTheSelection()
{
    for (const auto remove : {&Widget::deleteSlot, &Widget::cut}) {
        Window w;
        w.tabletStroke({{100, 100}, {150, 101}, {200, 100}}, {1, 1, 1});
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        w.tablet(QEvent::TabletPress, {150, 100});
        w.tablet(QEvent::TabletMove, {160, 120});
        (w.canvas->*remove)();
        w.tablet(QEvent::TabletMove, {170, 140});
        w.tablet(QEvent::TabletRelease, {170, 140}, 0.0);
        QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
        QVERIFY(!w.canvas->editor().isSelectionShown());
        QCOMPARE(savedElements(w.canvas), size_t(0));
    }
}

void TestDragging::selectToolPressLetsGoAShownSelection()
{
    // Whatever left a selection shown that the canvas does not know of: a select tool never writes
    // over the elements it holds.
    Window w;
    w.tabletStroke({{100, 100}, {150, 101}, {200, 100}}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    w.canvas->setCurrentTool(Tool::RECT_SELECT);
    w.canvas->setCurrentState(Widget::State::IDLE);
    w.tabletStroke({{450, 600}, {500, 650}}, {1, 1});
    QCOMPARE(savedElements(w.canvas), size_t(1));

    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    w.canvas->setCurrentState(Widget::State::IDLE);
    QVERIFY(w.canvas->editor().selectAll(0));
    QCOMPARE(savedElements(w.canvas), size_t(1));
    w.canvas->setCurrentState(Widget::State::IDLE);
    w.canvas->letGoSelection();
    QVERIFY(!w.canvas->editor().isSelectionShown());
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestDragging::writingOnAnotherPageLeavesTheSelection()
{
    // Pressed at the place of another page where the selection lies on its own: not on it.
    Window w;
    w.showPages(2);
    w.tabletStroke({{100, 100}, {150, 101}, {200, 100}}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    const QPointF below(0.0, w.canvas->pageLayout().pageTop(1));
    w.canvas->scrollDocumentToPageNum(1);
    w.tabletStroke({below + QPointF(150, 100), below + QPointF(170, 101), below + QPointF(180, 130)}, {1, 1, 1});
    QCOMPARE(w.elements(0).size(), size_t(1));
    QCOMPARE(w.elements(1).size(), size_t(1));
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
}

void TestDragging::selectionReachingOverTheNextPageMovesFromThere()
{
    // A selection reaching over the gap is taken where it is seen, also over the next page, and
    // follows the pen from there.
    Window w;
    w.showPages(2);
    const qreal height = w.canvas->editor().document().pages.at(0).height();
    const qreal nextTop = w.canvas->pageLayout().pageTop(1);
    Stroke stroke;
    stroke.points = {QPointF(100, height - 20), QPointF(200, height + 60)};
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 1.0;
    w.canvas->editor().document().pages.edit(0).appendElement(stroke.clone());
    QVERIFY(w.canvas->editor().selectAll(0));
    w.canvas->scrollDocumentToPageNum(1);
    const QRectF box = w.canvas->editor().selection().boundingRect();
    const QPointF from(150, nextTop + 20);
    w.tablet(QEvent::TabletPress, from);
    w.tablet(QEvent::TabletMove, from + QPointF(5, 40));
    w.tablet(QEvent::TabletRelease, from + QPointF(5, 40), 0.0);
    const QInkDoc::Selection &selection = w.canvas->editor().selection();
    QCOMPARE(selection.pageNum(), size_t(1));
    const QPointF seen = w.canvas->pageLayout().toCanvas(selection.boundingRect().topLeft(), 1);
    QVERIFY(QLineF(seen, box.topLeft() + QPointF(5, 40)).length() < 0.01);
}

void TestDragging::selectionLetGoOutsideItsPageComesBack_data()
{
    QTest::addColumn<QPointF>("travel");
    QTest::newRow("right of the page") << QPointF(500, 0);
    QTest::newRow("left of the page") << QPointF(-220, 0);
    QTest::newRow("in the gap below") << QPointF(0, 565);
    QTest::newRow("past the corner") << QPointF(500, 565);
}

void TestDragging::selectionLetGoOutsideItsPageComesBack()
{
    QFETCH(QPointF, travel);
    Window w;
    w.window.resize(1400, 1000);
    w.canvas->zoomTo(1.0);
    QCoreApplication::processEvents();
    const QInkDoc::Page &page = w.canvas->editor().document().pages.at(0);
    const QPointF start(150, page.height() - 550);
    w.tabletStroke({start - QPointF(30, 0), start, start + QPointF(30, 0)}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    const QRectF box = w.canvas->editor().selection().boundingRect();
    const int steps = w.canvas->editor().undoStack().count();
    w.tablet(QEvent::TabletPress, start);
    w.tablet(QEvent::TabletMove, start + travel / 2);
    w.tablet(QEvent::TabletMove, start + travel);
    w.tablet(QEvent::TabletRelease, start + travel, 0.0);
    QVERIFY(w.canvas->editor().selection().boundingRect() != box);
    QVERIFY(selectionMeetsItsPage(w.canvas));
    // Moved and brought back in one step.
    QCOMPARE(w.canvas->editor().undoStack().count(), steps + 1);
    w.canvas->undo();
    QCOMPARE(w.canvas->editor().selection().boundingRect(), box);
}

void TestDragging::everyElementLetGoMeetsItsPage()
{
    // Not only the selection's box: of two strokes far apart, the one that left comes back too.
    Window w;
    w.tabletStroke({{100, 100}, {120, 101}, {140, 100}}, {1, 1, 1});
    w.tabletStroke({{400, 100}, {420, 101}, {440, 100}}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    w.tabletStroke({{120, 100}, {200, 100}, {420, 100}}, {1, 1, 1});
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QVERIFY(selectionMeetsItsPage(w.canvas));

    // Moved partly over the edge, it stays where it was let go.
    w.canvas->undo();
    const QPointF before = w.canvas->editor().selection().boundingRect().topLeft();
    w.tabletStroke({{120, 100}, {200, 100}, {290, 100}}, {1, 1, 1});
    QVERIFY(QLineF(w.canvas->editor().selection().boundingRect().topLeft(), before + QPointF(170, 0)).length() < 0.01);
}

void TestDragging::resizedOrRotatedSelectionMeetsItsPage()
{
    // A wide stroke at the bottom edge, and a small one at its end: stretched to the right or
    // turned, the small one leaves the page.
    Window w;
    w.tabletStroke({{100, 300}, {200, 301}, {300, 300}}, {1, 1, 1});
    w.tabletStroke({{480, 300}, {490, 301}, {500, 300}}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    QRectF box = w.canvas->editor().selection().boundingRect();
    const QPointF side(box.right() + 5, box.center().y());
    w.tabletStroke({side, side + QPointF(100, 0), side + QPointF(180, 0)}, {1, 1, 1});
    QVERIFY(w.canvas->editor().selection().boundingRect().width() > box.width() + 150);
    QVERIFY(selectionMeetsItsPage(w.canvas));
    w.canvas->undo();

    // Near the top, turned upright.
    const QPointF middle = w.canvas->editor().selection().boundingRect().center();
    const QList<QPointF> toTheTop{middle, middle - QPointF(0, 100), middle - QPointF(0, 230)};
    w.tabletStroke(toTheTop, {1, 1, 1});
    w.canvas->rotateSelection(90);
    QVERIFY(selectionMeetsItsPage(w.canvas));
    w.canvas->undo(); // the turn
    w.canvas->undo(); // the move

    // The same by the rotate handle, above the box.
    w.tabletStroke(toTheTop, {1, 1, 1});
    box = w.canvas->editor().selection().boundingRect();
    QVERIFY(box.width() > 300);
    const QPointF handle(box.center().x(), box.top() - 30);
    QVERIFY(handle.y() > 0); // on the canvas, or the pen would not meet it
    w.tabletStroke({handle, box.center() + QPointF(-100, -100), box.center() + QPointF(-150, 0)}, {1, 1, 1});
    QVERIFY(w.canvas->editor().selection().boundingRect().height() > 300);
    QVERIFY(selectionMeetsItsPage(w.canvas));
}

void TestDragging::pastedOutsideItsPageComesBack()
{
    // Two strokes far apart, dropped at the page's corner.
    Window w;
    w.tabletStroke({{100, 100}, {120, 101}, {140, 100}}, {1, 1, 1});
    w.tabletStroke({{400, 100}, {420, 101}, {440, 100}}, {1, 1, 1});
    QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
    const QInkDoc::Selection both = w.canvas->editor().selection();
    w.canvas->letGoSelection();
    w.canvas->pasteSelectionAt(both, QPointF(590, 5));
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QVERIFY(selectionMeetsItsPage(w.canvas));
}

void TestDragging::imageDroppedOutsideItsPageComesBack()
{
    // In the gap between two pages.
    Window w;
    w.showPages(2);
    const QPointF gap(300, w.canvas->pageLayout().pageTop(1) - 1);
    w.canvas->scrollDocumentToPageNum(1);
    QMimeData data;
    QImage image(4, 4, QImage::Format_RGB32);
    image.fill(Qt::red);
    data.setImageData(image);
    QApplication::sendEvent(w.canvas, dragEnter(gap, &data).get());
    QDropEvent drop(gap, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &drop);
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QVERIFY(selectionMeetsItsPage(w.canvas));
}

void TestDragging::zoomDuringADragKeepsItsStart_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::newRow("line") << Tool::LINE;
    QTest::newRow("rectangle") << Tool::RECT;
    QTest::newRow("ellipse") << Tool::ELLIPSE;
    QTest::newRow("rectangular select") << Tool::RECT_SELECT;
}

void TestDragging::zoomDuringADragKeepsItsStart()
{
    QFETCH(Tool, tool);
    Window w;
    if (tool == Tool::RECT_SELECT) {
        // Inside what is dragged over, but left of the start the zoom would move it to.
        w.tabletStroke({{202, 202}, {204, 204}, {206, 202}}, {1, 1, 1});
    }
    w.canvas->setCurrentTool(tool);
    w.mouse(QEvent::MouseButtonPress, {200, 200});
    w.mouse(QEvent::MouseMove, {260, 240});
    w.canvas->zoomTo(0.5);
    w.mouse(QEvent::MouseMove, {150, 140});
    w.mouse(QEvent::MouseButtonRelease, {150, 140});
    if (tool == Tool::RECT_SELECT) {
        QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
        return;
    }
    QCOMPARE(w.elements().size(), size_t(1));
    const QRectF box = w.stroke(0)->points.boundingRect();
    QVERIFY(QLineF(box.topLeft(), QPointF(200, 200)).length() < 1.0);
    QVERIFY(QLineF(box.bottomRight(), QPointF(300, 280)).length() < 1.0);
}

QTEST_MAIN(TestDragging)

#include "tst_dragging.moc"
