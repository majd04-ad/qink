// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for input on the canvas: pen, eraser end and pen buttons (tablet events), mouse, and
// touch, sent to a real main window so that its tools, quick menu and touch handling are wired as
// in the application.

#include "answermodals.h"
#include "app/appsettings.h"
#include "app/canvas/frameclock.h"
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/realsize.h"
#include "app/canvas/widget.h"
#include "app/input/glide.h"
#include "app/input/penbuttons.h"
#include "app/input/pointerinput.h"
#include "app/input/wheelacceleration.h"
#include "app/panels/dragpicture.h"
#include "app/panels/listgesture.h"
#include "app/panels/pagelist.h"
#include "app/panels/panellist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/dropdownbutton.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "app/ui/quickmenu.h"
#include "app/ui/realsizedialog.h"
#include "app/ui/statustext.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "dragevents.h"
#include "lookcompare.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QNativeGestureEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSlider>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTransform>
#include <QWheelEvent>
#include <QWindow>

#include <memory>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define QINK_SANITIZED
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define QINK_SANITIZED
#endif
#endif

using QInkDoc::Stroke;
using Tool = Widget::Tool;

namespace
{

// A stylus of the given end: the pen tip or the eraser end.
const QPointingDevice *stylus(QPointingDevice::PointerType end)
{
    static const QPointingDevice pen(QStringLiteral("test stylus"),
                                     1001,
                                     QInputDevice::DeviceType::Stylus,
                                     QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure,
                                     1,
                                     3);
    static const QPointingDevice eraser(QStringLiteral("test stylus eraser"),
                                        1002,
                                        QInputDevice::DeviceType::Stylus,
                                        QPointingDevice::PointerType::Eraser,
                                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure,
                                        1,
                                        3);
    return end == QPointingDevice::PointerType::Eraser ? &eraser : &pen;
}

// Records the parts of a widget that are painted.
class PaintRecorder : public QObject
{
public:
    explicit PaintRecorder(QWidget *widget)
    {
        widget->installEventFilter(this);
    }

    QRegion painted;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint) {
            painted += static_cast<QPaintEvent *>(event)->region();
        }
        return QObject::eventFilter(watched, event);
    }
};

// Whether the canvas shows ink, not paper, at a canvas position.
bool showsInk(Widget *canvas, QPointF pos)
{
    const QImage image = pictureOf(*canvas, QRect(pos.toPoint() - QPoint(1, 1), QSize(3, 3)));
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y).lightness() < 128) {
                return true;
            }
        }
    }
    return false;
}

// Clicks the button at pos, and says whether that opened a menu. A menu waits for its choice
// before the click returns: a timer that runs while it waits closes it.
bool clickOpensMenu(QToolButton *button, QPoint pos)
{
    bool opened = false;
    QTimer::singleShot(0, button, [&opened] {
        if (auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
            opened = true;
            menu->close();
        }
    });
    QTest::mouseClick(button, Qt::LeftButton, {}, pos);
    QCoreApplication::processEvents(); // where no menu opened, the timer runs here
    return opened;
}

// Where a drop-down button's arrow and icon are: the arrow lies right of the icon in a
// horizontal toolbar, below it in a vertical one.
QPoint arrowOf(const QToolButton *button, Qt::Orientation orientation)
{
    const QRect r = button->rect();
    return orientation == Qt::Horizontal ? QPoint(r.right() - 2, r.center().y()) : QPoint(r.center().x(), r.bottom() - 2);
}

QPoint iconOf(const QToolButton *button, Qt::Orientation orientation)
{
    const QRect r = button->rect();
    return orientation == Qt::Horizontal ? QPoint(r.left() + r.height() / 2, r.center().y()) : QPoint(r.center().x(), r.top() + r.width() / 2);
}

// Moves the pointer over a widget, as the window system does, and gives a style's hover animation
// time to end.
void hoverOver(QWidget *widget, QPoint pos)
{
    QHoverEvent enter(QEvent::HoverEnter, pos, widget->mapToGlobal(pos), QPointF(-1, -1));
    QCoreApplication::sendEvent(widget, &enter);
    QHoverEvent move(QEvent::HoverMove, pos, widget->mapToGlobal(pos), pos);
    QCoreApplication::sendEvent(widget, &move);
    QTest::qWait(250);
}

// The part of a widget's picture in rect, in the widget's coordinates.
QImage part(QWidget *widget, QRect rect)
{
    const QImage image = widget->grab().toImage();
    const qreal scale = image.devicePixelRatio();
    return image.copy(QRectF(QRectF(rect).topLeft() * scale, QRectF(rect).size() * scale).toRect());
}

// A turn of the mouse wheel over the canvas at a canvas position, by notches (down is negative).
void wheel(Widget *canvas, QPointF pos, int notches, Qt::KeyboardModifiers modifiers)
{
    QWheelEvent event(onWidget(*canvas, pos), canvas->toGlobal(pos), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &event);
}

struct Window {
    MainWindow window;
    Widget *canvas;

    Window()
        : canvas(window.findChild<Widget *>())
    {
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        canvas->zoomTo(1.0); // canvas positions are page 0's positions
        canvas->setCurrentTool(Tool::PEN);
    }

    QAbstractScrollArea *scrollArea()
    {
        return canvas->scrollArea();
    }

    // A document of blank pages in place of the window's one.
    void showPages(int count)
    {
        QInkDoc::Document document;
        document.pages.clear();
        for (int i = 0; i < count; ++i) {
            document.pages.push_back(QInkDoc::Page());
        }
        canvas->setDocument(document);
        canvas->zoomTo(1.0);
        QCoreApplication::processEvents();
    }

    // The page position in the middle of the view.
    QPointF middleOfView()
    {
        QWidget *viewport = scrollArea()->viewport();
        const QPointF canvasPos = canvas->fromView(viewport->rect().center());
        const QInkDoc::PageLayout layout = canvas->pageLayout();
        return layout.toPage(canvasPos, layout.pageAt(canvasPos.y()));
    }

    auto elements(size_t pageNum = 0)
    {
        return canvas->editor().document().pages.at(pageNum).elements();
    }

    const Stroke *stroke(size_t index)
    {
        return dynamic_cast<const Stroke *>(elements().at(index).get());
    }

    // Sends a tablet event of the given end at a canvas position.
    void tablet(QEvent::Type type,
                QPointF pos,
                qreal pressure = 1.0,
                QPointingDevice::PointerType end = QPointingDevice::PointerType::Pen,
                Qt::MouseButton button = Qt::LeftButton,
                Qt::MouseButtons held = Qt::NoButton) // other buttons down all along, such as a side button
    {
        const Qt::MouseButtons buttons = (type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(button)) | held;
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : button;
        QTabletEvent event(type, stylus(end), onWidget(*canvas, pos), canvas->toGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(canvas, &event);
    }

    // A pen (or eraser) stroke through canvas positions, each with its pressure.
    void tabletStroke(const QList<QPointF> &path, const QList<qreal> &pressures, QPointingDevice::PointerType end = QPointingDevice::PointerType::Pen)
    {
        tablet(QEvent::TabletPress, path.first(), pressures.first(), end);
        for (qsizetype i = 1; i < path.size(); ++i) {
            tablet(QEvent::TabletMove, path.at(i), pressures.at(i), end);
        }
        tablet(QEvent::TabletRelease, path.last(), 0.0, end);
    }

    void mouse(QEvent::Type type, QPointF pos, Qt::MouseButton button = Qt::LeftButton)
    {
        const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : button;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(button);
        QMouseEvent event(type, onWidget(*canvas, pos), canvas->toGlobal(pos), changed, buttons, Qt::NoModifier);
        QApplication::sendEvent(canvas, &event);
    }

    void mouseStroke(const QList<QPointF> &path)
    {
        mouse(QEvent::MouseButtonPress, path.first());
        for (qsizetype i = 1; i < path.size(); ++i) {
            mouse(QEvent::MouseMove, path.at(i));
        }
        mouse(QEvent::MouseButtonRelease, path.last());
    }

    // The pen comes near the screen or leaves it, as the system tells the application.
    static void proximity(bool near)
    {
        QTabletEvent event(near ? QEvent::TabletEnterProximity : QEvent::TabletLeaveProximity,
                           stylus(QPointingDevice::PointerType::Pen),
                           QPointF(),
                           QPointF(),
                           0,
                           0,
                           0,
                           0,
                           0,
                           0,
                           Qt::NoModifier,
                           Qt::NoButton,
                           Qt::NoButton);
        QApplication::sendEvent(qApp, &event);
    }

    // The canvas's glides, the end of a zoom and taps keep to this clock, in milliseconds, which the
    // test moves on.
    qint64 now = 0;
    void useTestClock()
    {
        canvas->setClockForTests([this] {
            return now;
        });
    }

    // One finger lands in the viewport at from, moves by step every interval milliseconds count
    // times, and lifts where it is rest milliseconds after its last move.
    void fingerDrag(QPointingDevice *screen, QPoint from, QPoint step, int count, int interval = 10, int rest = 0)
    {
        QWidget *viewport = scrollArea()->viewport();
        QTest::touchEvent(viewport, screen).press(0, from, viewport);
        QPoint at = from;
        for (int i = 0; i < count; ++i) {
            now += interval;
            at += step;
            QTest::touchEvent(viewport, screen).move(0, at, viewport);
        }
        now += rest;
        QTest::touchEvent(viewport, screen).release(0, at, viewport);
    }

    // A quick flick of one finger upwards, 100 pixels in 50 ms (2000 pixels a second), which
    // glides 1000 pixels further.
    void flickUp(QPointingDevice *screen)
    {
        fingerDrag(screen, QPoint(300, 400), QPoint(0, -20), 5);
    }

    // Moves the test clock on by ms and waits for the glide to end there.
    void glideOn(qint64 ms = 3000)
    {
        now += ms;
        QTRY_VERIFY(!canvas->isGliding());
    }

    QScrollBar *verticalScrollBar()
    {
        return canvas->scrollArea()->verticalScrollBar();
    }

    // The window's action with this text, such as the toolbar's "Eraser".
    QAction *action(const QString &text)
    {
        for (QAction *action : window.findChildren<QAction *>()) {
            if (action->text() == text) {
                return action;
            }
        }
        return nullptr;
    }

    // The toolbar button that holds an action in its menu, such as the eraser button.
    QToolButton *menuButton(QAction *action)
    {
        for (QToolButton *button : window.findChildren<QToolButton *>()) {
            if (button->popupMode() == QToolButton::MenuButtonPopup && button->actions().contains(action)) {
                return button;
            }
        }
        return nullptr;
    }

    // The texts of those of these actions that are checked, such as the one tool the toolbar shows
    // as chosen.
    QString checked(const QStringList &texts)
    {
        QStringList checked;
        for (const QString &text : texts) {
            QAction *textAction = action(text);
            if (textAction && textAction->isChecked()) {
                checked.append(text);
            }
        }
        return checked.join(QStringLiteral(", "));
    }

    QString checkedTool()
    {
        return checked({"Pen",
                        "Highlighter",
                        "Line",
                        "Arrow",
                        "Double Arrow",
                        "Rectangle",
                        "Square",
                        "Ellipse",
                        "Circle",
                        "Triangle",
                        "Right Triangle",
                        "Polygon",
                        "Axes",
                        "Text",
                        "Eraser",
                        "Stroke Eraser",
                        "Select",
                        "Rectangular Select",
                        "Hand"});
    }

    // Whether the status bar shows this text in one of its labels.
    bool statusShows(const QString &text)
    {
        for (QLabel *label : window.statusBar()->findChildren<QLabel *>()) {
            if (label->text() == text) {
                return true;
            }
        }
        return false;
    }

    // Opens the quick menu with the pen's side button.
    QuickMenu *openQuickMenu()
    {
        tablet(QEvent::TabletPress, {300, 300}, 0.5, QPointingDevice::PointerType::Pen, Qt::RightButton);
        tablet(QEvent::TabletRelease, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::RightButton);
        return window.findChild<QuickMenu *>();
    }
};

}

class TestInput : public QObject
{
    Q_OBJECT

private slots:
    void listGesturePenTapsAndDragsAtOnce();
    void listGestureMouseDragsAtOnce();
    void listGestureFingerScrollsWhenQuick();
    void listGestureFingerTapsWhenQuick();
    void listGestureFingerDragsAfterHold();
    void listGestureFingerHoldWithoutMoveIsMenu();
    void listGestureCancelDoesNothing();
    void panelListReadsPenMouseAndFinger();
    void sidePanelRememberedWithTheWindow();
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
    void sweepingOverTheSavedTabDoesNotSwitch();
    void selectionDraggedOutGoesBackExactly();
    void dragOfASelectionIsShownThenDone_data();
    void dragOfASelectionIsShownThenDone();
    void selectionLetGoKeepsNoPicture();
    void pageMenuActsOnThatPage();
    void panelListIgnoresEraserAndFingersNearThePen();
    void initTestCase();
    void init();
    void strokeEndsWhereThePenLifts();
    void penDrawsWithPressure();
    void penWithoutPressureDrawsAtFullWidth();
    void pressureSwitchedDuringAStrokeChangesTheNextStroke();
    void pressureActionSwitchesPressure();
    void pressureIsRememberedBetweenWindows();
    void pressureChoiceOutlivesAnotherWindowClosing();
    void pressureSwitchedInOneWindowIsSwitchedInEvery();
    void showingAWindowAgainKeepsItsPressure();
    void highlighterDrawsSeeThroughStrokesOfOneWidth();
    void highlighterStaysOnItsPage();
    void highlighterIsEvenWhereItCrossesItself();
    void highlighterLooksWhileDrawnAsAfterwards();
    void highlighterLeavesNothingOfTheLastHighlight();
    void highlighterTooShortToSeeIsADot();
    void secondPressOfADoubleClickDraws();
    void lightDotIsDrawnAndUndoneWhole();
    void lightDotStaysWholeBesideAnUndoneStroke();
    void penTapWithTheSelectToolSelects_data();
    void penTapWithTheSelectToolSelects();
    void smallDragWithTheSelectToolIsNoTap();
    void tapWithAShapeToolAddsNothing_data();
    void tapWithAShapeToolAddsNothing();
    void shapeOfNoSizeAddsNothing();
    void smallShapeIsDrawn();
    void polygonCornerTappedTwiceIsOneCorner();
    void shortStrokesZoomedInStayStrokes_data();
    void shortStrokesZoomedInStayStrokes();
    void pageRemovedWhileDrawingEndsTheStrokeFirst_data();
    void pageRemovedWhileDrawingEndsTheStrokeFirst();
    void shapeLetGoOnAPageOutOfViewGoesOntoIt();
    void toolsWithAnOverlayGoDownWithoutAPause_data();
    void toolsWithAnOverlayGoDownWithoutAPause();
    void shapeRepaintsOnlyWhatChangesAsItIsDragged();
    void shapeDraggedAcrossAZoomShowsWholeOnItsPage();
    void shapeLeavesNothingWhereItWas_data();
    void shapeLeavesNothingWhereItWas();
    void overlayIsReadyWhileAToolThatUsesItIsChosen();
    void emptyOverlayTakesMemoryOnlyAsItIsDrawnOn();
    void overlayClearsOnlyThePartsDrawnOn();
    void highlighterStartedBetweenPagesDrawsOnThePageItReaches();
    void zoomWhileHighlightingKeepsTheHighlight();
    void penRepaintsAsItMoves();
    void zoomStepsShowAtOnceAndSharpenOnce();
    void zoomKeepsTheMiddleOfTheViewInPlace();
    void zoomShowsPagesComingIntoViewAsPaper();
    void zoomWhileDrawingKeepsTheInk();
    void smallRepaintShowsLaterPagesInPlace();
    void penRightAfterAZoomStepDrawsWhereItTouches();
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
    void pointerInputTurnsTabletEventsIntoPhases();
    void pointerInputLeavesOutTheMouseWhileThePenIsDown();
    void pointerInputLeavesOutTheMouseWhileThePenIsNear();
    void pointerInputLeavesOutTheMouseAFingerMade();
    void pointerInputPinchesOnlyWithTwoFingers();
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
    void oneFingerScrolls();
    void twoFingersScroll();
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
    void ctrlWheelZoomsAroundThePointer();
    void ctrlWheelZoomsTheWayTheSystemScrolls();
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
    void touchpadPinchZoomsAroundIt();
    void pinchApartZoomsIn();
    void pinchTogetherZoomsOut();
    void pinchDrawsSharpWhenFingersLift();
    void pinchThenOneFingerScrolls();
    void pinchStopsAtTheZoomLimits();
    void pinchSurvivesAThirdFinger();
    void pressBesideThePagesDoesNothing_data();
    void pressBesideThePagesDoesNothing();
    void strokeGoesOnBesideThePages();
    void hoveringKeepsTheCursor();
    void ctrlWheelBesideThePagesZooms();
    void touchpadPinchBesideThePagesZooms();
    void pinchBesideThePagesZooms();
    void pinchAcrossThePageEdgeZooms();
    void twoFingersScrollBesideThePages();
    void slowFingerScrollsAllTheWay();
    void slowTwoFingerDragScrollsAllTheWay();
    void slowPinchKeepsThePageUnderTheFingers();
    void pinchLeavesALetGoSelectionAlone();
    void shownSelectionIsDrawnSharpWhenTheZoomSettles();
    void touchIsIgnoredWhileThePenIsNear();
    void oneFingerOnTheRulerMovesIt();
    void twoFingersOnTheRulerTurnIt();
    void touchBesideTheRulerScrolls();
    void touchOnTheRulerWhileThePenIsNearDoesNothing();
    void rulerDragStopsWhenThePenComesNear();
    void thirdFingerStopsTheTurn();
    void wobblyStrokeAlongTheEdgeComesOutStraight();
    void oneCentimetreOnTheRulerIsOneOnThePage_data();
    void oneCentimetreOnTheRulerIsOneOnThePage();
    void zoomWhileDrawingAlongTheEdgeKeepsToIt();
    void pageAddedWhileDraggingTheRulerKeepsItOnItsPage();
    void pageRemovedWhileDraggingTheRulerKeepsItOnItsPage();
    void fingerOnTheRulerOverTheDeskMovesIt();
    void pressAndHoldLendsTheEraserWhereThePenIs();
    void mouseOnTheRulerReachesTheCanvas();
    void penOnTheRulerReachesTheCanvas();
    void highlighterSnapsToo();
    void strokeAwayFromTheEdgeIsUnchanged_data();
    void strokeAwayFromTheEdgeIsUnchanged();
    void strokeStartedNearTheEdgeStaysOnItWhenItWandersOff();
    void otherToolsDoNotSnap_data();
    void otherToolsDoNotSnap();
    void hiddenRulerDoesNotSnap();
    void holdOnTheEdgeLeavesTheNextStrokeFree();
    void rulerPutAwayUnderAFingerThenLifted();
    void lostReleaseAlongTheEdgeLeavesTheNextPressFree();
    void touchIsIgnoredWhileThePenIsDown();
    void pinchIsIgnoredWhileThePenIsDown();
    void touchStopsWhenThePenComesNear();
    void touchStartedWhileThePenWasNearStaysIgnored();
    void fingerJoiningAnIgnoredTouchIsIgnored();
    void textToolEditsTextItTouches();
    void textToolEditsTheTopmostText();
    void textEditorTakesKeyboardInput();
    void fingerTapOpensTextWithTheTextTool();
    void fingerTapOnTextOpensIt();
    void fingerTapWithOtherToolsDoesNothing();
    void fingerDragDoesNotOpenText();
    void fingerTapWhileEditingEndsTheText();
    void fingerTapsOpenAndEndTextInTurn();
    void fingerTapIsIgnoredWhileThePenIsNear();
    void pointerInputTapIsQuickAndStill();
    void fingerTapInsideTheTextMovesTheCursor();
    void penInsideTheTextIsTheEditors();
    void fingerTapThatScrollsOpensTextWhereItLifts();
    void pinchLiftedOneFingerAtATimeIsNoTap();
    void secondFingerOnItsOwnIsNoTap();
    void fingerTapBegunWhileThePenWasNearStaysIgnored();
    void temporaryToolsShowAndGiveTheToolBack_data();
    void temporaryToolsShowAndGiveTheToolBack();
    void temporaryEraserShowsOnTheEraserButton();
    void panningKeepsTheSelection_data();
    void panningKeepsTheSelection();
    void otherButtonsDuringAStrokeChangeNothing();
    void toolActionsChooseTheTool();
    void choosingAToolFinishesTheText();
    void choosingAToolEndsAStrokeWhoseReleaseWasLost();
    void pressAfterALostReleaseStartsANewStroke();
    void gesturesTellWhatHappensInOrder_data();
    void gesturesTellWhatHappensInOrder();
    void penActionsSetThePen();
    void penActionsChangeTheSelection();
    void shortcutsWorkWithoutMenuBarAndToolBars();
    void highlighterShortcutIsEight();
    void verticalToolBarsAreAsWideAsHorizontalOnesAreHigh();
    void dropDownButtonsOpenTheirListFromTheArrowOnly_data();
    void dropDownButtonsOpenTheirListFromTheArrowOnly();
    void patternButtonShowsAndAppliesTheLastPattern();
    void dropDownButtonLightsOnlyThePartUnderThePointer();
    void dropDownButtonIsUnlitAfterItsListCloses();
    void windowHoldsEveryShortcut();
    void manualListsEveryShortcut();
    void shapesButtonShowsTheShapeUsedLast();
    void keyTwoChoosesLineAtFirst();
    void toolsMenuHasTheShapesInASubmenu();
    void fillIsChosenOnceForAllShapesMenus();
    void fillChosenIsKept();
    void fillIsOneChoiceForEveryWindow();
    void editActionsFollowTheSelection();
    void statusBarFollowsTheCanvas();
    void textBeingTypedIsUnsaved();
    void statusBarFitsANarrowWindow_data();
    void statusBarFitsANarrowWindow();
    void statusBarStaysPutAsNumbersChange();
    void statusBarKeepsUp();
    void paperIsNamed_data();
    void paperIsNamed();
    void widthIsNamed();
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
    void realSizeIsOneHundredPercent();
    void zoomShownFollowsTheScreen();
    void calibrationDialogMeasuresTenCentimetres();
    void calibrationShowsInEveryWindow();
    void toolDetailsShowWhatChangesTheDrawing_data();
    void toolDetailsShowWhatChangesTheDrawing();
    void quickMenuChoosesTools();
    void quickMenuSwitchesPressure();
    void quickMenuChoosesColors();

private:
    // Whether a press's hold time is over: its timer fired, or the press stopped it. The tests wait
    // for the timer rather than for a time of their own, as on macOS a test process, with no window
    // on screen, has its timers fire late: CI saw them more than 100 ms behind.
    static bool holdTimeOver(const QTimer &timer);
    static bool holdTimeOver(const Widget *canvas);
    static bool holdTimeOver(const ListGesture &gesture);
    static bool holdTimeOver(PanelList *list);
};

