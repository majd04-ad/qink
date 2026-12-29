// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the ruler under fingers, and for lines drawn along its edge.

#include "app/canvas/widget.h"
#include "app/input/penbuttons.h"
#include "app/ui/mainwindow.h"
#include "apptests.h"
#include "core/editing/commands.h"
#include "core/model/stroke.h"
#include "fingers.h"
#include "inputwindow.h"
#include "testaccess.h"

#include <QPointingDevice>
#include <QScrollBar>
#include <QTabletEvent>
#include <QTest>
#include <QTransform>
#include <QWindow>

#include <cmath>

using QInkDoc::Stroke;
using Tool = Widget::Tool;

class TestRulerInput : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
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
};

void TestRulerInput::initTestCase()
{
    prepareAppTests();
}

void TestRulerInput::init()
{
    settingsOfANewUser();
}

namespace
{

// A position turned by degrees about a centre, clockwise on the screen.
QPoint turnedAbout(QPointF centre, QPointF pos, qreal degrees)
{
    return (centre + QTransform().rotate(degrees).map(pos - centre)).toPoint();
}

}

void TestRulerInput::oneFingerOnTheRulerMovesIt()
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

void TestRulerInput::twoFingersOnTheRulerTurnIt()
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

void TestRulerInput::touchBesideTheRulerScrolls()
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

void TestRulerInput::touchOnTheRulerWhileThePenIsNearDoesNothing()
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

void TestRulerInput::rulerDragStopsWhenThePenComesNear()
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

void TestRulerInput::thirdFingerStopsTheTurn()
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

void TestRulerInput::wobblyStrokeAlongTheEdgeComesOutStraight()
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

void TestRulerInput::oneCentimetreOnTheRulerIsOneOnThePage_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("0.5") << 0.5;
    QTest::newRow("1") << 1.0;
    QTest::newRow("3") << 3.0;
    QTest::newRow("4") << 4.0;
}

void TestRulerInput::oneCentimetreOnTheRulerIsOneOnThePage()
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

void TestRulerInput::zoomWhileDrawingAlongTheEdgeKeepsToIt()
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

void TestRulerInput::pageAddedWhileDraggingTheRulerKeepsItOnItsPage()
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

void TestRulerInput::pageRemovedWhileDraggingTheRulerKeepsItOnItsPage()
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

void TestRulerInput::fingerOnTheRulerOverTheDeskMovesIt()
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

void TestRulerInput::pressAndHoldLendsTheEraserWhereThePenIs()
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
    QCOMPARE(TestAccess::lastToolPos(w.canvas), pen);
    w.tablet(QEvent::TabletRelease, pen, 0.0);
}

void TestRulerInput::highlighterSnapsToo()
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

void TestRulerInput::strokeAwayFromTheEdgeIsUnchanged_data()
{
    QTest::addColumn<qreal>("offset"); // above the top edge; negative: below it, on the ruler
    QTest::newRow("on the ruler's middle") << -37.0;
    QTest::newRow("40 px off it") << 40.0;
}

void TestRulerInput::strokeAwayFromTheEdgeIsUnchanged()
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

void TestRulerInput::strokeStartedNearTheEdgeStaysOnItWhenItWandersOff()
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

void TestRulerInput::otherToolsDoNotSnap_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("lasso") << Tool::SELECT;
    QTest::newRow("eraser") << Tool::ERASER;
    QTest::newRow("line") << Tool::LINE;
}

void TestRulerInput::otherToolsDoNotSnap()
{
    QFETCH(Tool, tool);
    Window w;
    w.showPages(1);
    w.canvas->setCurrentTool(tool);
    showRuler(w);
    const QList<QPointF> path = alongTheTop(w, 6, 8);
    w.tablet(QEvent::TabletPress, path.at(0));
    w.tablet(QEvent::TabletMove, path.at(1));
    QCOMPARE(TestAccess::lastToolPos(w.canvas), path.at(1));
    w.tablet(QEvent::TabletRelease, path.at(1), 0.0);
}

void TestRulerInput::hiddenRulerDoesNotSnap()
{
    Window w;
    w.showPages(1);
    showRuler(w);
    const QList<QPointF> path = alongTheTop(w, 6, 8);
    w.canvas->setRulerShown(false);
    w.tabletStroke(path, QList<qreal>(11, 1.0));
    QCOMPARE(w.stroke(0)->points.at(1), path.at(1));
}

void TestRulerInput::holdOnTheEdgeLeavesTheNextStrokeFree()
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

void TestRulerInput::rulerPutAwayUnderAFingerThenLifted()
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

void TestRulerInput::lostReleaseAlongTheEdgeLeavesTheNextPressFree()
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

void TestRulerInput::mouseOnTheRulerReachesTheCanvas()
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

void TestRulerInput::penOnTheRulerReachesTheCanvas()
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

QTEST_MAIN(TestRulerInput)

#include "tst_rulerinput.moc"