namespace
{

const QStringList colorTexts = {"black", "red", "green", "blue", "gray", "lightblue", "lightgreen", "magenta", "orange", "yellow", "white"};
const QStringList widthTexts = {"Very Fine", "Fine", "Medium", "Thick", "Very Thick"};
const QStringList patternTexts = {"solid line", "dash line", "dash dot line", "dot line"};
const QStringList cursorTexts = {"Pencil Cursor", "Dot Cursor"};

}

bool TestInput::holdTimeOver(const QTimer &timer)
{
    return QTest::qWaitFor(
        [&timer] {
            return !timer.isActive();
        },
        10000);
}

bool TestInput::holdTimeOver(const Widget *canvas)
{
    return holdTimeOver(canvas->m_gestures.m_holdTimer);
}

bool TestInput::holdTimeOver(const ListGesture &gesture)
{
    return holdTimeOver(gesture.m_holdTimer);
}

bool TestInput::holdTimeOver(PanelList *list)
{
    return holdTimeOver(list->gesture());
}

void TestInput::initTestCase()
{
    // Keeps settings away from the user's real configuration.
    QStandardPaths::setTestModeEnabled(true);
    // Recovery copies of the windows made here go into a folder of this run's own.
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    // Pages drawn at once when asked for, as these tests look at them straight after: drawing
    // them on worker threads is tested in tst_drawing.
    PageDrawQueue::setThreaded(false);
}

void TestInput::init()
{
    // Each test starts with the settings a new user has, whatever an earlier test or run left.
    AppSettings().remove(QStringLiteral("pressure"));
    AppSettings().remove(QStringLiteral("realSizeCalibration"));
}

void TestInput::strokeEndsWhereThePenLifts()
{
    // The pen moves on between its last move event and its lift: the stroke goes on to there.
    Window w;
    w.canvas->setPenColor(Qt::black);
    w.canvas->setPenWidth(4.0);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {120, 100});
    w.tablet(QEvent::TabletMove, {140, 100});
    w.tablet(QEvent::TabletRelease, {180, 100}, 0.0);
    QCOMPARE(w.elements().size(), size_t(1));
    const QPointF end = w.stroke(0)->points.last();
    QVERIFY2(QLineF(end, QPointF(180, 100)).length() < 0.01, qPrintable(QStringLiteral("ends at %1, %2").arg(end.x()).arg(end.y())));
    QVERIFY(showsInk(w.canvas, {150, 100}));
}

void TestInput::penDrawsWithPressure()
{
    // The pen draws one stroke through the points it touches. Its pressure (0 to 1) makes the line
    // up to 1.25 times the pen width.
    Window w;
    w.tabletStroke({{100, 100}, {150, 120}, {200, 140}}, {0.2, 0.6, 1.0});

    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke);
    QCOMPARE(stroke->points.first(), QPointF(100, 100));
    QCOMPARE(stroke->points.last(), QPointF(200, 140));
    QCOMPARE(stroke->pressures.size(), stroke->points.size());
    QCOMPARE(stroke->pressures.first(), 0.2 * 1.25);
    QCOMPARE(stroke->pressures.at(1), 0.6 * 1.25);
    QCOMPARE(w.canvas->editor().undoStack().count(), 1);
}

void TestInput::penWithoutPressureDrawsAtFullWidth()
{
    // With pressure off, every point of a pen stroke has the mouse's pressure: the pen's own width.
    Window w;
    w.canvas->setPressureEnabled(false);
    w.tabletStroke({{100, 100}, {150, 120}, {200, 140}}, {0.2, 0.6, 1.0});
    QCOMPARE(w.elements().size(), size_t(1));
    for (const qreal pressure : w.stroke(0)->pressures) {
        QCOMPARE(pressure, 1.0);
    }
}

void TestInput::pressureSwitchedDuringAStrokeChangesTheNextStroke()
{
    // The stroke under way keeps the pressure it started with; the next one has none.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 100}, 0.2);
    w.canvas->setPressureEnabled(false);
    w.tablet(QEvent::TabletMove, {150, 120}, 0.6);
    w.tablet(QEvent::TabletRelease, {150, 120}, 0.0);
    QCOMPARE(w.stroke(0)->pressures.first(), 0.2 * 1.25);
    w.tabletStroke({{100, 200}, {150, 220}}, {0.2, 0.6});
    QCOMPARE(w.stroke(1)->pressures.first(), 1.0);
}

void TestInput::pressureActionSwitchesPressure()
{
    Window w;
    QAction *pressure = w.window.findChild<QAction *>(QStringLiteral("pressureAction"));
    QVERIFY(pressure);
    QVERIFY(pressure->isChecked());
    pressure->trigger();
    QVERIFY(!w.canvas->pressureEnabled());
    QVERIFY(!pressure->isChecked());
    pressure->trigger(); // and back on
    QVERIFY(w.canvas->pressureEnabled());
}

void TestInput::pressureIsRememberedBetweenWindows()
{
    {
        Window w;
        w.window.findChild<QAction *>(QStringLiteral("pressureAction"))->trigger();
        QVERIFY(w.window.close());
    }
    Window again;
    QVERIFY(!again.canvas->pressureEnabled());
    QVERIFY(!again.window.findChild<QAction *>(QStringLiteral("pressureAction"))->isChecked());
    QVERIFY(again.window.close());
}

void TestInput::pressureChoiceOutlivesAnotherWindowClosing()
{
    // The choice is kept when made: a window opened before it, closed after it, does not undo it.
    {
        Window first;
        Window second;
        second.window.findChild<QAction *>(QStringLiteral("pressureAction"))->trigger();
        QVERIFY(second.window.close());
        QVERIFY(first.window.close());
    }
    Window again;
    QVERIFY(!again.canvas->pressureEnabled());
}

void TestInput::pressureSwitchedInOneWindowIsSwitchedInEvery()
{
    // Pressure is one choice for the whole application, as the setting it is kept in.
    Window first;
    Window second;
    second.window.findChild<QAction *>(QStringLiteral("pressureAction"))->trigger();
    QVERIFY(!first.canvas->pressureEnabled());
    QVERIFY(!first.window.findChild<QAction *>(QStringLiteral("pressureAction"))->isChecked());
    second.window.findChild<QAction *>(QStringLiteral("pressureAction"))->trigger();
    QVERIFY(first.canvas->pressureEnabled());
    QVERIFY(first.window.findChild<QAction *>(QStringLiteral("pressureAction"))->isChecked());
}

void TestInput::showingAWindowAgainKeepsItsPressure()
{
    // A window takes the saved choice when it is made, not each time it is shown: the setting may
    // have been saved since by another QInk.
    Window w;
    QAction *pressure = w.window.findChild<QAction *>(QStringLiteral("pressureAction"));
    pressure->trigger();
    AppSettings().setValue(QStringLiteral("pressure"), true);
    w.window.hide();
    w.window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w.window));
    QVERIFY(!w.canvas->pressureEnabled());
    QVERIFY(!pressure->isChecked());
}

void TestInput::highlighterDrawsSeeThroughStrokesOfOneWidth()
{
    // The pen's colour, half see-through, six times the pen's width, solid, without pressure.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    w.tabletStroke({{100, 100}, {150, 120}, {200, 140}}, {0.2, 0.6, 1.0});
    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke);
    QCOMPARE(stroke->color.alpha(), 0x7f);
    QCOMPARE(QColor(stroke->color.red(), stroke->color.green(), stroke->color.blue()), w.canvas->penStyle().color);
    QCOMPARE(stroke->penWidth, w.canvas->penStyle().width * 6.0);
    QCOMPARE(stroke->pattern, QInkDoc::solidLinePattern);
    QCOMPARE(stroke->points.size(), 3);
    for (const qreal pressure : stroke->pressures) {
        QCOMPARE(pressure, 1.0);
    }
}

void TestInput::highlighterStaysOnItsPage()
{
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    w.tabletStroke({layout.toCanvas(QPointF(500, 100), 0), layout.toCanvas(QPointF(700, 100), 0)}, {1.0, 1.0});
    QCOMPARE(w.stroke(0)->points.last().x(), w.canvas->editor().document().pages.at(0).width());
}

void TestInput::highlighterIsEvenWhereItCrossesItself()
{
    // While drawing and after: the colour where the stroke crosses itself is the colour elsewhere.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    const auto at = [&](qreal x, qreal y) {
        return layout.toCanvas(QPointF(x, y), 0);
    };
    const auto colourAt = [&](QPointF pos) {
        return pictureOf(*w.canvas, QRect(pos.toPoint(), QSize(1, 1))).pixelColor(0, 0);
    };
    const QColor paper = colourAt(at(150, 150));
    w.tablet(QEvent::TabletPress, at(100, 100));
    for (const QPointF p : {QPointF(200, 200), QPointF(200, 100), QPointF(100, 200)}) {
        w.tablet(QEvent::TabletMove, at(p.x(), p.y()));
    }
    QVERIFY(colourAt(at(125, 125)) != paper);
    QVERIFY(colourAt(at(125, 125)) != w.canvas->penStyle().color); // see-through
    QCOMPARE(colourAt(at(150, 150)), colourAt(at(125, 125)));
    const QColor whileDrawing = colourAt(at(125, 125));
    w.tablet(QEvent::TabletRelease, at(100, 200), 0.0);
    QCOMPARE(colourAt(at(150, 150)), colourAt(at(125, 125)));
    QCOMPARE(colourAt(at(125, 125)), whileDrawing); // the same as drawn once, from the document
}

void TestInput::highlighterLooksWhileDrawnAsAfterwards()
{
    // Every pixel of a highlight being drawn, as many small moves that turn back over themselves,
    // is the pixel the document draws once the pen is lifted: no seams where the moves meet, at any
    // display scale (ctest runs these tests at 125% too). While drawing, only the outline near each
    // move is drawn, so its edges are cut differently from the whole stroke's outline drawn
    // afterwards, and antialiasing may round a pixel a level or two apart; a seam, the see-through
    // ink laid twice, is tens of levels.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    const auto at = [&](qreal x, qreal y) {
        return layout.toCanvas(QPointF(x, y), 0);
    };
    const auto scribble = [&](int i) {
        return at(100 + 60 * std::sin(i / 9.0) + i * 0.4, 150 + 50 * std::sin(i / 13.0));
    };
    w.tablet(QEvent::TabletPress, scribble(0));
    for (int i = 1; i <= 240; ++i) {
        w.tablet(QEvent::TabletMove, scribble(i));
    }
    const QRect area = QRectF(at(40, 80), at(260, 220)).toAlignedRect();
    const QImage whileDrawing = pictureOf(*w.canvas, area);
    w.tablet(QEvent::TabletRelease, scribble(240), 0.0);
    QCOMPARE(pixelsApart(pictureOf(*w.canvas, area), whileDrawing, 2), qint64(0));
}

void TestInput::pageRemovedWhileDrawingEndsTheStrokeFirst_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("pen") << Tool::PEN;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER;
    QTest::newRow("rectangle") << Tool::RECT;
}

void TestInput::pageRemovedWhileDrawingEndsTheStrokeFirst()
{
    // Removing the page drawn on, by its shortcut while the pen is down, ends the stroke first: it
    // goes onto the page, and comes back with it on undo. The pen's next moves draw nothing.
    QFETCH(Tool, tool);
    Window w;
    w.showPages(2);
    w.canvas->setCurrentTool(tool);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    w.scrollArea()->verticalScrollBar()->setValue(qRound(layout.toCanvas(QPointF(0.0, 0.0), 1).y()));
    QCoreApplication::processEvents();
    QCOMPARE(w.canvas->currentPage(), size_t(1));

    w.tablet(QEvent::TabletPress, layout.toCanvas(QPointF(100.0, 100.0), 1));
    w.tablet(QEvent::TabletMove, layout.toCanvas(QPointF(200.0, 150.0), 1));
    w.canvas->pageRemove();
    QCOMPARE(w.canvas->editor().document().pages.size(), size_t(1));
    w.tablet(QEvent::TabletMove, layout.toCanvas(QPointF(250.0, 200.0), 1));
    w.tablet(QEvent::TabletRelease, layout.toCanvas(QPointF(250.0, 200.0), 1), 0.0);
    QCOMPARE(w.elements(0).size(), size_t(0));

    w.canvas->undo();
    QCOMPARE(w.canvas->editor().document().pages.size(), size_t(2));
    QCOMPARE(w.elements(1).size(), size_t(1));
}

void TestInput::shapeLetGoOnAPageOutOfViewGoesOntoIt()
{
    // A shape whose page has been scrolled out of view while it was dragged goes onto the page
    // when the pen is lifted, which shows it when it comes into view; nothing is painted meanwhile
    // on the page's buffer, which is empty while the page is out of view.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("QPainter")));
    Window w;
    w.showPages(3);
    w.canvas->setCurrentTool(Tool::RECT);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {200, 200});
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    w.scrollArea()->verticalScrollBar()->setValue(qRound(layout.toCanvas(QPointF(0.0, 0.0), 2).y()));
    QCoreApplication::processEvents();
    QVERIFY(w.canvas->renderer().buffers().at(0).isNull());
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    QCOMPARE(w.elements(0).size(), size_t(1));
}

void TestInput::highlighterTooShortToSeeIsADot()
{
    // As with the pen: a stroke shorter than a page unit is kept as a dot, one point.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    w.tabletStroke({{100.0, 100.0}, {100.3, 100.2}, {100.5, 100.4}}, {1.0, 1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.size(), 1);
    QCOMPARE(w.stroke(0)->pressures.size(), 1);
}

void TestInput::secondPressOfADoubleClickDraws()
{
    // Qt sends the second press of two quick ones as a double click only. Sent to the window, so
    // that Qt makes it one.
    Window w;
    QTest::mouseDClick(w.window.windowHandle(), Qt::LeftButton, Qt::NoModifier, w.window.mapFromGlobal(w.canvas->toGlobal(QPoint(200, 200))).toPoint());
    QCOMPARE(w.elements().size(), size_t(2)); // a dot each
    // What follows the second press is a stroke like any other.
    w.mouse(QEvent::MouseButtonDblClick, {200, 200});
    w.mouse(QEvent::MouseMove, {240, 220});
    w.mouse(QEvent::MouseButtonRelease, {280, 240});
    QCOMPARE(w.elements().size(), size_t(3));
    QCOMPARE(w.stroke(2)->points.last(), QPointF(280, 240));
}

void TestInput::lightDotIsDrawnAndUndoneWhole()
{
    // A dot is as wide as the pen, however lightly it was tapped, and undone nothing of it stays.
    Window w;
    w.canvas->setPenColor(Qt::black);
    w.canvas->setPenWidth(16.0);
    w.tabletStroke({{300, 300}}, {0.1});
    QCOMPARE(w.elements().size(), size_t(1));
    QVERIFY(showsInk(w.canvas, {306, 300}));
    w.canvas->undo();
    QCOMPARE(w.elements().size(), size_t(0));
    QVERIFY(!showsInk(w.canvas, {300, 300}));
    QVERIFY(!showsInk(w.canvas, {306, 300}));
}

void TestInput::lightDotStaysWholeBesideAnUndoneStroke()
{
    // Drawing the region of a stroke beside it again leaves the dot whole.
    Window w;
    w.canvas->setPenColor(Qt::black);
    w.canvas->setPenWidth(16.0);
    w.tabletStroke({{300, 300}}, {0.1});
    w.canvas->setPenWidth(1.0);
    w.tabletStroke({{306, 250}, {306, 300}, {306, 350}}, {1.0, 1.0, 1.0});
    w.canvas->undo();
    QCOMPARE(w.elements().size(), size_t(1));
    QVERIFY(showsInk(w.canvas, {306, 300}));
}

void TestInput::penTapWithTheSelectToolSelects_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<qreal>("zoom");
    QTest::addColumn<QList<QPointF>>("moves"); // from where the pen went down
    const QList<std::pair<Tool, const char *>> tools = {{Tool::SELECT, "lasso"}, {Tool::RECT_SELECT, "rectangle"}};
    for (const auto &[tool, name] : tools) {
        QTest::addRow("%s, no move", name) << tool << 1.0 << QList<QPointF>{};
        QTest::addRow("%s, moves at the same place", name) << tool << 1.0 << QList<QPointF>{{0, 0}, {0, 0}, {0, 0}};
        QTest::addRow("%s, tremor", name) << tool << 1.0 << QList<QPointF>{{0.3, 0.2}, {0.4, -0.2}, {-0.1, -0.1}};
        QTest::addRow("%s, tremor the other way round", name) << tool << 1.0 << QList<QPointF>{{-0.1, -0.1}, {0.4, -0.2}, {0.3, 0.2}};
        QTest::addRow("%s, tremor of three pixels", name) << tool << 1.0 << QList<QPointF>{{1, 2}, {3, 2}, {2, 0}};
        QTest::addRow("%s, tremor zoomed out", name) << tool << 0.5 << QList<QPointF>{{1, 2}, {3, 2}, {2, 0}};
        QTest::addRow("%s, tremor zoomed in", name) << tool << 3.0 << QList<QPointF>{{1, 2}, {3, 2}, {2, 0}};
    }
}

void TestInput::penTapWithTheSelectToolSelects()
{
    // A tap on a stroke selects it, though the pen trembles as it is put down.
    QFETCH(Tool, tool);
    QFETCH(qreal, zoom);
    QFETCH(QList<QPointF>, moves);
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    w.canvas->zoomTo(zoom);
    w.canvas->setCurrentTool(tool);
    const QPointF pos = w.canvas->pageLayout().toCanvas({150, 200}, 0);
    QList<QPointF> path = {pos};
    for (const QPointF &move : std::as_const(moves)) {
        path.append(pos + move);
    }
    w.tabletStroke(path, QList<qreal>(path.size(), 1.0));
    QCOMPARE(w.canvas->currentState(), CanvasState::SELECTED);
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
}

void TestInput::smallDragWithTheSelectToolIsNoTap()
{
    // A rectangle of a few pixels, beside a stroke that a tap there would select.
    Window w;
    w.tabletStroke({{100, 200}, {200, 200}}, {1.0, 1.0});
    for (const Tool tool : {Tool::SELECT, Tool::RECT_SELECT}) {
        w.canvas->setCurrentTool(tool);
        w.tabletStroke({{150, 206}, {152, 206}, {155, 208}, {156, 209}}, {1.0, 1.0, 1.0, 1.0});
        w.tabletStroke({{150, 206}, {150, 210}, {156, 210}}, {1.0, 1.0, 1.0});
        QCOMPARE(w.canvas->currentState(), CanvasState::IDLE);
    }
}

void TestInput::tapWithAShapeToolAddsNothing_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("line") << Tool::LINE;
    QTest::newRow("arrow") << Tool::ARROW;
    QTest::newRow("double arrow") << Tool::DOUBLE_ARROW;
    QTest::newRow("rectangle") << Tool::RECT;
    QTest::newRow("square") << Tool::SQUARE;
    QTest::newRow("ellipse") << Tool::ELLIPSE;
    QTest::newRow("circle") << Tool::CIRCLE;
    QTest::newRow("triangle") << Tool::TRIANGLE;
    QTest::newRow("right triangle") << Tool::RIGHT_TRIANGLE;
    QTest::newRow("polygon") << Tool::POLYGON;
    QTest::newRow("axes") << Tool::AXES;
}

void TestInput::tapWithAShapeToolAddsNothing()
{
    // A tap, still or trembling, or a drag back to where it began: no speck, and nothing to undo.
    QFETCH(Tool, tool);
    Window w;
    w.canvas->setPenColor(Qt::black);
    w.canvas->setCurrentTool(tool);
    const QRect area(150, 150, 200, 200);
    const QImage paper = pictureOf(*w.canvas, area);
    w.tabletStroke({{200, 200}}, {1.0});
    w.tabletStroke({{200, 200}, {202, 201}, {201, 202}}, {1.0, 1.0, 1.0});
    w.tabletStroke({{200, 200}, {300, 300}, {201, 201}}, {1.0, 1.0, 1.0});
    w.canvas->finishEditing(); // a polygon of one corner
    QCOMPARE(w.elements().size(), size_t(0));
    QCOMPARE(w.canvas->editor().undoStack().count(), 0);
    QCOMPARE(w.canvas->currentState(), CanvasState::IDLE);
    QCOMPARE(pictureOf(*w.canvas, area), paper);
}

void TestInput::shapeOfNoSizeAddsNothing()
{
    // Off the page from its edge, the page leaves these shapes no room.
    Window w;
    for (const Tool tool : {Tool::LINE, Tool::ARROW, Tool::CIRCLE, Tool::SQUARE}) {
        w.canvas->setCurrentTool(tool);
        const QPointF edge = w.canvas->pageLayout().toCanvas(QPointF(0.0, 100.0), 0);
        w.tabletStroke({edge, edge - QPointF(20, 0), edge - QPointF(40, 0)}, {1.0, 1.0, 1.0});
        QCOMPARE(w.elements().size(), size_t(0));
    }
    // Both ends snap to the same point of the grid.
    w.canvas->toggleSnapToGrid();
    w.canvas->setCurrentTool(Tool::LINE);
    const QPointF grid = w.canvas->pageLayout().toCanvas(w.canvas->pagePosToGrid({200, 200}), 0);
    w.tabletStroke({grid - QPointF(3, 3), grid + QPointF(3, 3)}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(0));
    // A tap between two points of the grid, whose tremor goes from the one to the other.
    QPointF between = grid;
    while (w.canvas->pagePosToGrid(w.canvas->pageLayout().toPage(between, 0)) == w.canvas->pagePosToGrid(w.canvas->pageLayout().toPage(grid, 0))) {
        between += QPointF(1, 0);
    }
    w.tabletStroke({between - QPointF(1, 0), between + QPointF(1, 0)}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(0));
}

void TestInput::smallShapeIsDrawn()
{
    Window w;
    w.canvas->setCurrentTool(Tool::RECT);
    w.tabletStroke({{200, 200}, {205, 200}}, {1.0, 1.0}); // flat, but not a tap
    w.tabletStroke({{250, 200}, {254, 204}}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(2));
}

void TestInput::polygonCornerTappedTwiceIsOneCorner()
{
    // As a double click does.
    Window w;
    w.canvas->setCurrentTool(Tool::POLYGON);
    w.tabletStroke({{100, 100}}, {1.0});
    w.tabletStroke({{200, 100}}, {1.0});
    w.tabletStroke({{201, 101}}, {1.0});
    w.tabletStroke({{200, 200}}, {1.0});
    w.canvas->finishEditing();
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100), QPointF(200, 200)}));
}

void TestInput::shortStrokesZoomedInStayStrokes_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("pen") << Tool::PEN;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER;
}

void TestInput::shortStrokesZoomedInStayStrokes()
{
    // Zoomed in, a stroke of eight pixels is shorter than a point and still a stroke, as it was
    // drawn; a trembling tap is a dot at any zoom.
    QFETCH(Tool, tool);
    Window w;
    w.canvas->setCurrentTool(tool);
    w.canvas->zoomTo(10.0);
    w.tabletStroke({{300, 300}, {304, 300}, {308, 300}}, {1.0, 1.0, 1.0});
    w.tabletStroke({{400, 300}, {401, 301}, {402, 300}}, {1.0, 1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(2));
    QVERIFY(w.stroke(0)->points.size() > 1);
    QCOMPARE(w.stroke(1)->points.size(), 1);
}

void TestInput::highlighterLeavesNothingOfTheLastHighlight()
{
    // A highlight being drawn shows only itself: nothing of one drawn before and undone.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    const auto at = [&](qreal x, qreal y) {
        return layout.toCanvas(QPointF(x, y), 0);
    };
    const QRect area = QRectF(at(80, 80), at(320, 220)).toAlignedRect();
    const QImage paper = pictureOf(*w.canvas, area);
    w.tabletStroke({at(100, 100), at(300, 200)}, {1.0, 1.0});
    w.canvas->undo();
    QCOMPARE(w.elements().size(), size_t(0));
    QCOMPARE(pictureOf(*w.canvas, area), paper);

    w.tablet(QEvent::TabletPress, at(100, 300));
    w.tablet(QEvent::TabletMove, at(300, 300));
    QCOMPARE(pictureOf(*w.canvas, area), paper);
    w.tablet(QEvent::TabletRelease, at(300, 300), 0.0);
}

void TestInput::toolsWithAnOverlayGoDownWithoutAPause_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<bool>("zoomAfterPicking");
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER << false;
    QTest::newRow("highlighter, then a zoom") << Tool::HIGHLIGHTER << true;
    QTest::newRow("ruler") << Tool::LINE << false;
    QTest::newRow("circle") << Tool::CIRCLE << false;
    QTest::newRow("rectangle") << Tool::RECT << false;
}

void TestInput::toolsWithAnOverlayGoDownWithoutAPause()
{
    // A tool that shows its gesture on an overlay over the page has it ready before the pen goes
    // down: making a page-sized one at 400% takes long enough to delay the stroke. After picking the
    // tool, or after a zoom, the pen-down draws on the overlay that is there and makes none.
    QFETCH(Tool, tool);
    QFETCH(bool, zoomAfterPicking);
    Window w;
    w.canvas->zoomTo(zoomAfterPicking ? 1.0 : 4.0);
    w.canvas->setCurrentTool(tool);
    if (zoomAfterPicking) {
        w.canvas->zoomTo(4.0);
    }
    ToolOverlay &overlay = w.canvas->m_overlay;
    // Its pixels' place in memory: another one's, or a copy's, are elsewhere while these are held.
    const auto pixels = [&overlay] {
        return overlay.pixmap().toImage().constBits();
    };
    const uchar *ready = pixels();
    QVERIFY(ready);
    QCOMPARE(overlay.pixmap().size(), w.canvas->m_renderer.buffers().at(0).size());
    const QPointF pos = w.canvas->pageLayout().toCanvas(QPointF(100.0, 100.0), 0);
    w.tablet(QEvent::TabletPress, pos);
    QCOMPARE(pixels(), ready);
    w.tablet(QEvent::TabletMove, pos + QPointF(50.0, 10.0));
    QCOMPARE(pixels(), ready);
    w.tablet(QEvent::TabletRelease, pos + QPointF(50.0, 10.0), 0.0);
}

void TestInput::overlayIsReadyWhileAToolThatUsesItIsChosen()
{
    // The overlay the highlighter and the shape tools show their gestures on is made when one of
    // them is chosen and when a zoom settles, of the size of the page's buffer, so that the pen
    // does not wait for it when it goes down. These tools share it, a pen-down keeps it, and it is
    // let go when another tool is chosen.
    Window w;
    ToolOverlay &overlay = w.canvas->m_overlay;
    const auto fitsPage = [&] {
        const QPixmap &buffer = w.canvas->m_renderer.buffers().at(w.canvas->currentPage());
        return !overlay.pixmap().isNull() && overlay.pixmap().size() == buffer.size() && overlay.pixmap().devicePixelRatio() == buffer.devicePixelRatio();
    };
    QVERIFY(overlay.pixmap().isNull());
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    QVERIFY(fitsPage());
    w.canvas->zoomTo(2.0);
    QVERIFY(fitsPage());

    const qint64 made = overlay.pixmap().cacheKey();
    w.canvas->setCurrentTool(Tool::RECT);
    QCOMPARE(overlay.pixmap().cacheKey(), made);
    w.tablet(QEvent::TabletPress, {100, 100});
    QCOMPARE(overlay.pixmap().cacheKey(), made);
    w.tablet(QEvent::TabletMove, {200, 200});
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);

    w.canvas->setCurrentTool(Tool::PEN);
    QVERIFY(overlay.pixmap().isNull());
}

void TestInput::overlayClearsOnlyThePartsDrawnOn()
{
    // Clearing what a gesture drew clears around the parts it drew on, not the box around them: a
    // long diagonal highlight would clear most of the page when the pen is lifted.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    ToolOverlay &overlay = w.canvas->m_overlay;
    QPixmap &pixmap = overlay.pixmap();
    const qreal dpr = pixmap.devicePixelRatio();
    const auto colorAt = [&](QPointF pos) {
        return pixmap.toImage().pixelColor((pos * dpr).toPoint());
    };
    {
        QPainter painter(&pixmap);
        painter.fillRect(QRectF(400, 100, 10, 10), Qt::red); // in the box, not drawn by a gesture
    }
    {
        QPainter painter(&pixmap);
        overlay.clearForPainting(painter, QRectF(100, 100, 20, 20));
        painter.fillRect(QRectF(100, 100, 20, 20), Qt::blue);
    }
    {
        QPainter painter(&pixmap);
        overlay.clearForPainting(painter, QRectF(500, 500, 20, 20));
        painter.fillRect(QRectF(500, 500, 20, 20), Qt::blue);
    }
    QCOMPARE(colorAt({110, 110}), QColor(Qt::blue));
    overlay.clearDrawn();
    QCOMPARE(colorAt({110, 110}).alpha(), 0);
    QCOMPARE(colorAt({510, 510}).alpha(), 0);
    QCOMPARE(colorAt({405, 105}), QColor(Qt::red));
}

void TestInput::emptyOverlayTakesMemoryOnlyAsItIsDrawnOn()
{
    // An overlay is made at every zoom while such a tool is chosen: of memory the system gives
    // zeroed, not made transparent pixel by pixel, which takes 23 ms for a large one. Memory not
    // written to is not resident yet, on a machine of any speed.
#if !defined(Q_OS_LINUX) || !defined(__GLIBC__)
    QSKIP("how much memory is resident is read as Linux tells it");
#elif defined(QINK_SANITIZED)
    QSKIP("a sanitizer's calloc writes to what it gives");
#else
    const auto resident = []() -> qint64 {
        QFile statm(QStringLiteral("/proc/self/statm"));
        if (!statm.open(QIODevice::ReadOnly)) {
            return -1;
        }
        return statm.readAll().split(' ').value(1).toLongLong() * sysconf(_SC_PAGESIZE);
    };
    Window w;
    w.canvas->zoomTo(6.0); // 72 MB: glibc takes blocks of over 32 from the system, always
    const qint64 before = resident();
    QVERIFY(before > 0);
    QPixmap made = w.canvas->m_renderer.emptyOverlay(0);
    const qint64 bytes = qint64(made.width()) * made.height() * 4;
    QVERIFY(bytes > 40'000'000);
    const qint64 taken = resident() - before;
    QVERIFY2(taken < bytes / 4, qPrintable(QStringLiteral("%1 of %2 bytes").arg(taken).arg(bytes)));
    made.fill(QColor(0, 0, 0, 1));
    QVERIFY(resident() - before > bytes / 2); // that is what filling it takes
#endif
}

void TestInput::shapeLeavesNothingWhereItWas_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<QPointF>("large"); // where the pen is dragged first, from (300, 300)
    QTest::addColumn<QPointF>("small"); // and then
    QTest::newRow("slanted ruler") << Tool::LINE << QPointF(550, 480) << QPointF(320, 310);
    QTest::newRow("circle") << Tool::CIRCLE << QPointF(450, 300) << QPointF(320, 300);
}

void TestInput::shapeLeavesNothingWhereItWas()
{
    // Dragged large and then small, a shape leaves not a pixel of its larger outline: what is
    // cleared and repainted covers all of it, the edges its antialiasing softens too.
    QFETCH(Tool, tool);
    QFETCH(QPointF, large);
    QFETCH(QPointF, small);
    Window w;
    w.canvas->setCurrentTool(tool);
    const QPointF start(300, 300);
    w.tablet(QEvent::TabletPress, start);
    w.tablet(QEvent::TabletMove, large);
    w.tablet(QEvent::TabletMove, small);
    QCoreApplication::processEvents();

    const QColor paper = w.canvas->editor().document().pages.at(0).backgroundColor();
    QList<QPointF> outline; // points of the larger outline, away from the smaller one
    for (int i = 0; i < 36; ++i) {
        if (tool == Tool::LINE) {
            outline.append(start + (large - start) * (0.2 + 0.8 * i / 35.0));
        } else {
            const qreal angle = i * M_PI / 18.0;
            outline.append(start + 150.0 * QPointF(std::cos(angle), std::sin(angle)));
        }
    }
    const CanvasPicture image = pictureOfAll(*w.canvas);
    const qreal dpr = image.devicePixelRatio();
    for (const QPointF &pos : std::as_const(outline)) {
        const QRect around = QRectF((pos - QPointF(3, 3)) * dpr, QSizeF(6, 6) * dpr).toAlignedRect();
        for (int y = around.top(); y <= around.bottom(); ++y) {
            for (int x = around.left(); x <= around.right(); ++x) {
                QCOMPARE(image.pixelColor(x, y), paper);
            }
        }
    }
    w.tablet(QEvent::TabletRelease, small, 0.0);
}

void TestInput::shapeDraggedAcrossAZoomShowsWholeOnItsPage()
{
    // A zoom while a shape is dragged on a page wider than the one in the middle of the view: the
    // shape still shows whole, where it reaches past the narrower page's width too.
    Window w;
    QInkDoc::Document document;
    document.pages.clear();
    QInkDoc::Page narrow;
    narrow.setWidth(300);
    narrow.setHeight(400);
    QInkDoc::Page wide;
    wide.setWidth(900);
    wide.setHeight(900);
    document.pages.push_back(narrow);
    document.pages.push_back(wide);
    w.canvas->setDocument(document);
    w.canvas->zoomTo(1.0);
    QCoreApplication::processEvents();
    w.canvas->setCurrentTool(Tool::RECT);

    w.tablet(QEvent::TabletPress, w.canvas->pageLayout().toCanvas(QPointF(100.0, 50.0), 1));
    w.tablet(QEvent::TabletMove, w.canvas->pageLayout().toCanvas(QPointF(600.0, 100.0), 1));
    w.canvas->zoomTo(1.25);
    QCOMPARE(w.canvas->currentPage(), size_t(0));
    const QPointF corner = w.canvas->pageLayout().toCanvas(QPointF(600.0, 100.0), 1);
    w.tablet(QEvent::TabletMove, corner);
    QCoreApplication::processEvents();
    QVERIFY(showsInk(w.canvas, corner));
    w.tablet(QEvent::TabletRelease, corner, 0.0);
}

void TestInput::shapeRepaintsOnlyWhatChangesAsItIsDragged()
{
    // As a shape is dragged out, the outline it had and the one it has now are painted again, and
    // the rest of the canvas is not, inside them either.
    Window w;
    w.canvas->setCurrentTool(Tool::RECT);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {400, 400});
    QCoreApplication::processEvents();
    QVERIFY(showsInk(w.canvas, {400, 300}));

    PaintRecorder recorder(w.canvas);
    w.tablet(QEvent::TabletMove, {200, 200});
    QCoreApplication::processEvents();
    QVERIFY(recorder.painted.contains(onWidget(*w.canvas, QPoint(400, 300)).toPoint())); // the outline it had
    QVERIFY(recorder.painted.contains(onWidget(*w.canvas, QPoint(200, 150)).toPoint())); // the one it has
    QVERIFY(!recorder.painted.contains(onWidget(*w.canvas, QPoint(450, 550)).toPoint()));
    QVERIFY(!recorder.painted.contains(onWidget(*w.canvas, QPoint(150, 150)).toPoint())); // inside the outline it has
    QVERIFY(!recorder.painted.contains(onWidget(*w.canvas, QPoint(300, 300)).toPoint())); // inside the one it had
    QVERIFY(!showsInk(w.canvas, {400, 300}));
    QVERIFY(showsInk(w.canvas, {200, 150}));
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    QVERIFY(!showsInk(w.canvas, {400, 300}));
    QVERIFY(showsInk(w.canvas, {200, 150}));
}

void TestInput::highlighterStartedBetweenPagesDrawsOnThePageItReaches()
{
    // As with the pen: put down between two pages, it draws nothing until it moves onto one, which
    // the highlight is then on. A tap there leaves nothing.
    Window w;
    w.showPages(2);
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    const QPointF gap = layout.toCanvas(QPointF(100, w.canvas->editor().document().pages.at(0).height()), 0) + QPointF(0, QInkDoc::PageLayout::PageGap / 2.0);
    QCOMPARE(layout.pageAt(gap.y()), size_t(0));
    w.tabletStroke({gap, gap}, {1.0, 1.0});
    QCOMPARE(w.elements(0).size(), size_t(0));
    QCOMPARE(w.elements(1).size(), size_t(0));

    w.tabletStroke({gap, layout.toCanvas(QPointF(100, 30), 1), layout.toCanvas(QPointF(200, 30), 1)}, {1.0, 1.0, 1.0});
    QCOMPARE(w.elements(0).size(), size_t(0));
    QCOMPARE(w.elements(1).size(), size_t(1));
    const auto stroke = dynamic_cast<const Stroke *>(w.elements(1).at(0).get());
    QVERIFY(stroke);
    QCOMPARE(stroke->points.first(), QPointF(100, 0)); // where it came onto the page
    QCOMPARE(stroke->points.last(), QPointF(200, 30));
}

void TestInput::zoomWhileHighlightingKeepsTheHighlight()
{
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {200, 100});
    w.canvas->zoomIn();
    QCOMPARE(w.elements().size(), size_t(1));
    w.tablet(QEvent::TabletRelease, {200, 100}, 0.0);
    QCOMPARE(w.elements().size(), size_t(1)); // no dot after the zoom
}

void TestInput::penRepaintsAsItMoves()
{
    // The ink a pen move adds is painted at the next repaint, without waiting on a timer, so it
    // shows as soon as the screen can show it.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 100});
    QCoreApplication::processEvents();

    PaintRecorder recorder(w.canvas);
    w.tablet(QEvent::TabletMove, {150, 120});
    QCoreApplication::processEvents();

    QVERIFY(recorder.painted.contains(onWidget(*w.canvas, QPoint(125, 110)).toPoint()));
    w.tablet(QEvent::TabletRelease, {150, 120}, 0.0);
}

void TestInput::zoomStepsShowAtOnceAndSharpenOnce()
{
    // A zoom step shows at once, from the pages already drawn; the pages are drawn sharp at the
    // new zoom once, after the steps stop, not at every step.
    Window w;
    QSignalSpy settled(w.canvas, &Widget::zoomSettled);
    w.canvas->zoomIn();
    w.canvas->zoomIn();
    w.canvas->zoomIn();
    QCOMPARE(w.canvas->zoom(), 1.2 * 1.2 * 1.2);
    QCOMPARE(settled.count(), 0);
    QTRY_COMPARE(settled.count(), 1);
    QTest::qWait(300);
    QCOMPARE(settled.count(), 1);
}

void TestInput::zoomKeepsTheMiddleOfTheViewInPlace()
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

void TestInput::zoomShowsPagesComingIntoViewAsPaper()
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

void TestInput::zoomWhileDrawingKeepsTheInk()
{
    // Zooming while the pen is down keeps what it drew: the stroke so far is kept, and the pen
    // goes on with a new stroke from where it is on the zoomed page.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {150, 120});
    w.tablet(QEvent::TabletMove, {200, 140});
    w.canvas->zoomIn();
    QCOMPARE(w.elements().size(), size_t(1));
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    QVERIFY(showsInk(w.canvas, layout.toCanvas(QPointF(150, 120), 0)));

    const QPointF from = layout.toCanvas(QPointF(300, 300), 0);
    const QPointF to = layout.toCanvas(QPointF(350, 300), 0);
    w.tablet(QEvent::TabletMove, from);
    w.tablet(QEvent::TabletMove, to);
    w.tablet(QEvent::TabletRelease, to, 0.0);
    QCOMPARE(w.elements().size(), size_t(2));
    QCOMPARE(w.stroke(0)->points.last(), QPointF(200, 140));
    QCOMPARE(w.stroke(1)->points.first(), QPointF(300, 300));
    QCOMPARE(w.stroke(1)->points.last(), QPointF(350, 300));
    QVERIFY(showsInk(w.canvas, layout.toCanvas(QPointF(325, 300), 0)));
}

void TestInput::smallRepaintShowsLaterPagesInPlace()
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

void TestInput::penRightAfterAZoomStepDrawsWhereItTouches()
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

void TestInput::mouseDrawsAtFullPressure()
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

void TestInput::eraserEndErasesAndGivesThePenBack()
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

void TestInput::sideButtonOpensQuickMenu()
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

void TestInput::middleButtonScrolls()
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

void TestInput::penButtonCanUndo()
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

void TestInput::penButtonCanDoNothing()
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

void TestInput::penButtonCanOpenTheQuickMenu()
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

void TestInput::mouseButtonsFollowThePenButtons()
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

void TestInput::pressAndHoldOpensTheQuickMenu()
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

void TestInput::movingBeforeTheHoldDraws()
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

void TestInput::pressAndHoldSetToNothingDrawsADot()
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

void TestInput::mouseHoldDoesNothing()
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

void TestInput::pressAndHoldCanLendTheHand()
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

void TestInput::pressAndHoldWithTheHighlighterOpensTheQuickMenu()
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

void TestInput::sideButtonInTheAirLendsTheToolToTheTip()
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

void TestInput::sideButtonLetGoWhileDrawingLendsUntilTheTipLifts()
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

void TestInput::penGestureEndsWhenThePenLeaves()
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

void TestInput::sideButtonInTheAirThenLeavingGivesTheToolBack()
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

void TestInput::fingerScrollsAfterThePenLeftWithoutARelease()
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

void TestInput::mouseDrawsAfterThePenLeftWithoutARelease()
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

void TestInput::sideButtonWithTheEraserEndInTheAirErasesNothing()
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

void TestInput::sideButtonHeldLendsToTheEraserEndToo()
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

void TestInput::lentToolIsGivenBackWhenItsButtonIsLetGoUnderTheQuickMenu()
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

void TestInput::strokeEndsWhenTheCanvasIsHidden_data()
{
    QTest::addColumn<bool>("withPen");
    QTest::newRow("pen") << true;
    QTest::newRow("mouse") << false;
}

void TestInput::strokeEndsWhenTheCanvasIsHidden()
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

void TestInput::sideButtonLetGoOutsideTheWindowGivesTheToolBackAtTheNextPress()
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

void TestInput::releaseUnderAnotherButtonEndsTheStroke()
{
    // Some drivers report the tip's release under another button: with none left down, the stroke
    // has ended all the same.
    Window w;
    w.tablet(QEvent::TabletPress, {100, 200});
    w.tablet(QEvent::TabletMove, {200, 200});
    QVERIFY(w.canvas->gestureUnderway());
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0, QPointingDevice::PointerType::Pen, Qt::MiddleButton);
    QVERIFY(!w.canvas->gestureUnderway());
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestInput::mouseStrokeOutlivesThePenLeaving()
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

void TestInput::zoomWhileHoldingIsNoHold()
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

void TestInput::holdingStillBeforeDraggingKeepsTheGesture_data()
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

void TestInput::holdingStillBeforeDraggingKeepsTheGesture()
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

void TestInput::holdAndLiftOpensTheQuickMenu_data()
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

void TestInput::holdAndLiftOpensTheQuickMenu()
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

void TestInput::holdAndLiftOnASelectionLeavesItAsItWas()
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

void TestInput::holdAndLiftTakesBackThePolygonsCorner()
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

void TestInput::holdAndLiftErasesWhatIsThere()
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

void TestInput::holdAndLiftIsNoHold_data()
{
    QTest::addColumn<QString>("how");
    for (const char *how : {"moved away and back", "a mouse", "zoomed", "the pen left", "lends a tool", "nothing"}) {
        QTest::newRow(how) << QString::fromLatin1(how);
    }
}

void TestInput::holdAndLiftIsNoHold()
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
            w.canvas->penLeft();
        }
        w.tablet(QEvent::TabletRelease, {300, 300}, 0.0);
    }
    QCOMPARE(quickMenu.size(), 0);
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
}

void TestInput::holdOnASelectionThenDragMovesIt()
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
// A menu's actions, and those of its submenus.
QList<QAction *> allActions(QMenu *menu)
{
    QList<QAction *> actions;
    for (QAction *action : menu->actions()) {
        actions.append(action->menu() ? allActions(action->menu()) : QList<QAction *>{action});
    }
    return actions;
}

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

void TestInput::penButtonsMenuShowsTheMapping()
{
    Window w;
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("Eraser End")), QStringLiteral("Eraser"));
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("First Side Button")), QStringLiteral("Quick Menu"));
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("Second Side Button")), QStringLiteral("Hand"));
    QCOMPARE(penButtonChoice(w.window, QStringLiteral("Press and Hold")), QStringLiteral("Quick Menu"));
}

void TestInput::penButtonsCannotLendThePolygon()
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

void TestInput::penButtonsListTheShapesInASubmenu()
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

void TestInput::polygonShowsWhileALentPenDraws()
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

void TestInput::penButtonsMenuSetsAndKeepsTheMapping()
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

void TestInput::mouseIsIgnoredWhileThePenIsNear()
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

void TestInput::mouseIsIgnoredWhileThePenIsDown()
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

void TestInput::mouseDrawsAfterThePenIsLifted()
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

// A drag from ms 0 moving the view by step every 10 ms, count times, then released at the last move.
static bool flick(Glide &glide, QPointF step, int count = 10, qint64 from = 0)
{
    glide.begin(from);
    for (int i = 1; i <= count; ++i) {
        glide.moved(from + 10 * i, step);
    }
    return glide.release(from + 10 * count);
}

void TestInput::glideMeasuresTheFlick()
{
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, 10)));
    QVERIFY(glide.isRunning());
    QCOMPARE(glide.velocity(), QPointF(0, 1000)); // 10 pixels every 10 ms
    QCOMPARE(glide.offsetAt(100), QPointF(0, 0)); // nothing yet at the lift
}

void TestInput::glideNoneAfterARest()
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

void TestInput::glideNoneWhenSlow()
{
    Glide glide;
    QVERIFY(!flick(glide, QPointF(0, 1))); // 100 pixels a second
    QVERIFY(!glide.isRunning());
}

void TestInput::glideCappedAtTheMaximum()
{
    Glide glide;
    QVERIFY(flick(glide, QPointF(0, -300))); // 30000 pixels a second, upwards
    QCOMPARE(glide.velocity(), QPointF(0, -6000));
    Glide diagonal;
    QVERIFY(flick(diagonal, QPointF(300, 300)));
    QVERIFY(qAbs(std::hypot(diagonal.velocity().x(), diagonal.velocity().y()) - 6000) < 0.01);
    QVERIFY(qFuzzyCompare(diagonal.velocity().x(), diagonal.velocity().y())); // the same direction
}

void TestInput::glideSlowsAndStops()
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

void TestInput::glideFasterGoesFurther()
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

void TestInput::glideRepeatedFlickAddsUp()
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

void TestInput::glideStopAxis()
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

void TestInput::wheelOneNotchIsOneStep()
{
    WheelAcceleration wheel;
    QCOMPARE(wheel.notch(1000), 1.0);
}

void TestInput::wheelQuickNotchesGrow()
{
    // Each notch within 100 ms of the one before moves half a step further, up to six steps.
    WheelAcceleration wheel;
    const QList<qreal> expected{1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6, 6};
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QCOMPARE(wheel.notch(1000 + 50 * i), expected.at(i));
    }
}

void TestInput::wheelSlowNotchesStayOne()
{
    // Careful scrolling, notch by notch, stays exact.
    WheelAcceleration wheel;
    for (int i = 0; i < 5; ++i) {
        QCOMPARE(wheel.notch(1000 + 200 * i), 1.0);
    }
}

void TestInput::wheelPauseResets()
{
    WheelAcceleration wheel;
    wheel.notch(1000);
    wheel.notch(1050);
    QCOMPARE(wheel.notch(1100), 2.0);
    QCOMPARE(wheel.notch(1300), 2.0); // not quick: keeps its speed, without growing
    QCOMPARE(wheel.notch(1650), 1.0); // a pause: from the start
}

void TestInput::glideStoppedDragDoesNotGlide()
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

void TestInput::glideLongCatchAddsNothing()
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

void TestInput::frameClockTicksWhileRunning()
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

void TestInput::frameClockLeavesPaintingAlone()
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

void TestInput::frameClockRepaintsNothing()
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

void TestInput::frameClockKeepsToTheScreensRate()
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

void TestInput::oneFingerScrolls()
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

void TestInput::twoFingersScroll()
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

void TestInput::ctrlWheelZoomsAroundThePointer()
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

void TestInput::ctrlWheelZoomsTheWayTheSystemScrolls()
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

void TestInput::touchpadPinchZoomsAroundIt()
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

// Two fingers go down and move, at positions in the viewport (all on the test screen at 125% too),
// and stay down.
void pinch(Window &w, QPointingDevice *screen, QPoint from0, QPoint from1, QPoint to0, QPoint to1)
{
    QWidget *viewport = w.scrollArea()->viewport();
    QTest::touchEvent(viewport, screen).press(0, from0, viewport).press(1, from1, viewport);
    QTest::touchEvent(viewport, screen).move(0, to0, viewport).move(1, to1, viewport);
}

void lift(Window &w, QPointingDevice *screen, QPoint at0, QPoint at1)
{
    QWidget *viewport = w.scrollArea()->viewport();
    QTest::touchEvent(viewport, screen).release(0, at0, viewport).release(1, at1, viewport);
}

}

void TestInput::pinchApartZoomsIn()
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

void TestInput::pinchTogetherZoomsOut()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    pinch(w, screen, {300, 200}, {500, 200}, {350, 200}, {450, 200});
    QCOMPARE(w.canvas->zoom(), 0.5);
    lift(w, screen, {350, 200}, {450, 200});
}

void TestInput::pinchDrawsSharpWhenFingersLift()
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

void TestInput::pinchThenOneFingerScrolls()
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

void TestInput::pinchStopsAtTheZoomLimits()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    const QPointF pagePos = pageAtInView(w, QPointF(400, 200)); // between the fingers
    pinch(w, screen, {398, 200}, {402, 200}, {200, 200}, {600, 200});
    QCOMPARE(w.canvas->zoom(), MAX_ZOOM);
    QVERIFY(QLineF(pageAtInView(w, QPointF(400, 200)), pagePos).length() < 1.0);
    lift(w, screen, {200, 200}, {600, 200});
}

void TestInput::pinchSurvivesAThirdFinger()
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

// At zoom 1 the page (595 wide) lies in the middle of the viewport (984 wide): x below 190 is the
// grey margin beside it, where the events go to the viewport, not to the canvas.

void TestInput::pressBesideThePagesDoesNothing_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("pen") << Tool::PEN;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER;
    QTest::newRow("rectangle") << Tool::RECT;
    QTest::newRow("polygon") << Tool::POLYGON;
    QTest::newRow("text") << Tool::TEXT;
    QTest::newRow("eraser") << Tool::ERASER;
    QTest::newRow("lasso") << Tool::SELECT;
    QTest::newRow("hand") << Tool::HAND;
}

// The desk beside the pages is no paper: a press there does nothing, though it moves onto a page,
// and the pointer there is the arrow.
void TestInput::pressBesideThePagesDoesNothing()
{
    QFETCH(Tool, tool);
    Window w;
    w.showPages(3);
    w.verticalScrollBar()->setValue(200);
    w.canvas->setCurrentTool(tool);
    QWidget *viewport = w.scrollArea()->viewport();
    const QPoint beside(50, 200);
    const QPoint onPage(400, 260);
    QVERIFY(!w.canvas->canvasRect().contains(beside));
    QVERIFY(w.canvas->canvasRect().contains(onPage));
    const int steps = w.canvas->editor().undoStack().count();
    QWidget *under = viewport->childAt(beside) ? viewport->childAt(beside) : viewport;

    const auto tablet = [&](QEvent::Type type, QPoint inView, Qt::MouseButtons buttons) {
        const QPointF pos = under->mapFrom(viewport, inView);
        const Qt::MouseButton button = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent
            event(type, stylus(QPointingDevice::PointerType::Pen), pos, viewport->mapToGlobal(QPointF(inView)), 1.0, 0, 0, 0, 0, 0, {}, button, buttons);
        QApplication::sendEvent(under, &event);
    };
    const auto mouse = [&](QEvent::Type type, QPoint inView, Qt::MouseButtons buttons) {
        const QPointF pos = under->mapFrom(viewport, inView);
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, pos, viewport->mapToGlobal(QPointF(inView)), button, buttons, {});
        QApplication::sendEvent(under, &event);
    };
    const auto nothingHappened = [&] {
        return w.canvas->currentState() == Widget::State::IDLE && !w.canvas->gestureUnderWay() && w.verticalScrollBar()->value() == 200 && w.elements().empty()
            && w.elements(1).empty() && w.canvas->editor().undoStack().count() == steps;
    };
    // The pen in the air comes as the mouse: Qt keeps its moves from widgets that do not track it.
    mouse(QEvent::MouseMove, beside, Qt::NoButton);
    QCOMPARE(under->cursor().shape(), Qt::ArrowCursor);
    tablet(QEvent::TabletPress, beside, Qt::LeftButton);
    QVERIFY(nothingHappened());
    tablet(QEvent::TabletMove, onPage, Qt::LeftButton);
    QVERIFY(nothingHappened());
    tablet(QEvent::TabletRelease, onPage, Qt::NoButton);
    QVERIFY(nothingHappened());

    mouse(QEvent::MouseButtonPress, beside, Qt::LeftButton);
    mouse(QEvent::MouseMove, onPage, Qt::LeftButton);
    QVERIFY(nothingHappened());
    mouse(QEvent::MouseButtonRelease, onPage, Qt::NoButton);
    QVERIFY(nothingHappened());

    // Over the page the pointer is the tool's, and it works.
    mouse(QEvent::MouseMove, onPage, Qt::NoButton);
    QCOMPARE(w.canvas->cursor().shape() == Qt::ArrowCursor, false);
}

// The pen in the air moves often: the cursor, a picture for the system to take, is set only as it
// comes onto the pages or leaves them.
void TestInput::hoveringKeepsTheCursor()
{
    class CursorChanges : public QObject
    {
    public:
        int count = 0;

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            count += event->type() == QEvent::CursorChange;
            return QObject::eventFilter(watched, event);
        }
    };
    Window w;
    w.showPages(1);
    w.canvas->setCurrentTool(Tool::PEN);
    const auto hover = [&](QPointF pos) {
        QMouseEvent event(QEvent::MouseMove, onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(w.canvas, &event);
    };
    hover({100, 100});
    CursorChanges changes;
    w.canvas->installEventFilter(&changes);
    for (int i = 0; i < 20; ++i) {
        hover({100.0 + i, 100});
    }
    QCOMPARE(changes.count, 0);
    hover({-30, 100});
    hover({-32, 100});
    QCOMPARE(changes.count, 1);
    QCOMPARE(w.canvas->cursor().shape(), Qt::ArrowCursor);
    hover({100, 100});
    QCOMPARE(changes.count, 2);
    QVERIFY(w.canvas->cursor().shape() != Qt::ArrowCursor);
}

// A stroke begun on a page goes on past the pages' edge and back, as the pen does not leave it.
void TestInput::strokeGoesOnBesideThePages()
{
    Window w;
    w.showPages(1);
    w.tablet(QEvent::TabletPress, {100, 100});
    w.tablet(QEvent::TabletMove, {40, 110});
    w.tablet(QEvent::TabletMove, {-60, 120});
    QVERIFY(w.canvas->gestureUnderWay());
    w.tablet(QEvent::TabletMove, {-60, 160});
    w.tablet(QEvent::TabletRelease, {-60, 160}, 0.0);
    QVERIFY(!w.canvas->gestureUnderWay());
    QCOMPARE(w.elements().size(), size_t(1));
    QVERIFY(w.stroke(0)->boundingRect().left() < 5.0);
}

void TestInput::ctrlWheelBesideThePagesZooms()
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

void TestInput::touchpadPinchBesideThePagesZooms()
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

void TestInput::pinchBesideThePagesZooms()
{
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    pinch(w, screen, {50, 200}, {150, 200}, {30, 200}, {170, 200});
    QCOMPARE(w.canvas->zoom(), 1.4);
    lift(w, screen, {30, 200}, {170, 200});
}

void TestInput::pinchAcrossThePageEdgeZooms()
{
    // One finger beside the page, one on it: still one pinch.
    Window w;
    w.showPages(3);
    QPointingDevice *screen = QTest::createTouchDevice();
    pinch(w, screen, {150, 200}, {250, 200}, {100, 200}, {300, 200});
    QCOMPARE(w.canvas->zoom(), 2.0);
    lift(w, screen, {100, 200}, {300, 200});
}

void TestInput::twoFingersScrollBesideThePages()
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

void TestInput::slowFingerScrollsAllTheWay()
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

void TestInput::slowTwoFingerDragScrollsAllTheWay()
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

void TestInput::slowPinchKeepsThePageUnderTheFingers()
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

void TestInput::pinchLeavesALetGoSelectionAlone()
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

void TestInput::shownSelectionIsDrawnSharpWhenTheZoomSettles()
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

namespace
{

// The ruler shown at the middle of the view (595 × 71 pixels at the window's zoom of 1); its centre
// in the viewport.
QPoint showRuler(Window &w)
{
    w.canvas->setRulerShown(true);
    return w.canvas->toView(w.canvas->ruler().centre).toPoint();
}

// A position turned by degrees about a centre, clockwise on the screen.
QPoint turnedAbout(QPointF centre, QPointF pos, qreal degrees)
{
    return (centre + QTransform().rotate(degrees).map(pos - centre)).toPoint();
}

}

void TestInput::oneFingerOnTheRulerMovesIt()
{
    // A finger that lands on the ruler drags it over the page; the view stays where it is.
    Window w;
    w.showPages(3);
    w.verticalScrollBar()->setValue(300);
    const QPoint centre = showRuler(w);
    const Widget::RulerPlace before = *w.canvas->rulerPlace();
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, centre + QPoint(20, 10), viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(45, 20), viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(70, 30), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(70, 30), viewport);

    const Widget::RulerPlace after = *w.canvas->rulerPlace();
    QCOMPARE(after.pageNum, before.pageNum);
    QVERIFY(QLineF(after.pagePos, before.pagePos + QPointF(50, 20) / w.canvas->zoom()).length() < 1e-6);
    QCOMPARE(after.angle, 0.0);
    QCOMPARE(w.verticalScrollBar()->value(), 300);
}

void TestInput::twoFingersOnTheRulerTurnIt()
{
    // Two fingers on the ruler turn it as the line between them turns, snapping to 45° near it.
    Window w;
    w.showPages(3);
    const QPoint centre = showRuler(w);
    const Widget::RulerPlace start = *w.canvas->rulerPlace();
    QPointingDevice *screen = QTest::createTouchDevice();
    const QPoint left = centre - QPoint(100, 0);
    const QPoint right = centre + QPoint(100, 0);

    pinch(w, screen, left, right, left, turnedAbout(left, right, 37));
    QVERIFY2(std::abs(w.canvas->rulerPlace()->angle - 37.0) <= 0.5, qPrintable(QString::number(w.canvas->rulerPlace()->angle)));
    QCOMPARE(w.canvas->zoom(), 1.0); // not a pinch
    lift(w, screen, left, turnedAbout(left, right, 37));

    w.canvas->setRulerPlace(start);
    pinch(w, screen, left, right, left, turnedAbout(left, right, 44));
    QCOMPARE(w.canvas->rulerPlace()->angle, 45.0);
    // Turned about the finger that stayed: the ruler's centre went round it too.
    const QPointF centreNow = w.canvas->toView(w.canvas->ruler().centre);
    QVERIFY(QLineF(centreNow, QPointF(turnedAbout(left, centre, 45)) + QPointF(turnedAbout(left, right, 44) - turnedAbout(left, right, 45)) / 2.0).length()
            < 1.5);
    lift(w, screen, left, turnedAbout(left, right, 44));
}

void TestInput::touchBesideTheRulerScrolls()
{
    // A finger beside the ruler scrolls the view as ever, and the ruler, lying on its page, with it.
    Window w;
    w.showPages(3);
    w.verticalScrollBar()->setValue(300);
    const QPoint centre = showRuler(w);
    const Widget::RulerPlace before = *w.canvas->rulerPlace();
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, centre + QPoint(0, 150), viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(0, 100), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(0, 100), viewport);

    QCOMPARE(w.verticalScrollBar()->value(), 350);
    QCOMPARE(w.canvas->rulerPlace()->pagePos, before.pagePos);
}

void TestInput::touchOnTheRulerWhileThePenIsNearDoesNothing()
{
    // The hand that holds the pen never moves the ruler.
    Window w;
    w.showPages(3);
    const QPoint centre = showRuler(w);
    const Widget::RulerPlace before = *w.canvas->rulerPlace();
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    Window::proximity(true);
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });

    QTest::touchEvent(viewport, screen).press(0, centre, viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(60, 20), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(60, 20), viewport);
    QCOMPARE(w.canvas->rulerPlace()->pagePos, before.pagePos);
}

void TestInput::rulerDragStopsWhenThePenComesNear()
{
    // A drag under way stops where it is when the pen comes near, until the finger lifts.
    Window w;
    w.showPages(3);
    const QPoint centre = showRuler(w);
    const Widget::RulerPlace before = *w.canvas->rulerPlace();
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    const auto penAway = qScopeGuard([] {
        Window::proximity(false);
    });

    QTest::touchEvent(viewport, screen).press(0, centre, viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(30, 0), viewport);
    Window::proximity(true);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(60, 0), viewport);
    Window::proximity(false);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(90, 0), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(90, 0), viewport);
    QVERIFY(QLineF(w.canvas->rulerPlace()->pagePos, before.pagePos + QPointF(30, 0)).length() < 1e-6);
}

void TestInput::thirdFingerStopsTheTurn()
{
    // A third finger stops the ruler; when it lifts, the two left turn it on from where it is.
    Window w;
    w.showPages(3);
    const QPoint centre = showRuler(w);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();
    const QPoint left = centre - QPoint(100, 0);
    const QPoint right = centre + QPoint(100, 0);
    const QPoint third = centre + QPoint(0, 200);

    pinch(w, screen, left, right, left, turnedAbout(left, right, 10));
    const qreal turned = w.canvas->rulerPlace()->angle;
    QVERIFY(std::abs(turned - 10.0) <= 0.5);
    QTest::touchEvent(viewport, screen).stationary(0).stationary(1).press(2, third, viewport);
    QTest::touchEvent(viewport, screen).stationary(0).move(1, turnedAbout(left, right, 20), viewport).stationary(2);
    QCOMPARE(w.canvas->rulerPlace()->angle, turned);
    QTest::touchEvent(viewport, screen).stationary(0).stationary(1).release(2, third, viewport);
    QTest::touchEvent(viewport, screen).stationary(0).move(1, turnedAbout(left, right, 25), viewport);
    QVERIFY2(std::abs(w.canvas->rulerPlace()->angle - (turned + 5.0)) <= 0.7, qPrintable(QString::number(w.canvas->rulerPlace()->angle)));
    lift(w, screen, left, turnedAbout(left, right, 25));
}

namespace
{

// How far a page position lies from the line of a canvas edge of the ruler's page, in page units.
qreal offEdge(Window &w, const QLineF &edge, QPointF pagePos)
{
    const size_t pageNum = w.canvas->rulerPlace()->pageNum;
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    const QLineF onPage(layout.toPage(edge.p1(), pageNum), layout.toPage(edge.p2(), pageNum));
    const QPointF along = onPage.p2() - onPage.p1();
    const QPointF off = pagePos - onPage.p1();
    return std::abs(along.x() * off.y() - along.y() * off.x()) / onPage.length();
}

// The ruler's top edge, from its left end to its right end, on the canvas.
QLineF topEdge(Window &w)
{
    const Ruler ruler = w.canvas->ruler();
    const qreal halfLength = Ruler::LengthMm * ruler.pixelsPerMm / 2.0;
    const qreal top = ruler.centre.y() - Ruler::WidthMm * ruler.pixelsPerMm / 2.0;
    return QLineF(ruler.centre.x() - halfLength, top, ruler.centre.x() + halfLength, top);
}

// A pen moving along the top edge from 150 pixels left of the ruler's middle to 150 right, from
// above it by offset, wobbling up and down by wobble.
QList<QPointF> alongTheTop(Window &w, qreal offset, qreal wobble)
{
    const QLineF edge = topEdge(w);
    const qreal middle = w.canvas->ruler().centre.x();
    QList<QPointF> path;
    for (int i = 0; i <= 10; ++i) {
        path.append(QPointF(middle - 150 + 30 * i, edge.y1() - offset + (i == 0 ? 0.0 : (i % 2 ? wobble : -wobble))));
    }
    return path;
}

}

void TestInput::wobblyStrokeAlongTheEdgeComesOutStraight()
{
    // A pen put down near the ruler's edge draws along it, however the hand wobbles, with the
    // pressures it is given.
    Window w;
    w.showPages(1);
    showRuler(w);
    const QList<qreal> pressures{0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 0.9, 0.8};
    w.tabletStroke(alongTheTop(w, 6, 8), pressures);

    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke->points.size() >= 11); // and where the pen lifts
    for (const QPointF &point : stroke->points) {
        QVERIFY2(offEdge(w, topEdge(w), point) < 1e-6, qPrintable(QStringLiteral("%1, %2").arg(point.x()).arg(point.y())));
    }
    for (qsizetype i = 0; i < pressures.size(); ++i) {
        QCOMPARE(stroke->pressures.at(i), pressures.at(i) * 1.25);
    }
}

void TestInput::oneCentimetreOnTheRulerIsOneOnThePage_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("0.5") << 0.5;
    QTest::newRow("1") << 1.0;
    QTest::newRow("3") << 3.0;
    QTest::newRow("4") << 4.0;
}

void TestInput::oneCentimetreOnTheRulerIsOneOnThePage()
{
    // The ruler zooms with the page: a line from 0 to 1 along it is a centimetre of the page at any
    // zoom, and so a real centimetre at 100%.
    QFETCH(qreal, zoom);
    Window w;
    w.showPages(1);
    w.canvas->zoomTo(zoom);
    QCoreApplication::processEvents();
    w.canvas->setRulerShown(true);
    const Ruler ruler = w.canvas->ruler();
    const qreal centimetre = 10.0 * ruler.pixelsPerMm;
    QVERIFY(qFuzzyCompare(centimetre, zoom * 720.0 / 25.4));
    const QLineF edge = topEdge(w);
    const QPointF from(ruler.centre.x() - centimetre / 2.0, edge.y1() - 5.0);
    const QPointF to(ruler.centre.x() + centimetre / 2.0, edge.y1() + 5.0);
    w.tabletStroke({from, (from + to) / 2.0 + QPointF(0, 5), to}, {1.0, 1.0, 1.0});

    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    const qreal onPage = QLineF(stroke->points.first(), stroke->points.last()).length();
    QVERIFY2(std::abs(onPage - 720.0 / 25.4) <= 0.5 / zoom, qPrintable(QStringLiteral("%1").arg(onPage)));
}

void TestInput::zoomWhileDrawingAlongTheEdgeKeepsToIt()
{
    // The ruler zooms with the page, so a stroke along its edge keeps to it through a zoom.
    Window w;
    w.showPages(1);
    showRuler(w);
    const QLineF before = topEdge(w);
    const qreal middle = w.canvas->ruler().centre.x();
    w.tablet(QEvent::TabletPress, {middle - 100, before.y1() - 5}, 1.0);
    w.tablet(QEvent::TabletMove, {middle - 50, before.y1() - 3}, 1.0);
    w.canvas->zoomTo(1.25);
    const QLineF after = topEdge(w);
    const qreal middleAfter = w.canvas->ruler().centre.x();
    w.tablet(QEvent::TabletMove, {middleAfter, after.y1() + 6}, 1.0);
    w.tablet(QEvent::TabletMove, {middleAfter + 50, after.y1() - 6}, 1.0);
    w.tablet(QEvent::TabletRelease, {middleAfter + 50, after.y1() - 6}, 0.0);

    QVERIFY(!w.elements().empty());
    for (size_t i = 0; i < w.elements().size(); ++i) {
        for (const QPointF &point : w.stroke(i)->points) {
            QVERIFY2(offEdge(w, after, point) < 1e-6, qPrintable(QStringLiteral("%1, %2").arg(point.x()).arg(point.y())));
        }
    }
}

void TestInput::pageAddedWhileDraggingTheRulerKeepsItOnItsPage()
{
    // A page added before the ruler's while a finger drags it (an undo, a key): the ruler stays on
    // its page and goes on following the finger there.
    Window w;
    w.showPages(2);
    const QPoint centre = showRuler(w);
    const Widget::RulerPlace before = *w.canvas->rulerPlace();
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, centre, viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(10, 0), viewport);
    w.canvas->pageAddBeginning();
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(30, 0), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(30, 0), viewport);

    QCOMPARE(w.canvas->rulerPlace()->pageNum, before.pageNum + 1);
    QVERIFY(QLineF(w.canvas->rulerPlace()->pagePos, before.pagePos + QPointF(30, 0)).length() < 1e-6);
}

void TestInput::pageRemovedWhileDraggingTheRulerKeepsItOnItsPage()
{
    // A page removed before the ruler's while a finger drags it: the ruler stays on its page, now
    // one earlier, and goes on following the finger there.
    Window w;
    w.showPages(2);
    showRuler(w);
    w.canvas->pageAddBeginning(); // the ruler's page is the second now
    QCoreApplication::processEvents();
    const Widget::RulerPlace before = *w.canvas->rulerPlace();
    QCOMPARE(before.pageNum, size_t(1));
    QWidget *viewport = w.scrollArea()->viewport();
    QScrollBar *bar = w.scrollArea()->verticalScrollBar();
    bar->setValue(bar->value() + w.canvas->toView(w.canvas->ruler().centre).toPoint().y() - viewport->height() / 2);
    const QPoint centre = w.canvas->toView(w.canvas->ruler().centre).toPoint();
    QVERIFY(viewport->rect().contains(centre));
    QPointingDevice *screen = QTest::createTouchDevice();

    QTest::touchEvent(viewport, screen).press(0, centre, viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(10, 0), viewport);
    w.canvas->editor().undoStack().push(new RemovePageCommand(&w.canvas->editor(), 0));
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(30, 0), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(30, 0), viewport);

    QCOMPARE(w.canvas->rulerPlace()->pageNum, size_t(0));
    QVERIFY(QLineF(w.canvas->rulerPlace()->pagePos, before.pagePos + QPointF(30, 0)).length() < 1e-6);
}

void TestInput::fingerOnTheRulerOverTheDeskMovesIt()
{
    // The part of the ruler over the desk beside the page is the ruler too: a finger there moves it.
    Window w;
    w.showPages(1);
    w.canvas->zoomTo(0.5);
    QCoreApplication::processEvents();
    showRuler(w);
    w.canvas->setRulerPlace({0, QPointF(0.0, 200.0), 0.0}); // its middle on the page's left edge
    QWidget *viewport = w.scrollArea()->viewport();
    const QPoint onDesk = w.canvas->toView(w.canvas->ruler().centre + QPointF(-60, 0)).toPoint();
    QVERIFY(!w.canvas->canvasRect().contains(onDesk));
    QPointingDevice *screen = QTest::createTouchDevice();

    QTest::touchEvent(viewport, screen).press(0, onDesk, viewport);
    QTest::touchEvent(viewport, screen).move(0, onDesk + QPoint(0, 20), viewport);
    QTest::touchEvent(viewport, screen).move(0, onDesk + QPoint(0, 40), viewport);
    QTest::touchEvent(viewport, screen).release(0, onDesk + QPoint(0, 40), viewport);

    // 40 pixels at half size are 80 points of the page.
    QVERIFY2(QLineF(w.canvas->rulerPlace()->pagePos, QPointF(0.0, 280.0)).length() < 1e-6,
             qPrintable(QStringLiteral("%1, %2").arg(w.canvas->rulerPlace()->pagePos.x()).arg(w.canvas->rulerPlace()->pagePos.y())));
}

void TestInput::pressAndHoldLendsTheEraserWhereThePenIs()
{
    // The pen held on the ruler's edge, which lends the eraser: the eraser starts where the pen is,
    // not on the edge, as it never draws along the ruler.
    Window w;
    w.showPages(1);
    showRuler(w);
    w.canvas->setButtonAction(PenButtons::Button::PressAndHold, {PenButtons::Action::Kind::LendTool, Tool::ERASER});
    const QPointF pen(w.canvas->ruler().centre.x(), topEdge(w).y1() - 5);
    w.tablet(QEvent::TabletPress, pen, 0.5);
    QVERIFY(holdTimeOver(w.canvas));
    QCOMPARE(w.canvas->currentTool(), Tool::ERASER);
    QCOMPARE(w.canvas->m_gestures.m_lastToolEvent.pos, pen);
    w.tablet(QEvent::TabletRelease, pen, 0.0);
}

void TestInput::highlighterSnapsToo()
{
    Window w;
    w.showPages(1);
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    showRuler(w);
    w.tabletStroke(alongTheTop(w, 6, 8), QList<qreal>(11, 1.0));

    QCOMPARE(w.elements().size(), size_t(1));
    for (const QPointF &point : w.stroke(0)->points) {
        QVERIFY(offEdge(w, topEdge(w), point) < 1e-6);
    }
}

void TestInput::strokeAwayFromTheEdgeIsUnchanged_data()
{
    QTest::addColumn<qreal>("offset"); // above the top edge; negative: below it, on the ruler
    QTest::newRow("on the ruler's middle") << -37.0;
    QTest::newRow("40 px off it") << 40.0;
}

void TestInput::strokeAwayFromTheEdgeIsUnchanged()
{
    // Only a stroke that starts close to an edge snaps: the ruler never catches the pen by accident.
    QFETCH(qreal, offset);
    Window w;
    w.showPages(1);
    showRuler(w);
    const QList<QPointF> path = alongTheTop(w, offset, 8);
    w.tabletStroke(path, QList<qreal>(11, 1.0));

    QCOMPARE(w.elements().size(), size_t(1));
    const Stroke *stroke = w.stroke(0);
    QCOMPARE(stroke->points.first(), path.first());
    QCOMPARE(stroke->points.at(1), path.at(1));
    QCOMPARE(stroke->points.last(), path.last());
}

void TestInput::strokeStartedNearTheEdgeStaysOnItWhenItWandersOff()
{
    // A stroke that starts on the edge keeps to its line until the pen lifts.
    Window w;
    w.showPages(1);
    showRuler(w);
    const QLineF edge = topEdge(w);
    const QPointF start(w.canvas->ruler().centre.x(), edge.y1() - 5);
    w.tabletStroke({start, start + QPointF(50, -50), start + QPointF(100, -100)}, {1.0, 1.0, 1.0});

    for (const QPointF &point : w.stroke(0)->points) {
        QVERIFY(offEdge(w, edge, point) < 1e-6);
    }
    QCOMPARE(w.stroke(0)->points.last().x(), start.x() + 100);
}

void TestInput::otherToolsDoNotSnap_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("lasso") << Tool::SELECT;
    QTest::newRow("eraser") << Tool::ERASER;
    QTest::newRow("line") << Tool::LINE;
}

void TestInput::otherToolsDoNotSnap()
{
    QFETCH(Tool, tool);
    Window w;
    w.showPages(1);
    w.canvas->setCurrentTool(tool);
    showRuler(w);
    const QList<QPointF> path = alongTheTop(w, 6, 8);
    w.tablet(QEvent::TabletPress, path.at(0));
    w.tablet(QEvent::TabletMove, path.at(1));
    QCOMPARE(w.canvas->m_gestures.m_lastToolEvent.pos, path.at(1));
    w.tablet(QEvent::TabletRelease, path.at(1), 0.0);
}

void TestInput::hiddenRulerDoesNotSnap()
{
    Window w;
    w.showPages(1);
    showRuler(w);
    const QList<QPointF> path = alongTheTop(w, 6, 8);
    w.canvas->setRulerShown(false);
    w.tabletStroke(path, QList<qreal>(11, 1.0));
    QCOMPARE(w.stroke(0)->points.at(1), path.at(1));
}

void TestInput::holdOnTheEdgeLeavesTheNextStrokeFree()
{
    // A pen held still on the edge, which undoes, leaves the edge behind: the next stroke, away
    // from the ruler, goes where the pen goes.
    Window w;
    w.showPages(1);
    showRuler(w);
    w.canvas->setButtonAction(PenButtons::Button::PressAndHold, {PenButtons::Action::Kind::Undo});
    const QLineF edge = topEdge(w);
    const QPointF onEdge(w.canvas->ruler().centre.x(), edge.y1() - 5);
    w.tablet(QEvent::TabletPress, onEdge, 0.5);
    QVERIFY(holdTimeOver(w.canvas));
    w.tablet(QEvent::TabletRelease, onEdge, 0.0);

    const QList<QPointF> path = alongTheTop(w, 40, 8);
    w.tabletStroke(path, QList<qreal>(11, 1.0));
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.first(), path.first());
    QCOMPARE(w.stroke(0)->points.at(1), path.at(1));
}

void TestInput::rulerPutAwayUnderAFingerThenLifted()
{
    // The ruler put away (Shift+R, a new document) while a finger rests on it: the finger lifts,
    // and nothing else happens; shown again, the ruler moves with the next finger.
    Window w;
    w.showPages(1);
    const QPoint centre = showRuler(w);
    QPointingDevice *screen = QTest::createTouchDevice();
    QWidget *viewport = w.scrollArea()->viewport();

    QTest::touchEvent(viewport, screen).press(0, centre, viewport);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(10, 0), viewport);
    w.canvas->setRulerShown(false);
    QTest::touchEvent(viewport, screen).move(0, centre + QPoint(20, 0), viewport);
    QTest::touchEvent(viewport, screen).release(0, centre + QPoint(20, 0), viewport);
    QVERIFY(!w.canvas->rulerShown());

    const QPoint again = showRuler(w);
    const QPointF before = w.canvas->rulerPlace()->pagePos;
    QTest::touchEvent(viewport, screen).press(0, again, viewport);
    QTest::touchEvent(viewport, screen).move(0, again + QPoint(30, 0), viewport);
    QTest::touchEvent(viewport, screen).release(0, again + QPoint(30, 0), viewport);
    QVERIFY(QLineF(w.canvas->rulerPlace()->pagePos, before + QPointF(30, 0)).length() < 1e-6);
}

void TestInput::lostReleaseAlongTheEdgeLeavesTheNextPressFree()
{
    // A stroke along the ruler whose release was lost (Wayland drops some): the next press, far
    // from the ruler, starts where the pen is, not on the edge.
    Window w;
    w.showPages(1);
    showRuler(w);
    const QLineF edge = topEdge(w);
    const qreal middle = w.canvas->ruler().centre.x();
    w.tablet(QEvent::TabletPress, {middle - 100, edge.y1() - 5}, 1.0);
    w.tablet(QEvent::TabletMove, {middle, edge.y1() - 3}, 1.0);
    const QPointF away(middle - 100, edge.y1() + 200);
    w.tabletStroke({away, away + QPointF(100, 20)}, {1.0, 1.0});

    QCOMPARE(w.elements().size(), size_t(2));
    QCOMPARE(w.stroke(0)->points.last().y(), edge.y1());
    QCOMPARE(w.stroke(1)->points.first(), away);
    QCOMPARE(w.stroke(1)->points.last(), away + QPointF(100, 20));
}

void TestInput::mouseOnTheRulerReachesTheCanvas()
{
    // The ruler shows over the view, but the pen and the mouse go through it to the page.
    Window w;
    w.showPages(1);
    showRuler(w);
    const QPointF onRuler = w.canvas->ruler().centre + QPointF(-100, 0);
    QWindow *window = w.window.windowHandle();
    const QPoint from = w.window.mapFromGlobal(w.canvas->toGlobal(onRuler)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, from + QPoint(40, 10));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + QPoint(40, 10));
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.first(), w.canvas->fromGlobal(w.window.mapToGlobal(QPointF(from))));
}

void TestInput::penOnTheRulerReachesTheCanvas()
{
    // The pen goes through the ruler to the page too, by the window, as the system sends it: the
    // window picks the widget under the pen, which takes another way than the mouse's.
    Window w;
    w.showPages(1);
    showRuler(w);
    QWindow *window = w.window.windowHandle();
    const QPoint from = w.window.mapFromGlobal(w.canvas->toGlobal(w.canvas->ruler().centre + QPointF(-100, 0))).toPoint();
    const QPoint to = from + QPoint(40, 10);
    const auto send = [&](QEvent::Type type, QPoint at, qreal pressure) {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type,
                           stylus(QPointingDevice::PointerType::Pen),
                           QPointF(at),
                           QPointF(window->mapToGlobal(at)),
                           pressure,
                           0,
                           0,
                           0,
                           0,
                           0,
                           Qt::NoModifier,
                           changed,
                           buttons);
        QCoreApplication::sendEvent(window, &event);
    };
    send(QEvent::TabletPress, from, 0.5);
    send(QEvent::TabletMove, to, 0.5);
    send(QEvent::TabletRelease, to, 0.0);
    QCOMPARE(w.elements().size(), size_t(1));
    // Within a pixel: at a fractional scale the window keeps the pen's position finer than a pixel.
    const QPointF first = w.stroke(0)->points.first();
    QVERIFY2((first - w.canvas->fromGlobal(w.window.mapToGlobal(QPointF(from)))).manhattanLength() < 1.0,
             qPrintable(QStringLiteral("%1, %2").arg(first.x()).arg(first.y())));
}

void TestInput::touchIsIgnoredWhileThePenIsNear()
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

void TestInput::touchIsIgnoredWhileThePenIsDown()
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

void TestInput::pinchIsIgnoredWhileThePenIsDown()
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

void TestInput::touchStopsWhenThePenComesNear()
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

void TestInput::touchStartedWhileThePenWasNearStaysIgnored()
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

void TestInput::fingerJoiningAnIgnoredTouchIsIgnored()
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

void TestInput::textToolEditsTheTopmostText()
{
    // Of texts lying over each other, the one seen on top opens; the other stays on the page.
    Window w;
    QInkDoc::Text text;
    text.m_font.setPointSizeF(20);
    text.m_transform = QTransform::fromTranslate(100, 100);
    for (const QString &words : {QStringLiteral("Below"), QStringLiteral("Above")}) {
        text.m_text = words;
        w.canvas->editor().document().pages.edit(0).appendElement(text.clone());
    }
    w.canvas->setCurrentTool(Tool::TEXT);

    w.tablet(QEvent::TabletPress, {110, 110}, 1.0);
    w.tablet(QEvent::TabletRelease, {110, 110}, 0.0);
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), QStringLiteral("Above"));
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestInput::textEditorTakesKeyboardInput()
{
    // What the on-screen keyboard needs: the open editor has the focus and takes input-method text.
    // The test platform has no on-screen keyboard to see come up.
    Window w;
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));
    w.canvas->setCurrentTool(Tool::TEXT);

    w.tablet(QEvent::TabletPress, {200, 200}, 1.0);
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);

    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QCOMPARE(QApplication::focusWidget(), edit);
    QVERIFY(edit->inputMethodQuery(Qt::ImEnabled).toBool());
    w.canvas->finishEditing();
    QVERIFY(!edit->isVisible());
}

namespace
{

// A finger tap at a canvas position, sent as the system sends touch: to the viewport.
void tap(Window &w, QPointingDevice *screen, QPointF canvasPos)
{
    w.useTestClock(); // down and up at one time, however slow the machine: a tap
    QWidget *viewport = w.scrollArea()->viewport();
    const QPoint at = w.canvas->toView(canvasPos).toPoint();
    QTest::touchEvent(viewport, screen).press(0, at, viewport);
    QTest::touchEvent(viewport, screen).release(0, at, viewport);
}

QPlainTextEdit *shownEditor(Window &w)
{
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    return edit && edit->isVisible() ? edit : nullptr;
}

}

void TestInput::fingerTapOpensTextWithTheTextTool()
{
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    QPointingDevice *screen = QTest::createTouchDevice();

    tap(w, screen, {200, 200});

    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);
    QVERIFY(qAbs(w.canvas->fromView(edit->pos()).x() - 200) <= 1);
}

void TestInput::fingerTapOnTextOpensIt()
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

void TestInput::fingerTapWithOtherToolsDoesNothing()
{
    Window w;
    QPointingDevice *screen = QTest::createTouchDevice();
    tap(w, screen, {200, 200});
    QVERIFY(w.elements().empty());
    QVERIFY(!shownEditor(w));
}

void TestInput::fingerDragDoesNotOpenText()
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

void TestInput::fingerTapWhileEditingEndsTheText()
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

void TestInput::fingerTapsOpenAndEndTextInTurn()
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

void TestInput::fingerTapIsIgnoredWhileThePenIsNear()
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

void TestInput::fingerTapInsideTheTextMovesTheCursor()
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

void TestInput::penInsideTheTextIsTheEditors()
{
    // The pen on the text being written is left to the editor (the system then clicks it there, which
    // moves the cursor); the canvas does not end the text. Outside it, the pen's lift ends it.
    Window w;
    w.canvas->setCurrentTool(Tool::TEXT);
    w.tablet(QEvent::TabletPress, {200, 200}, 1.0);
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    QPlainTextEdit *edit = shownEditor(w);
    QVERIFY(edit);
    QTest::keyClicks(edit, QStringLiteral("Hello"));

    const QPointF inside = QRectF(edit->geometry()).center();
    for (const QEvent::Type type : {QEvent::TabletPress, QEvent::TabletMove, QEvent::TabletRelease}) {
        const Qt::MouseButton button = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent
            event(type, stylus(QPointingDevice::PointerType::Pen), inside, w.canvas->mapToGlobal(inside), 1.0, 0, 0, 0, 0, 0, Qt::NoModifier, button, buttons);
        QApplication::sendEvent(w.canvas, &event);
        QVERIFY2(!event.isAccepted(), "left to the editor");
    }
    QVERIFY(shownEditor(w));
    QVERIFY(w.elements().empty());

    w.tablet(QEvent::TabletPress, {400, 500}, 1.0);
    w.tablet(QEvent::TabletRelease, {400, 500}, 0.0);
    QVERIFY(!shownEditor(w));
    QCOMPARE(w.elements().size(), size_t(1));
}

void TestInput::fingerTapThatScrollsOpensTextWhereItLifts()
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

void TestInput::pinchLiftedOneFingerAtATimeIsNoTap()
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

void TestInput::secondFingerOnItsOwnIsNoTap()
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

void TestInput::fingerTapBegunWhileThePenWasNearStaysIgnored()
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

void TestInput::pointerInputTapIsQuickAndStill()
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

void TestInput::textToolEditsTextItTouches()
{
    // With the text tool, touching existing text opens it for editing (taking it off the page until
    // editing ends); touching anywhere else starts new text.
    Window w;
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello");
    text.m_font.setPointSizeF(20);
    text.m_transform = QTransform::fromTranslate(100, 100);
    w.canvas->editor().document().pages.edit(0).appendElement(text.clone());
    w.canvas->setCurrentTool(Tool::TEXT);

    w.tablet(QEvent::TabletPress, {110, 110}, 1.0);
    w.tablet(QEvent::TabletRelease, {110, 110}, 0.0);
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    QVERIFY(w.elements().empty());
}

void TestInput::temporaryToolsShowAndGiveTheToolBack_data()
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

void TestInput::temporaryToolsShowAndGiveTheToolBack()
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

void TestInput::temporaryEraserShowsOnTheEraserButton()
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

void TestInput::panningKeepsTheSelection_data()
{
    QTest::addColumn<Tool>("chosen");
    QTest::addColumn<Qt::MouseButton>("button");

    QTest::newRow("middle button, select") << Tool::SELECT << Qt::MiddleButton;
    QTest::newRow("middle button, pen") << Tool::PEN << Qt::MiddleButton;
    QTest::newRow("hand tool") << Tool::HAND << Qt::LeftButton;
}

void TestInput::panningKeepsTheSelection()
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

void TestInput::otherButtonsDuringAStrokeChangeNothing()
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

void TestInput::pointerInputTurnsTabletEventsIntoPhases()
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

void TestInput::pointerInputLeavesOutTheMouseWhileThePenIsDown()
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

void TestInput::pointerInputLeavesOutTheMouseWhileThePenIsNear()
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

void TestInput::pointerInputLeavesOutTheMouseAFingerMade()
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

void TestInput::pointerInputPinchesOnlyWithTwoFingers()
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

void TestInput::toolActionsChooseTheTool()
{
    // Each tool action chooses its tool and is then the only tool action checked. The eraser and
    // select buttons show the eraser and the select tool chosen last.
    Window w;
    const QList<std::pair<QString, Tool>> tools = {{"Pen", Tool::PEN},
                                                   {"Highlighter", Tool::HIGHLIGHTER},
                                                   {"Line", Tool::LINE},
                                                   {"Arrow", Tool::ARROW},
                                                   {"Double Arrow", Tool::DOUBLE_ARROW},
                                                   {"Rectangle", Tool::RECT},
                                                   {"Square", Tool::SQUARE},
                                                   {"Ellipse", Tool::ELLIPSE},
                                                   {"Circle", Tool::CIRCLE},
                                                   {"Triangle", Tool::TRIANGLE},
                                                   {"Right Triangle", Tool::RIGHT_TRIANGLE},
                                                   {"Polygon", Tool::POLYGON},
                                                   {"Axes", Tool::AXES},
                                                   {"Text", Tool::TEXT},
                                                   {"Eraser", Tool::ERASER},
                                                   {"Stroke Eraser", Tool::STROKE_ERASER},
                                                   {"Select", Tool::SELECT},
                                                   {"Rectangular Select", Tool::RECT_SELECT},
                                                   {"Hand", Tool::HAND}};
    for (const auto &[text, tool] : tools) {
        QAction *toolAction = w.action(text);
        QVERIFY2(toolAction, qPrintable(text));
        toolAction->trigger();
        QCOMPARE(w.canvas->currentTool(), tool);
        QCOMPARE(w.checkedTool(), text);
    }

    QAction *strokeEraser = w.action(QStringLiteral("Stroke Eraser"));
    QAction *select = w.action(QStringLiteral("Select"));
    QAction *rectSelect = w.action(QStringLiteral("Rectangular Select"));
    QCOMPARE(w.menuButton(strokeEraser)->defaultAction(), strokeEraser);
    QCOMPARE(w.menuButton(select)->defaultAction(), rectSelect);
    select->trigger();
    QCOMPARE(w.menuButton(select)->defaultAction(), select);
}

void TestInput::choosingAToolFinishesTheText()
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

void TestInput::choosingAToolEndsAStrokeWhoseReleaseWasLost()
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

void TestInput::pressAfterALostReleaseStartsANewStroke()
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

void TestInput::gesturesTellWhatHappensInOrder_data()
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

void TestInput::gesturesTellWhatHappensInOrder()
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
        seen << what + QLatin1Char(' ') + name + (w.canvas->gestureUnderway() ? QStringLiteral(" down") : QStringLiteral(" up"));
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

void TestInput::penActionsSetThePen()
{
    // The colour, pen width, line pattern and pen cursor actions each set the pen, and the action
    // for the pen's setting is the only one of its kind checked. A window starts with a black,
    // medium, solid pen.
    Window w;
    QCOMPARE(w.checked(colorTexts), QStringLiteral("black"));
    QCOMPARE(w.checked(widthTexts), QStringLiteral("Medium"));
    QCOMPARE(w.checked(patternTexts), QStringLiteral("solid line"));

    const QList<QColor> colors = {QInkDoc::black,
                                  QInkDoc::red,
                                  QInkDoc::green,
                                  QInkDoc::blue,
                                  QInkDoc::gray,
                                  QInkDoc::lightblue,
                                  QInkDoc::lightgreen,
                                  QInkDoc::magenta,
                                  QInkDoc::orange,
                                  QInkDoc::yellow,
                                  QInkDoc::white};
    for (qsizetype i = colors.size() - 1; i >= 0; --i) {
        QAction *colorAction = w.action(colorTexts.at(i));
        QVERIFY2(colorAction, qPrintable(colorTexts.at(i)));
        colorAction->trigger();
        QCOMPARE(w.canvas->penStyle().color, colors.at(i));
        QCOMPARE(w.checked(colorTexts), colorTexts.at(i));
    }

    const QList<qreal> widths = {0.42, 0.85, 1.41, 2.26, 5.67};
    for (qsizetype i = 0; i < widths.size(); ++i) {
        QAction *widthAction = w.action(widthTexts.at(i));
        QVERIFY2(widthAction, qPrintable(widthTexts.at(i)));
        widthAction->trigger();
        QCOMPARE(w.canvas->penStyle().width, widths.at(i));
        QCOMPARE(w.checked(widthTexts), widthTexts.at(i));
    }

    const QList<QVector<qreal>> patterns = {QInkDoc::solidLinePattern, QInkDoc::dashLinePattern, QInkDoc::dashDotLinePattern, QInkDoc::dotLinePattern};
    for (qsizetype i = patterns.size() - 1; i >= 0; --i) {
        QAction *patternAction = w.action(patternTexts.at(i));
        QVERIFY2(patternAction, qPrintable(patternTexts.at(i)));
        patternAction->trigger();
        QCOMPARE(w.canvas->penStyle().pattern, patterns.at(i));
        QCOMPARE(w.checked(patternTexts), patternTexts.at(i));
    }

    // The pen cursor is the cursor of the pen tool in use: the dot is larger than the pencil.
    w.action(QStringLiteral("Dot Cursor"))->trigger();
    QCOMPARE(w.canvas->penCursor(), Widget::Cursor::DOT);
    QCOMPARE(w.checked(cursorTexts), QStringLiteral("Dot Cursor"));
    QCOMPARE(w.canvas->cursor().pixmap().size(), QSize(48, 48));
    w.action(QStringLiteral("Pencil Cursor"))->trigger();
    QCOMPARE(w.canvas->penCursor(), Widget::Cursor::PENCIL);
    QCOMPARE(w.checked(cursorTexts), QStringLiteral("Pencil Cursor"));
    QCOMPARE(w.canvas->cursor().pixmap().size(), QSize(40, 40));
}

void TestInput::penActionsChangeTheSelection()
{
    // With a selection, choosing a colour, width or pattern changes the selection as well, each as
    // one undo step.
    Window w;
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    w.canvas->selectAll();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    const int depth = w.canvas->editor().undoStack().count();

    w.action(QStringLiteral("red"))->trigger();
    w.action(QStringLiteral("Thick"))->trigger();
    w.action(QStringLiteral("dash line"))->trigger();
    QCOMPARE(w.canvas->editor().undoStack().count(), depth + 3);

    w.canvas->letGoSelection();
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke);
    QCOMPARE(stroke->color, QInkDoc::red);
    QCOMPARE(stroke->penWidth, 2.26);
    QCOMPARE(stroke->pattern, QInkDoc::dashLinePattern);
}

void TestInput::verticalToolBarsAreAsWideAsHorizontalOnesAreHigh()
{
    // As wide as high exactly where the style's toolbar buttons are square, as Breeze's are; Fusion
    // makes them a pixel wider than high, and its vertical toolbars a pixel wider too. Buttons with
    // a list do not make a toolbar thicker either way.
    Window w;
    for (QToolBar *bar : w.window.findChildren<QToolBar *>()) {
        QCOMPARE(bar->orientation(), Qt::Horizontal);
        const int height = bar->height();
        const QSize plain = bar->widgetForAction(bar->actions().constFirst())->size();
        w.window.addToolBar(Qt::LeftToolBarArea, bar);
        QCOMPARE(bar->orientation(), Qt::Vertical);
        QTRY_COMPARE(bar->width(), height + plain.width() - plain.height());
        w.window.addToolBar(Qt::TopToolBarArea, bar);
    }
}

void TestInput::dropDownButtonsOpenTheirListFromTheArrowOnly_data()
{
    QTest::addColumn<Qt::ToolBarArea>("area");
    QTest::newRow("horizontal") << Qt::TopToolBarArea;
    QTest::newRow("vertical") << Qt::LeftToolBarArea;
}

void TestInput::dropDownButtonsOpenTheirListFromTheArrowOnly()
{
    // Add Page, the shapes, the erasers, the selections and the line patterns: the arrow opens the
    // list, the icon does what it shows.
    QFETCH(Qt::ToolBarArea, area);
    Window w;
    w.window.resize(2000, 1000); // room for every toolbar on one line, in any style
    QList<QToolButton *> dropDowns;
    for (QToolButton *button : w.window.findChildren<QToolButton *>()) {
        if (button->popupMode() == QToolButton::MenuButtonPopup) {
            dropDowns.append(button);
        }
    }
    QCOMPARE(dropDowns.size(), 5);
    for (QToolButton *button : dropDowns) {
        auto bar = qobject_cast<QToolBar *>(button->parentWidget());
        QVERIFY(bar);
        w.window.addToolBar(area, bar);
        QTRY_VERIFY(button->isVisible());
        QCoreApplication::processEvents();
        QVERIFY2(clickOpensMenu(button, arrowOf(button, bar->orientation())), qPrintable(button->objectName()));
        QVERIFY2(!clickOpensMenu(button, iconOf(button, bar->orientation())), qPrintable(button->objectName()));
        w.window.addToolBar(Qt::TopToolBarArea, bar);
    }
}

void TestInput::patternButtonShowsAndAppliesTheLastPattern()
{
    // Like the eraser and select buttons, the line pattern button shows the pattern chosen last,
    // and its icon chooses it.
    Window w;
    auto button = w.window.findChild<QToolButton *>(QStringLiteral("patternToolButton"));
    QVERIFY(button);
    QAction *dash = nullptr;
    for (QAction *action : w.window.findChildren<QAction *>()) {
        if (action->text() == QStringLiteral("dash line")) {
            dash = action;
        }
    }
    QVERIFY(dash);
    dash->trigger();
    QCOMPARE(button->icon().cacheKey(), dash->icon().cacheKey());
    QCOMPARE(button->toolTip(), dash->text());

    QSignalSpy chosen(dash, &QAction::triggered);
    QVERIFY(!clickOpensMenu(button, iconOf(button, Qt::Horizontal)));
    QCOMPARE(chosen.count(), 1);
    QVERIFY(clickOpensMenu(button, arrowOf(button, Qt::Horizontal)));
}

void TestInput::dropDownButtonLightsOnlyThePartUnderThePointer()
{
    Window w;
    auto button = w.window.findChild<DropDownButton *>(QStringLiteral("selectToolButton"));
    QVERIFY(button);
    const QImage icon = part(button, button->iconRect());
    const QImage arrow = part(button, button->arrowRect());
    hoverOver(button, arrowOf(button, Qt::Horizontal));
    QVERIFY(part(button, button->arrowRect()) != arrow);
    QCOMPARE(part(button, button->iconRect()), icon);
}

void TestInput::dropDownButtonIsUnlitAfterItsListCloses()
{
    // Its list takes the pointer: the button is not told when the pointer leaves it.
    Window w;
    auto button = w.window.findChild<DropDownButton *>(QStringLiteral("selectToolButton"));
    QVERIFY(button);
    const QImage unlit = part(button, button->rect());
    hoverOver(button, arrowOf(button, Qt::Horizontal));
    QVERIFY(clickOpensMenu(button, arrowOf(button, Qt::Horizontal)));
    // The test platform leaves the window inactive when a popup closes, which some styles show.
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));
    QTest::qWait(250);
    QCOMPARE(part(button, button->rect()), unlit);
}

void TestInput::highlighterShortcutIsEight()
{
    Window w;
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));
    QTest::keyClick(&w.window, Qt::Key_8);
    QCOMPARE(w.canvas->currentTool(), Tool::HIGHLIGHTER);
    QCOMPARE(w.checkedTool(), QStringLiteral("Highlighter"));
}

void TestInput::shortcutsWorkWithoutMenuBarAndToolBars()
{
    // Every tool, colour and pen width shortcut works while the menu bar and the toolbars are
    // hidden, as in full screen.
    Window w;
    w.window.menuBar()->hide();
    for (QToolBar *toolBar : w.window.findChildren<QToolBar *>()) {
        toolBar->hide();
    }
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));

    const QStringList toolTexts = {"Pen",
                                   "Highlighter",
                                   "Last Shape",
                                   "Line",
                                   "Arrow",
                                   "Double Arrow",
                                   "Rectangle",
                                   "Square",
                                   "Ellipse",
                                   "Circle",
                                   "Triangle",
                                   "Right Triangle",
                                   "Polygon",
                                   "Axes",
                                   "Text",
                                   "Eraser",
                                   "Stroke Eraser",
                                   "Select",
                                   "Rectangular Select",
                                   "Hand"};
    int shortcuts = 0;
    for (const QString &text : toolTexts + colorTexts + widthTexts) {
        QAction *textAction = w.action(text);
        QVERIFY2(textAction, qPrintable(text));
        if (textAction->shortcut().isEmpty()) {
            continue;
        }
        ++shortcuts;
        QSignalSpy triggered(textAction, &QAction::triggered);
        QTest::keySequence(&w.window, textAction->shortcut());
        QVERIFY2(triggered.size() == 1, qPrintable(text + QStringLiteral(" (") + textAction->shortcut().toString() + QLatin1Char(')')));
    }
    QCOMPARE(shortcuts, 19);
}

void TestInput::editActionsFollowTheSelection()
{
    // Cut, Copy, Delete, To the back and Rotate work on the selection, so they are enabled only
    // while there is one; Paste once something was copied.
    Window w;
    const QStringList selectionTexts = {"Cut", "&Copy", "Delete", "To the Back", "Rotate…"};
    const auto enabled = [&w](const QStringList &texts) {
        QStringList enabledTexts;
        for (const QString &text : texts) {
            if (w.action(text)->isEnabled()) {
                enabledTexts.append(text);
            }
        }
        return enabledTexts;
    };
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    QCOMPARE(enabled(selectionTexts), QStringList());

    // A lasso around the stroke.
    w.action(QStringLiteral("Select"))->trigger();
    w.tabletStroke({{80, 80}, {220, 80}, {220, 120}, {80, 120}, {80, 80}}, {1.0, 1.0, 1.0, 1.0, 1.0});
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(enabled(selectionTexts), selectionTexts);

    w.action(QStringLiteral("&Copy"))->trigger();
    QVERIFY(w.action(QStringLiteral("&Paste"))->isEnabled());

    w.action(QStringLiteral("Delete"))->trigger();
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
    QCOMPARE(enabled(selectionTexts), QStringList());

    w.action(QStringLiteral("&Paste"))->trigger();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(enabled(selectionTexts), selectionTexts);

    w.canvas->letGoSelection();
    QCOMPARE(enabled(selectionTexts), QStringList());
    w.canvas->selectAll();
    QCOMPARE(enabled(selectionTexts), selectionTexts);
    w.action(QStringLiteral("Cut"))->trigger();
    QCOMPARE(enabled(selectionTexts), QStringList());
    QVERIFY(w.action(QStringLiteral("&Paste"))->isEnabled());
}

void TestInput::statusBarFollowsTheCanvas()
{
    // The status bar shows the tool and what changes how it draws, the page in view, its paper
    // and the zoom, and whether the document is saved. It only shows: nothing in it can be used.
    Window w;
    const auto label = [&w](const char *name) {
        QLabel *found = w.window.statusBar()->findChild<QLabel *>(QLatin1String(name));
        return found ? found->text() : QStringLiteral("(no %1)").arg(QLatin1String(name));
    };
    const auto colorShown = [&w] {
        return !w.window.statusBar()->findChild<QLabel *>(QStringLiteral("colorStatus"))->isHidden();
    };
    QCOMPARE(label("toolStatus"), QStringLiteral("Pen"));
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Medium · Pressure"));
    QVERIFY(colorShown());
    // A tool a pen button lends while it is held is not shown: the bar would flicker.
    w.canvas->lendTool(Tool::ERASER);
    QCOMPARE(label("toolStatus"), QStringLiteral("Pen"));
    QVERIFY(colorShown());
    w.canvas->stopLendingTool();
    QCOMPARE(label("toolStatus"), QStringLiteral("Pen"));
    w.action(QStringLiteral("Thick"))->trigger();
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Thick · Pressure"));
    w.action(QStringLiteral("Pressure"))->trigger();
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Thick · No Pressure"));
    w.action(QStringLiteral("Pressure"))->trigger();
    w.action(QStringLiteral("Ellipse"))->trigger();
    w.action(QStringLiteral("Light Fill"))->trigger();
    QCOMPARE(label("toolStatus"), QStringLiteral("Ellipse"));
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Thick · Light Fill"));
    w.action(QStringLiteral("No Fill"))->trigger();
    AppSettings().remove(QStringLiteral("shapeFill"));
    w.action(QStringLiteral("Stroke Eraser"))->trigger();
    QCOMPARE(label("toolStatus"), QStringLiteral("Stroke Eraser"));
    QCOMPARE(label("toolDetailStatus"), QString());
    QVERIFY(!colorShown());

    // Moving the lasso changes only the hint at the left, so the window updates nothing else.
    w.action(QStringLiteral("Select"))->trigger();
    w.tablet(QEvent::TabletPress, {80, 80});
    QSignalSpy tool(w.canvas, &Widget::toolChanged);
    QSignalSpy pen(w.canvas, &Widget::penChanged);
    QSignalSpy state(w.canvas, &Widget::stateChanged);
    QSignalSpy statusText(w.canvas, &Widget::statusTextChanged);
    w.tablet(QEvent::TabletMove, {220, 80});
    w.tablet(QEvent::TabletMove, {220, 120});
    QCOMPARE(tool.size() + pen.size() + state.size(), 0);
    QCOMPARE(statusText.size(), 2);
    QVERIFY(w.statusShows(QStringLiteral("selecting all contained strokes")) || w.statusShows(QStringLiteral("selecting all intersecting strokes")));
    w.tablet(QEvent::TabletRelease, {220, 120}, 0.0);
    QVERIFY(!w.statusShows(QStringLiteral("selecting all contained strokes")) && !w.statusShows(QStringLiteral("selecting all intersecting strokes")));

    const QString paper = StatusText::paperName(QSizeF(w.canvas->editor().document().pages.at(0).width(), w.canvas->editor().document().pages.at(0).height()));
    const auto page = [&](int number, int pages) {
        return QStringLiteral("Page %1 / %2 · %3 · %4%")
            .arg(number)
            .arg(pages)
            .arg(paper)
            .arg(qRound(w.canvas->zoom() / RealSize::zoomFor(w.window.screen()) * 100));
    };
    // An untitled document with nothing to keep is new; saved ones say Saved (tst_commands).
    QCOMPARE(label("pageStatus"), page(1, 1));
    QCOMPARE(label("savedStatus"), QStringLiteral("New"));
    w.action(QStringLiteral("Add Page"))->trigger();
    QCOMPARE(label("pageStatus"), page(1, 2));
    QCOMPARE(label("savedStatus"), QStringLiteral("Unsaved"));
    w.canvas->undo();
    QCOMPARE(label("pageStatus"), page(1, 1));
    QCOMPARE(label("savedStatus"), QStringLiteral("New"));
    // The zoom is of the paper's real size.
    w.canvas->zoomTo(2.0 * RealSize::zoomFor(w.window.screen()));
    QTRY_COMPARE(label("pageStatus"), page(1, 1));
    QVERIFY(label("pageStatus").endsWith(QStringLiteral(" · 200%")));
}

void TestInput::textBeingTypedIsUnsaved()
{
    // Text being typed is not in the document until the editor closes, but it is work to keep.
    Window w;
    const auto saved = [&w] {
        return w.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text();
    };
    w.action(QStringLiteral("Text"))->trigger();
    w.tablet(QEvent::TabletPress, {200, 200});
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QCOMPARE(saved(), QStringLiteral("New")); // an empty editor holds nothing yet
    edit->insertPlainText(QStringLiteral("Hello"));
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
    w.action(QStringLiteral("Pen"))->trigger(); // closes the editor: the text goes on the page
    QVERIFY(!edit->isVisible());
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
    w.canvas->undo();
    QCOMPARE(saved(), QStringLiteral("New"));
}

void TestInput::statusBarFitsANarrowWindow_data()
{
    QTest::addColumn<qreal>("fontScale");
    QTest::newRow("font") << 1.0;
    QTest::newRow("larger font") << 1.4;
}

void TestInput::statusBarFitsANarrowWindow()
{
    // In a narrow window the hint keeps its words; the other parts give way, cut short with "…".
    QFETCH(qreal, fontScale);
    const QFont font = QApplication::font();
    const auto restoreFont = qScopeGuard([font] {
        QApplication::setFont(font);
    });
    QFont larger = font;
    larger.setPointSizeF(font.pointSizeF() * fontScale);
    QApplication::setFont(larger);
    Window w;
    w.action(QStringLiteral("Right Triangle"))->trigger();
    w.action(QStringLiteral("Very Thick"))->trigger();
    w.action(QStringLiteral("dash dot line"))->trigger();
    w.action(QStringLiteral("Solid Fill"))->trigger();
    AppSettings().remove(QStringLiteral("shapeFill"));
    w.canvas->setStatusText(QStringLiteral("selecting all intersecting strokes"));
    QCoreApplication::processEvents();
    QStatusBar *bar = w.window.statusBar();
    auto hint = bar->findChild<QLabel *>(QStringLiteral("hintStatus"));
    QVERIFY(hint);
    // Narrow for any font: only a little more than every part needs at its narrowest.
    w.window.resize(bar->minimumSizeHint().width() + 40, 600);
    QCoreApplication::processEvents();
    auto details = bar->findChild<QLabel *>(QStringLiteral("toolDetailStatus"));
    QVERIFY(details->width() < details->sizeHint().width());
    QVERIFY2(hint->width() >= hint->fontMetrics().horizontalAdvance(hint->text()), qPrintable(QString::number(hint->width())));
    QVERIFY(bar->width() <= w.window.width());
    for (QLabel *label : bar->findChildren<QLabel *>()) {
        if (label->isVisible()) {
            QVERIFY2(bar->rect().contains(label->geometry()), qPrintable(label->objectName()));
        }
    }
}

void TestInput::statusBarStaysPutAsNumbersChange()
{
    // The page part keeps the widest it has been, and the saved part is as wide as its longest
    // word: the parts left of them do not move as the zoom or the page number grows or shrinks.
    Window w;
    w.window.resize(1400, 800);
    auto page = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"));
    auto saved = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"));
    const qreal realSize = RealSize::zoomFor(w.window.screen());
    w.canvas->zoomTo(MAX_ZOOM);
    QTRY_VERIFY(page->text().endsWith(QStringLiteral(" %1%").arg(qRound(MAX_ZOOM / realSize * 100))));
    QCoreApplication::processEvents();
    const int wide = page->width();
    w.canvas->zoomTo(0.5 * realSize);
    QTRY_VERIFY(page->text().endsWith(QStringLiteral(" 50%")));
    QCoreApplication::processEvents();
    QCOMPARE(page->width(), wide);

    const int savedWidth = saved->width();
    w.action(QStringLiteral("Add Page"))->trigger();
    QCOMPARE(saved->text(), QStringLiteral("Unsaved"));
    QCoreApplication::processEvents();
    QCOMPARE(saved->width(), savedWidth);
}

void TestInput::statusBarKeepsUp()
{
    Window w;
    QStatusBar *bar = w.window.statusBar();
    auto page = bar->findChild<QLabel *>(QStringLiteral("pageStatus"));
    auto color = bar->findChild<QLabel *>(QStringLiteral("colorStatus"));

    // A pen button lending a tool and giving it back changes nothing shown: the swatch is not
    // made again.
    const qint64 swatch = color->pixmap().cacheKey();
    w.canvas->lendTool(Tool::ERASER);
    w.canvas->stopLendingTool();
    QCOMPARE(color->pixmap().cacheKey(), swatch);

    // Each zoom step shows at once, before the pages are drawn sharp; also where the page fits in
    // the view, and the step moves no scroll bar.
    w.window.resize(1000, 1000);
    const qreal realSize = RealSize::zoomFor(w.window.screen());
    w.canvas->zoomTo(0.2 * realSize);
    QTRY_VERIFY(page->text().endsWith(QStringLiteral(" 20%")));
    QCOMPARE(w.canvas->scrollArea()->verticalScrollBar()->maximum(), 0);
    const int before = qRound(w.canvas->zoom() / realSize * 100);
    w.canvas->zoomIn();
    const int after = qRound(w.canvas->zoom() / realSize * 100);
    QVERIFY(after != before);
    QVERIFY2(page->text().endsWith(QStringLiteral(" %1%").arg(after)), qPrintable(page->text()));

    // The page in view is the one in the middle of the view: a taller window can show another.
    w.action(QStringLiteral("Add Page"))->trigger();
    w.canvas->zoomTo(0.25);
    w.window.resize(1000, 400);
    QTRY_VERIFY(w.canvas->scrollArea()->verticalScrollBar()->maximum() > 0);
    w.canvas->scrollArea()->verticalScrollBar()->setValue(0);
    QTRY_VERIFY2(page->text().startsWith(QStringLiteral("Page 1 / 2")), qPrintable(page->text()));
    w.window.resize(1000, 1100);
    QTRY_VERIFY2(page->text().startsWith(QStringLiteral("Page 2 / 2")), qPrintable(page->text()));
}

void TestInput::paperIsNamed_data()
{
    QTest::addColumn<QSizeF>("points");
    QTest::addColumn<QString>("name");
    QTest::newRow("A4") << QSizeF(595.276, 841.89) << QStringLiteral("A4");
    QTest::newRow("A4 lying") << QSizeF(841.89, 595.276) << QStringLiteral("A4");
    QTest::newRow("A4 rounded") << QSizeF(595, 842) << QStringLiteral("A4");
    QTest::newRow("A5") << QSizeF(419.528, 595.276) << QStringLiteral("A5");
    QTest::newRow("Letter") << QSizeF(612, 792) << QStringLiteral("Letter");
    QTest::newRow("other") << QSizeF(283.465, 141.732) << QStringLiteral("100 × 50 mm");
}

void TestInput::paperIsNamed()
{
    QFETCH(QSizeF, points);
    QFETCH(QString, name);
    QCOMPARE(StatusText::paperName(points), name);
}

void TestInput::widthIsNamed()
{
    QCOMPARE(StatusText::widthName(0.42), QStringLiteral("Very Fine"));
    QCOMPARE(StatusText::widthName(1.41), QStringLiteral("Medium"));
    QCOMPARE(StatusText::widthName(5.67), QStringLiteral("Very Thick"));
    QCOMPARE(StatusText::widthName(3.0), QStringLiteral("3 pt"));
}

void TestInput::toolDetailsShowWhatChangesTheDrawing_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<QVector<qreal>>("pattern");
    QTest::addColumn<int>("fill");
    QTest::addColumn<bool>("pressure");
    QTest::addColumn<QString>("details");
    QTest::addColumn<bool>("colored");

    const QVector<qreal> solid = QInkDoc::solidLinePattern;
    const QVector<qreal> dashed = QInkDoc::dashLinePattern;
    QTest::newRow("pen") << Tool::PEN << solid << -1 << true << QStringLiteral("Medium · Pressure") << true;
    QTest::newRow("pen, dashed, no pressure") << Tool::PEN << dashed << -1 << false << QStringLiteral("Medium · dash line · No Pressure") << true;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER << dashed << -1 << true << QStringLiteral("Medium") << true;
    QTest::newRow("rectangle") << Tool::RECT << solid << -1 << true << QStringLiteral("Medium") << true;
    QTest::newRow("rectangle, filled") << Tool::RECT << dashed << 128 << true << QStringLiteral("Medium · dash line · Light Fill") << true;
    QTest::newRow("line, fill chosen") << Tool::LINE << solid << 255 << true << QStringLiteral("Medium") /* a line has no inside */ << true;
    QTest::newRow("polygon, filled") << Tool::POLYGON << solid << 255 << true << QStringLiteral("Medium · Solid Fill") << true;
    QTest::newRow("text") << Tool::TEXT << solid << -1 << true << QStringLiteral("Sans Serif 14 pt") << true;
    QTest::newRow("eraser") << Tool::ERASER << solid << -1 << true << QString() << false;
    QTest::newRow("stroke eraser") << Tool::STROKE_ERASER << solid << -1 << true << QString() << false;
    QTest::newRow("select") << Tool::SELECT << solid << -1 << true << QString() << false;
    QTest::newRow("rectangular select") << Tool::RECT_SELECT << solid << -1 << true << QString() << false;
    QTest::newRow("hand") << Tool::HAND << solid << -1 << true << QString() << false;
}

void TestInput::toolDetailsShowWhatChangesTheDrawing()
{
    // The tool's name is shown beside them, from its menu entry: a shape's is the shape's.
    QFETCH(Tool, tool);
    QFETCH(QVector<qreal>, pattern);
    QFETCH(int, fill);
    QFETCH(bool, pressure);
    QFETCH(QString, details);
    QFETCH(bool, colored);
    PenStyle pen;
    pen.color = Qt::red;
    pen.width = 1.41;
    pen.pattern = pattern;
    pen.fill = fill;
    pen.font = QFont(QStringLiteral("Sans Serif"), 14);
    QCOMPARE(StatusText::toolDetails(tool, pen, pressure), details);
    QCOMPARE(StatusText::usesColor(tool), colored);
}

void TestInput::windowHoldsEveryShortcut()
{
    // A shortcut works while the menu bar and the toolbars are hidden if the window holds its
    // action, as the test above shows for the tools, colours and pen widths. Every action with a
    // shortcut is held by the window.
    Window w;
    QStringList notHeld;
    for (QAction *action : w.window.findChildren<QAction *>()) {
        if (!action->shortcut().isEmpty() && !w.window.actions().contains(action)) {
            notHeld.append(action->text() + QStringLiteral(" (") + action->shortcut().toString() + QLatin1Char(')'));
        }
    }
    QCOMPARE(notHeld, QStringList());
    // Every key the system has for it, as Ctrl+W beside Ctrl+F4 on Windows.
    QAction *close = w.action(QStringLiteral("Close Window"));
    QCOMPARE(close->shortcuts(), QKeySequence::keyBindings(QKeySequence::Close));
}

// The manual says its tables list every shortcut, so they do, under the names the menus show.
void TestInput::manualListsEveryShortcut()
{
    QFile manual(QStringLiteral(QINK_TEST_DATA_DIR "/../../docs/QInkDoc.md"));
    QVERIFY(manual.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(manual.readAll());
    const QString tables = text.mid(text.indexOf(QStringLiteral("\n## Keyboard shortcuts")));
    QHash<QString, QString> names; // by shortcut
    const QRegularExpression row(QStringLiteral("^\\| ([^|]+) \\| (<kbd>.*) \\|$"), QRegularExpression::MultilineOption);
    const QRegularExpression keys(QStringLiteral("<kbd>[^<]+</kbd>(?:\\+<kbd>[^<]+</kbd>)*"));
    QStringList notOnWindows;
    for (const QRegularExpressionMatch &found : row.globalMatch(tables)) {
        const QString name = found.captured(1).section(QStringLiteral(" ("), 0, 0);
        if (found.captured(2).contains(QStringLiteral("mouse wheel"))) {
            continue; // no key
        }
        if (found.captured(2).contains(QStringLiteral("(not on Windows)"))) {
            notOnWindows.append(name);
        }
        for (const QRegularExpressionMatch &key : keys.globalMatch(found.captured(2))) {
            const QString shortcut = key.captured().remove(QStringLiteral("<kbd>")).remove(QStringLiteral("</kbd>"));
            QVERIFY2(!names.contains(shortcut), qPrintable(shortcut));
            names.insert(shortcut, name);
        }
    }
    QVERIFY(names.size() > 40);

    Window w;
    QStringList missing;
    QStringList listed;
    for (const QAction *action : w.window.actions()) {
        if (action->shortcuts().isEmpty()) {
            continue;
        }
        // Without what is in brackets: Page Down is "Page Down (Add Page)" on the last page.
        QString name = action->text().remove(QLatin1Char('&')).remove(QStringLiteral("…")).section(QStringLiteral(" ("), 0, 0);
        if (name == QStringLiteral("Last Shape")) {
            name = QStringLiteral("The shape chosen last"); // in no menu
        }
        const QList<QKeySequence> shortcuts = action->shortcuts();
        // One the manual gives is enough: some systems have more for the same.
        const bool there = std::any_of(shortcuts.cbegin(), shortcuts.cend(), [&](const QKeySequence &shortcut) {
            return names.value(shortcut.toString()).compare(name, Qt::CaseInsensitive) == 0;
        });
        if (there) {
            listed.append(name.toLower());
        } else {
            missing.append(name + QStringLiteral(" (") + QKeySequence::listToString(shortcuts) + QLatin1Char(')'));
        }
    }
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
    // Nor does it list one there is not.
    QStringList gone;
    for (const QString &name : std::as_const(names)) {
        if (!listed.contains(name.toLower()) && !notOnWindows.contains(name)) {
            gone.append(name);
        }
    }
    QVERIFY2(gone.isEmpty(), qPrintable(gone.join(QStringLiteral(", "))));
}

void TestInput::shapesButtonShowsTheShapeUsedLast()
{
    // The Shapes button shows the shape chosen last, and 2 chooses it again.
    Window w;
    QAction *line = w.action(QStringLiteral("Line"));
    QAction *ellipse = w.action(QStringLiteral("Ellipse"));
    QToolButton *button = w.menuButton(ellipse);
    QVERIFY(button);
    QCOMPARE(button->actions().size(), 15); // the eleven, then the fills
    QCOMPARE(button->defaultAction(), line);
    ellipse->trigger();
    QCOMPARE(button->defaultAction(), ellipse);
    w.action(QStringLiteral("Pen"))->trigger();
    QCOMPARE(button->defaultAction(), ellipse);
    w.action(QStringLiteral("Last Shape"))->trigger();
    QCOMPARE(w.canvas->currentTool(), Tool::ELLIPSE);
    QCOMPARE(w.checkedTool(), QStringLiteral("Ellipse"));
    // A shape a pen button lends is not chosen: the button keeps showing the one chosen.
    w.canvas->lendTool(Tool::AXES);
    QCOMPARE(button->defaultAction(), ellipse);
}

void TestInput::keyTwoChoosesLineAtFirst()
{
    Window w;
    QAction *lastShape = w.action(QStringLiteral("Last Shape"));
    QVERIFY(lastShape);
    QCOMPARE(lastShape->shortcut(), QKeySequence(Qt::Key_2));
    lastShape->trigger();
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    QVERIFY(w.action(QStringLiteral("Line"))->shortcut().isEmpty());
    QCOMPARE(w.action(QStringLiteral("Circle"))->shortcut(), QKeySequence(Qt::Key_3));
    QCOMPARE(w.action(QStringLiteral("Rectangle"))->shortcut(), QKeySequence(Qt::Key_4));
}

void TestInput::toolsMenuHasTheShapesInASubmenu()
{
    // Tools › Shapes holds the eleven, in the menu's order; Tools itself none of them.
    Window w;
    QMenu *tools = nullptr;
    for (QAction *action : w.window.menuBar()->actions()) {
        if (action->text() == QStringLiteral("&Tools")) {
            tools = action->menu();
        }
    }
    QVERIFY(tools);
    QMenu *shapes = nullptr;
    QStringList inTools;
    for (QAction *action : tools->actions()) {
        if (action->menu() && action->text() == QStringLiteral("Shapes")) {
            shapes = action->menu();
        }
        inTools.append(action->text());
    }
    QVERIFY(shapes);
    QStringList inShapes;
    for (QAction *action : shapes->actions()) {
        inShapes.append(action->text());
    }
    const QStringList eleven = {"Line", "Arrow", "Double Arrow", "Rectangle", "Square", "Ellipse", "Circle", "Triangle", "Right Triangle", "Polygon", "Axes"};
    QCOMPARE(inShapes, eleven + QStringList({"", "No Fill", "Light Fill", "Solid Fill"}));
    for (const QString &shape : eleven) {
        QVERIFY2(!inTools.contains(shape), qPrintable(shape));
    }
    QCOMPARE(inTools.indexOf(QStringLiteral("Shapes")), inTools.indexOf(QStringLiteral("Highlighter")) + 1);
}

void TestInput::fillIsChosenOnceForAllShapesMenus()
{
    // Tools › Shapes and the Shapes button offer the same three fills: choosing one in either
    // chooses it in both. A pen button's menu has none: what it lists are choices of the button.
    Window w;
    QAction *none = w.action(QStringLiteral("No Fill"));
    QAction *light = w.action(QStringLiteral("Light Fill"));
    QAction *solid = w.action(QStringLiteral("Solid Fill"));
    QVERIFY(none && light && solid);
    QVERIFY(none->isChecked());
    QCOMPARE(w.canvas->penStyle().fill, -1);
    QToolButton *button = w.menuButton(w.action(QStringLiteral("Ellipse")));
    QVERIFY(button->actions().contains(light));
    auto penButtons = w.window.findChild<QMenu *>(QStringLiteral("penButtonsMenu"));
    for (QAction *entry : penButtons->actions()) {
        QVERIFY(!allActions(entry->menu()).contains(light));
    }

    light->trigger();
    QVERIFY(light->isChecked());
    QVERIFY(!none->isChecked());
    QCOMPARE(w.canvas->penStyle().fill, 128);
    solid->trigger();
    QVERIFY(!light->isChecked());
    QCOMPARE(w.canvas->penStyle().fill, 255);
    none->trigger();
    QCOMPARE(w.canvas->penStyle().fill, -1);
    // Choosing a fill chooses no tool and changes no pen button.
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    AppSettings().remove(QStringLiteral("shapeFill"));
}

void TestInput::fillChosenIsKept()
{
    {
        Window w;
        w.action(QStringLiteral("Solid Fill"))->trigger();
    }
    Window again;
    QVERIFY(again.action(QStringLiteral("Solid Fill"))->isChecked());
    QCOMPARE(again.canvas->penStyle().fill, 255);
    AppSettings().remove(QStringLiteral("shapeFill"));
}

void TestInput::fillIsOneChoiceForEveryWindow()
{
    // As pressure: the fill chosen in one window is the fill of every window open.
    Window first;
    Window second;
    first.action(QStringLiteral("Solid Fill"))->trigger();
    QVERIFY(second.action(QStringLiteral("Solid Fill"))->isChecked());
    QCOMPARE(second.canvas->penStyle().fill, 255);
    AppSettings().remove(QStringLiteral("shapeFill"));
}

void TestInput::quickMenuSwitchesPressure()
{
    // The quick menu's Pressure button shows and switches the window's Pressure action, and leaves
    // the menu open, as the grid buttons do.
    Window w;
    QuickMenu *menu = w.openQuickMenu();
    QVERIFY(menu);
    auto button = menu->findChild<QToolButton *>(QStringLiteral("pressureButton"));
    QVERIFY(button);
    QVERIFY(button->isChecked());
    button->click();
    QVERIFY(!w.canvas->pressureEnabled());
    QVERIFY(!w.window.findChild<QAction *>(QStringLiteral("pressureAction"))->isChecked());
    QVERIFY(!button->isChecked());
    QVERIFY(menu->isVisible());
    menu->close();
    QTRY_VERIFY(!w.window.findChild<QuickMenu *>());

    menu = w.openQuickMenu();
    QVERIFY(menu);
    button = menu->findChild<QToolButton *>(QStringLiteral("pressureButton"));
    QVERIFY(!button->isChecked());
    button->click(); // and back on
    QVERIFY(w.canvas->pressureEnabled());
    QVERIFY(button->isChecked());
    menu->close();
}

void TestInput::quickMenuChoosesTools()
{
    // The quick menu's tool buttons choose a tool as the main window's actions do, and close the
    // menu. The button of the tool in use is checked.
    Window w;
    const QList<std::tuple<QString, Tool, QString>> tools = {{"penButton", Tool::PEN, "Pen"},
                                                             {"highlighterButton", Tool::HIGHLIGHTER, "Highlighter"},
                                                             {"rulerButton", Tool::LINE, "Line"},
                                                             {"circleButton", Tool::CIRCLE, "Circle"},
                                                             {"rectButton", Tool::RECT, "Rectangle"},
                                                             {"textButton", Tool::TEXT, "Text"},
                                                             {"eraserButton", Tool::ERASER, "Eraser"},
                                                             {"strokeEraserButton", Tool::STROKE_ERASER, "Stroke Eraser"},
                                                             {"selectButton", Tool::SELECT, "Select"},
                                                             {"rectSelectButton", Tool::RECT_SELECT, "Rectangular Select"},
                                                             {"handButton", Tool::HAND, "Hand"}};
    for (const auto &[name, tool, text] : tools) {
        QuickMenu *menu = w.openQuickMenu();
        QVERIFY(menu);
        auto button = menu->findChild<QToolButton *>(name);
        QVERIFY2(button, qPrintable(name));
        button->click();
        QCOMPARE(w.canvas->currentTool(), tool);
        QCOMPARE(w.checkedTool(), text);
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());

        menu = w.openQuickMenu();
        QVERIFY(menu);
        QVERIFY2(menu->findChild<QToolButton *>(name)->isChecked(), qPrintable(name));
        menu->close();
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());
    }
}

void TestInput::quickMenuChoosesColors()
{
    // The quick menu's colour buttons choose a colour as the main window's actions do, and close
    // the menu. The button of the colour in use is checked.
    Window w;
    const QList<std::tuple<QString, QColor, QString>> colors = {{"redButton", QInkDoc::red, "red"},
                                                                {"greenButton", QInkDoc::green, "green"},
                                                                {"blueButton", QInkDoc::blue, "blue"},
                                                                {"grayButton", QInkDoc::gray, "gray"},
                                                                {"lightblueButton", QInkDoc::lightblue, "lightblue"},
                                                                {"blackButton", QInkDoc::black, "black"}};
    for (const auto &[name, color, text] : colors) {
        QuickMenu *menu = w.openQuickMenu();
        QVERIFY(menu);
        auto button = menu->findChild<QToolButton *>(name);
        QVERIFY2(button, qPrintable(name));
        button->click();
        QCOMPARE(w.canvas->penStyle().color, color);
        QCOMPARE(w.checked(colorTexts), text);
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());

        menu = w.openQuickMenu();
        QVERIFY(menu);
        QVERIFY2(menu->findChild<QToolButton *>(name)->isChecked(), qPrintable(name));
        menu->close();
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());
    }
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

void TestInput::listGesturePenTapsAndDragsAtOnce()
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

void TestInput::listGestureMouseDragsAtOnce()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Mouse, {10, 10});
    gesture.move({10, 30});
    gesture.release({10, 30});
    QCOMPARE(log.events, QStringList({"dragStarted 10,10", "dragMoved 10,30", "dropped 10,30"}));
}

void TestInput::listGestureFingerScrollsWhenQuick()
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

void TestInput::listGestureFingerTapsWhenQuick()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    gesture.release({13, 10});
    QCOMPARE(log.events, QStringList({"tapped 13,10"}));
}

void TestInput::listGestureFingerDragsAfterHold()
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

void TestInput::listGestureFingerHoldWithoutMoveIsMenu()
{
    ListGesture gesture;
    GestureLog log(gesture);
    gesture.press(Source::Finger, {10, 10});
    QVERIFY(holdTimeOver(gesture));
    gesture.release({14, 10});
    QCOMPARE(log.events, QStringList({"menu 14,10"}));
}

void TestInput::listGestureCancelDoesNothing()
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

void sendMouse(QWidget *widget, QEvent::Type type, QPointF pos, Qt::MouseButton button = Qt::LeftButton)
{
    const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : button;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(button);
    QMouseEvent event(type, pos, widget->mapToGlobal(pos), changed, buttons, Qt::NoModifier);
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

void TestInput::panelListReadsPenMouseAndFinger()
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

void TestInput::panelListIgnoresEraserAndFingersNearThePen()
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

void TestInput::sidePanelRememberedWithTheWindow()
{
    const auto forget = [] {
        AppSettings().remove(QStringLiteral("MainWindow/windowState"));
        AppSettings().remove(QStringLiteral("MainWindow/sidePanelTab"));
    };
    forget();
    auto forgetAfter = qScopeGuard(forget);
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *panel = window.findChild<SidePanel *>();
        window.addDockWidget(Qt::RightDockWidgetArea, panel);
        panel->show();
        panel->tabs()->setCurrentIndex(1);
        QTRY_VERIFY(panel->isVisible());
        window.close();
    }
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    QTRY_VERIFY(panel->isVisible());
    QCOMPARE(window.dockWidgetArea(panel), Qt::RightDockWidgetArea);
    QCOMPARE(panel->tabs()->currentIndex(), 1); // Saved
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

void TestInput::penDragsAPageToANewPlace()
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

void TestInput::pageHeldWhileThePagesChangeIsLetGo()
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

void TestInput::mouseDragsAPage()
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

void TestInput::quickFingerScrollsTheList()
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

void TestInput::heldFingerDragsAPage()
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

void TestInput::fingerDoesNothingWhileThePenIsNear()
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

void TestInput::heldFingerOpensThePageMenu()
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

void TestInput::penSideButtonOpensThePageMenu()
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

void TestInput::rightClickOpensThePageMenu()
{
    PagesWindow w(2);
    sendMouse(w.list, QEvent::MouseButtonPress, w.centre(0), Qt::RightButton);
    sendMouse(w.list, QEvent::MouseButtonRelease, w.centre(0), Qt::RightButton);
    QTRY_VERIFY(w.menu());
    QCOMPARE(w.menuTexts(), pageMenuTexts);
    w.menu()->close();
}

void TestInput::eraserEndDoesNothingInTheList()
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

void TestInput::palmDoesNotEndAPenDrag()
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

void TestInput::releaseWithoutAButtonDrops()
{
    PagesWindow w(4);
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    sendTablet(w.list, QEvent::TabletRelease, w.gap(0), QPointingDevice::PointerType::Pen, Qt::NoButton);
    QCOMPARE(w.order(), QList<int>({3, 0, 1, 2}));
}

void TestInput::penLeavingCancelsTheDrag()
{
    PagesWindow w(4);
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    Window::proximity(false);
    sendTablet(w.list, QEvent::TabletRelease, w.gap(0));
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
}

void TestInput::penComingNearEndsAFingerHold()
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
void TestInput::heldPageIsFramed()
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

void TestInput::pageDroppedOutsideTheListStays()
{
    PagesWindow w(4);
    const QPointF overCanvas = w.list->mapFromGlobal(w.canvas->toGlobal(QPointF(300, 100)));
    sendTablet(w.list, QEvent::TabletPress, w.centre(3));
    sendTablet(w.list, QEvent::TabletMove, w.gap(0));
    sendTablet(w.list, QEvent::TabletMove, overCanvas);
    sendTablet(w.list, QEvent::TabletRelease, overCanvas);
    QCOMPARE(w.order(), QList<int>({0, 1, 2, 3}));
}

void TestInput::pageHeldAtTheEdgeKeepsScrolling()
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

void TestInput::savedListMenuByButtonsNotByEraser()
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
void TestInput::lostPenReleaseEndsTheDrag()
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

void TestInput::penDragsASavedItemOntoThePage()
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

void TestInput::heldFingerDragsASavedItem()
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

void TestInput::savedItemDroppedOutsideTheViewDoesNothing()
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

void TestInput::savedItemDroppedOnTheDeskLandsOnTheNearestPage()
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
void TestInput::selectionOverThePanelLeavesAScrolledPage()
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
void TestInput::selectionDraggedOntoSavedInANarrowWindow()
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
void TestInput::selectionTouchingThePanelGoesToIt()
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
void TestInput::selectionTouchingThePanelAndBackMoves()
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
void TestInput::selectionNearTheViewsEdgeMovesWithThePanelClosed()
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
void TestInput::selectionStartingAtThePanelMoves()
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
void TestInput::selectionTouchingThePanelOnPagesMoves()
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

void TestInput::selectionDraggedOntoSavedIsKept()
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

void TestInput::selectionDraggedOverTheSavedTabSwitches()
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

void TestInput::selectionDraggedOutAndBackMoves()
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

void TestInput::selectionDraggedOutWithTheDockClosedGoesBack()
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

void TestInput::selectionDroppedOnTheSavedTabIsKept()
{
    KeepWindow w(0);
    QTabBar *tabBar = w.panel->tabs()->tabBar();
    const QPointF overTab = w.canvasPos(tabBar, tabBar->tabRect(1).center());
    w.grab();
    w.tablet(QEvent::TabletMove, overTab);
    w.tablet(QEvent::TabletRelease, overTab);
    QCOMPARE(w.store.snippets().size(), 1);
    QCOMPARE(w.canvas->editor().selection().boundingRect(), w.box);
}

// Moving on over the tab's name is no rest: it does not switch.
void TestInput::sweepingOverTheSavedTabDoesNotSwitch()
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
void TestInput::selectionDraggedOutGoesBackExactly()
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

void TestInput::pageMenuActsOnThatPage()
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

void TestInput::dragOfASelectionIsShownThenDone_data()
{
    QTest::addColumn<QPointF>("grab"); // from the box's corner, in its size
    QTest::newRow("moved") << QPointF(0.5, 0.5);
    QTest::newRow("resized") << QPointF(1.0, 1.0);
}

void TestInput::dragOfASelectionIsShownThenDone()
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

void TestInput::selectionLetGoKeepsNoPicture()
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

QTEST_MAIN(TestInput)
void TestInput::screenDensityFallsBack_data()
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

void TestInput::screenDensityFallsBack()
{
    // A screen that reports no believable size is taken to have the usual 96 pixels per inch.
    QFETCH(qreal, reported);
    QFETCH(qreal, used);
    QCOMPARE(RealSize::pixelsPerInch(reported), used);
}

void TestInput::calibrationIsKeptPerScreen()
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

void TestInput::realSizeIsOneHundredPercent()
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

void TestInput::zoomShownFollowsTheScreen()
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

void TestInput::calibrationDialogMeasuresTenCentimetres()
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

void TestInput::calibrationShowsInEveryWindow()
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

void TestInput::screenIsKnownByItsMonitor_data()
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

void TestInput::screenIsKnownByItsMonitor()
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

void TestInput::calibrationOutOfRangeIsClamped()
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

void TestInput::zoomShownFollowsTheScreenDensity()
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

void TestInput::calibrationDialogCalibratesItsOwnScreen()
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

void TestInput::zoomIsKeptWhenTheWindowIsShownAgain()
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

void TestInput::scrollingReadsNoSettings()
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

void TestInput::realSizeIsReachedAboveTheZoomLimit()
{
    // On a screen of so many pixels an inch that real size lies above the zoom limit, the limit
    // rises to it, and no further.
    Window w;
    w.canvas->setMaxZoom(12.0);
    w.canvas->zoomTo(12.0);
    QCOMPARE(w.canvas->zoom(), 12.0);
    w.canvas->zoomIn();
    QCOMPARE(w.canvas->zoom(), 12.0);
    w.canvas->setMaxZoom(MAX_ZOOM);
    w.canvas->zoomTo(12.0);
    QCOMPARE(w.canvas->zoom(), MAX_ZOOM);
}

void TestInput::fingerFlickGlides()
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

void TestInput::slowDragDoesNotGlide()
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

void TestInput::restBeforeLiftDoesNotGlide()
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

void TestInput::fingerCatchesGlideAndDrags()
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

void TestInput::catchingTapWritesNoText()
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

void TestInput::repeatedFlicksGoFurther()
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

void TestInput::penStopsGlideAndDraws()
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

void TestInput::penNearStopsGlide()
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

void TestInput::palmStartsNoGlide()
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

void TestInput::pinchStartsNoGlide()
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

void TestInput::rulerMoveStartsNoGlide()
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

void TestInput::glideStopsAtTheEnd()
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

void TestInput::newDocumentStopsGlide()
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

void TestInput::handToolFlickGlides()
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

void TestInput::handToolSlowDragDoesNotGlide()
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

// A touchpad's scroll event over the canvas, of a phase, moving the pages by pixels: its turn, in
// eighths of a degree, is what moves them that far (a notch's worth, 120, is the system's step).
static void touchpad(Window &w, Qt::ScrollPhase phase, QPoint pixels = QPoint())
{
    const QPointF pos(300, 200);
    const int step = w.verticalScrollBar()->singleStep() * QApplication::wheelScrollLines();
    QVERIFY(120 % step == 0 || step % 120 == 0);
    const QPoint angle = pixels * 120 / step;
    QVERIFY(angle * step / 120 == pixels);
    QWheelEvent event(onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), pixels, angle, Qt::NoButton, Qt::NoModifier, phase, false);
    QApplication::sendEvent(w.canvas, &event);
    QVERIFY(event.isAccepted());
}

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

void TestInput::touchpadFlickGlides()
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

void TestInput::touchpadMomentumReplacesGlide()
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

void TestInput::momentumBeforeEndGetsNoGlide()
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

void TestInput::touchpadScrollFollowsOneToOne()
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

void TestInput::wheelNotchScrollsOneStepSmoothly()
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

void TestInput::quickNotchesScrollFurther()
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

void TestInput::fineWheelLeftToTheScrollArea()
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

void TestInput::wheelNotchWithPixelsIsANotch()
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

void TestInput::wheelStopsGlide()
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

void TestInput::newFileStopsGlide()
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

void TestInput::pageJumpStopsGlide()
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

void TestInput::frameClockAsksForOneFrameATick()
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

void TestInput::hideStopsGlide()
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

void TestInput::touchpadMovesAsTheScrollAreaDid()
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

void TestInput::touchpadBeginMoves()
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

void TestInput::fineWheelStaysFine()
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

void TestInput::scrollBarStopsWheelMove()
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

void TestInput::shortcutDuringAGestureKeepsTheInk_data()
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

void TestInput::shortcutDuringAGestureKeepsTheInk()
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

void TestInput::imageDroppedDuringAGestureIsShown()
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

void TestInput::deleteDuringADragDeletesTheSelection()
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

void TestInput::selectToolPressLetsGoAShownSelection()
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

void TestInput::writingOnAnotherPageLeavesTheSelection()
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

void TestInput::selectionReachingOverTheNextPageMovesFromThere()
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

void TestInput::selectionLetGoOutsideItsPageComesBack_data()
{
    QTest::addColumn<QPointF>("travel");
    QTest::newRow("right of the page") << QPointF(500, 0);
    QTest::newRow("left of the page") << QPointF(-220, 0);
    QTest::newRow("in the gap below") << QPointF(0, 565);
    QTest::newRow("past the corner") << QPointF(500, 565);
}

void TestInput::selectionLetGoOutsideItsPageComesBack()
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

void TestInput::everyElementLetGoMeetsItsPage()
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

void TestInput::resizedOrRotatedSelectionMeetsItsPage()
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

void TestInput::pastedOutsideItsPageComesBack()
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

void TestInput::imageDroppedOutsideItsPageComesBack()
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

void TestInput::zoomDuringADragKeepsItsStart_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::newRow("line") << Tool::LINE;
    QTest::newRow("rectangle") << Tool::RECT;
    QTest::newRow("ellipse") << Tool::ELLIPSE;
    QTest::newRow("rectangular select") << Tool::RECT_SELECT;
}

void TestInput::zoomDuringADragKeepsItsStart()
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

#include "tst_input.moc"
