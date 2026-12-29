// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for what the pen and the mouse draw and write on the canvas: strokes, pressure, the
// highlighter, shapes as they are dragged, and texts begun with a tap of the pen.

#include "app/appsettings.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "inputwindow.h"
#include "lookcompare.h"
#include "testaccess.h"

#include <QApplication>
#include <QFile>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTabletEvent>
#include <QTest>
#include <QTransform>
#include <QWindow>
#include <QtMath>

#include <cmath>
#include <utility>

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

class TestPen : public QObject
{
    Q_OBJECT

private Q_SLOTS:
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
    void zoomWhileDrawingKeepsTheInk();
    void pressBesideThePagesDoesNothing_data();
    void pressBesideThePagesDoesNothing();
    void strokeGoesOnBesideThePages();
    void hoveringKeepsTheCursor();
    void textToolEditsTextItTouches();
    void textToolEditsTheTopmostText();
    void textEditorTakesKeyboardInput();
    void penInsideTheTextIsTheEditors();
};

void TestPen::initTestCase()
{
    prepareAppTests();
}

void TestPen::init()
{
    settingsOfANewUser();
}

void TestPen::strokeEndsWhereThePenLifts()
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

void TestPen::penDrawsWithPressure()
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

void TestPen::penWithoutPressureDrawsAtFullWidth()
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

void TestPen::pressureSwitchedDuringAStrokeChangesTheNextStroke()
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

void TestPen::pressureActionSwitchesPressure()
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

void TestPen::pressureIsRememberedBetweenWindows()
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

void TestPen::pressureChoiceOutlivesAnotherWindowClosing()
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

void TestPen::pressureSwitchedInOneWindowIsSwitchedInEvery()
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

void TestPen::showingAWindowAgainKeepsItsPressure()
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

void TestPen::highlighterDrawsSeeThroughStrokesOfOneWidth()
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

void TestPen::highlighterStaysOnItsPage()
{
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    const QInkDoc::PageLayout layout = w.canvas->pageLayout();
    w.tabletStroke({layout.toCanvas(QPointF(500, 100), 0), layout.toCanvas(QPointF(700, 100), 0)}, {1.0, 1.0});
    QCOMPARE(w.stroke(0)->points.last().x(), w.canvas->editor().document().pages.at(0).width());
}

void TestPen::highlighterIsEvenWhereItCrossesItself()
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

void TestPen::highlighterLooksWhileDrawnAsAfterwards()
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

void TestPen::pageRemovedWhileDrawingEndsTheStrokeFirst_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("pen") << Tool::PEN;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER;
    QTest::newRow("rectangle") << Tool::RECT;
}

void TestPen::pageRemovedWhileDrawingEndsTheStrokeFirst()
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

void TestPen::shapeLetGoOnAPageOutOfViewGoesOntoIt()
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
    QVERIFY(TestAccess::renderer(w.canvas).buffers().at(0).isNull());
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    QCOMPARE(w.elements(0).size(), size_t(1));
}

void TestPen::highlighterTooShortToSeeIsADot()
{
    // As with the pen: a stroke shorter than a page unit is kept as a dot, one point.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    w.tabletStroke({{100.0, 100.0}, {100.3, 100.2}, {100.5, 100.4}}, {1.0, 1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(1));
    QCOMPARE(w.stroke(0)->points.size(), 1);
    QCOMPARE(w.stroke(0)->pressures.size(), 1);
}

void TestPen::secondPressOfADoubleClickDraws()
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

void TestPen::lightDotIsDrawnAndUndoneWhole()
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

void TestPen::lightDotStaysWholeBesideAnUndoneStroke()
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

void TestPen::penTapWithTheSelectToolSelects_data()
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

void TestPen::penTapWithTheSelectToolSelects()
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

void TestPen::smallDragWithTheSelectToolIsNoTap()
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

void TestPen::tapWithAShapeToolAddsNothing_data()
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

void TestPen::tapWithAShapeToolAddsNothing()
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

void TestPen::shapeOfNoSizeAddsNothing()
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
    const QPointF grid = w.canvas->pageLayout().toCanvas(TestAccess::pagePosToGrid(w.canvas, {200, 200}), 0);
    w.tabletStroke({grid - QPointF(3, 3), grid + QPointF(3, 3)}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(0));
    // A tap between two points of the grid, whose tremor goes from the one to the other.
    QPointF between = grid;
    while (TestAccess::pagePosToGrid(w.canvas, w.canvas->pageLayout().toPage(between, 0))
           == TestAccess::pagePosToGrid(w.canvas, w.canvas->pageLayout().toPage(grid, 0))) {
        between += QPointF(1, 0);
    }
    w.tabletStroke({between - QPointF(1, 0), between + QPointF(1, 0)}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(0));
}

void TestPen::smallShapeIsDrawn()
{
    Window w;
    w.canvas->setCurrentTool(Tool::RECT);
    w.tabletStroke({{200, 200}, {205, 200}}, {1.0, 1.0}); // flat, but not a tap
    w.tabletStroke({{250, 200}, {254, 204}}, {1.0, 1.0});
    QCOMPARE(w.elements().size(), size_t(2));
}

void TestPen::polygonCornerTappedTwiceIsOneCorner()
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

void TestPen::shortStrokesZoomedInStayStrokes_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("pen") << Tool::PEN;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER;
}

void TestPen::shortStrokesZoomedInStayStrokes()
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

void TestPen::highlighterLeavesNothingOfTheLastHighlight()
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

void TestPen::toolsWithAnOverlayGoDownWithoutAPause_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<bool>("zoomAfterPicking");
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER << false;
    QTest::newRow("highlighter, then a zoom") << Tool::HIGHLIGHTER << true;
    QTest::newRow("ruler") << Tool::LINE << false;
    QTest::newRow("circle") << Tool::CIRCLE << false;
    QTest::newRow("rectangle") << Tool::RECT << false;
}

void TestPen::toolsWithAnOverlayGoDownWithoutAPause()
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
    ToolOverlay &overlay = TestAccess::overlay(w.canvas);
    // Its pixels' place in memory: another one's, or a copy's, are elsewhere while these are held.
    const auto pixels = [&overlay] {
        return overlay.pixmap().toImage().constBits();
    };
    const uchar *ready = pixels();
    QVERIFY(ready);
    QCOMPARE(overlay.pixmap().size(), TestAccess::renderer(w.canvas).buffers().at(0).size());
    const QPointF pos = w.canvas->pageLayout().toCanvas(QPointF(100.0, 100.0), 0);
    w.tablet(QEvent::TabletPress, pos);
    QCOMPARE(pixels(), ready);
    w.tablet(QEvent::TabletMove, pos + QPointF(50.0, 10.0));
    QCOMPARE(pixels(), ready);
    w.tablet(QEvent::TabletRelease, pos + QPointF(50.0, 10.0), 0.0);
}

void TestPen::overlayIsReadyWhileAToolThatUsesItIsChosen()
{
    // The overlay the highlighter and the shape tools show their gestures on is made when one of
    // them is chosen and when a zoom settles, of the size of the page's buffer, so that the pen
    // does not wait for it when it goes down. These tools share it, a pen-down keeps it, and it is
    // let go when another tool is chosen.
    Window w;
    ToolOverlay &overlay = TestAccess::overlay(w.canvas);
    const auto fitsPage = [&] {
        const QPixmap &buffer = TestAccess::renderer(w.canvas).buffers().at(w.canvas->currentPage());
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

void TestPen::overlayClearsOnlyThePartsDrawnOn()
{
    // Clearing what a gesture drew clears around the parts it drew on, not the box around them: a
    // long diagonal highlight would clear most of the page when the pen is lifted.
    Window w;
    w.canvas->setCurrentTool(Tool::HIGHLIGHTER);
    ToolOverlay &overlay = TestAccess::overlay(w.canvas);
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

void TestPen::emptyOverlayTakesMemoryOnlyAsItIsDrawnOn()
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
    QPixmap made = TestAccess::renderer(w.canvas).emptyOverlay(0);
    const qint64 bytes = qint64(made.width()) * made.height() * 4;
    QVERIFY(bytes > 40'000'000);
    const qint64 taken = resident() - before;
    QVERIFY2(taken < bytes / 4, qPrintable(QStringLiteral("%1 of %2 bytes").arg(taken).arg(bytes)));
    made.fill(QColor(0, 0, 0, 1));
    QVERIFY(resident() - before > bytes / 2); // that is what filling it takes
#endif
}

void TestPen::shapeLeavesNothingWhereItWas_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<QPointF>("large"); // where the pen is dragged first, from (300, 300)
    QTest::addColumn<QPointF>("small"); // and then
    QTest::newRow("slanted ruler") << Tool::LINE << QPointF(550, 480) << QPointF(320, 310);
    QTest::newRow("circle") << Tool::CIRCLE << QPointF(450, 300) << QPointF(320, 300);
}

void TestPen::shapeLeavesNothingWhereItWas()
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

void TestPen::shapeDraggedAcrossAZoomShowsWholeOnItsPage()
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

void TestPen::shapeRepaintsOnlyWhatChangesAsItIsDragged()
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

void TestPen::highlighterStartedBetweenPagesDrawsOnThePageItReaches()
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

void TestPen::zoomWhileHighlightingKeepsTheHighlight()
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

void TestPen::penRepaintsAsItMoves()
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

void TestPen::zoomWhileDrawingKeepsTheInk()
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

// At zoom 1 the page (595 wide) lies in the middle of the viewport (984 wide): x below 190 is the
// grey margin beside it, where the events go to the viewport, not to the canvas.

void TestPen::pressBesideThePagesDoesNothing_data()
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
void TestPen::pressBesideThePagesDoesNothing()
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
void TestPen::hoveringKeepsTheCursor()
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
void TestPen::strokeGoesOnBesideThePages()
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

void TestPen::textToolEditsTheTopmostText()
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

void TestPen::textEditorTakesKeyboardInput()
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

void TestPen::penInsideTheTextIsTheEditors()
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

void TestPen::textToolEditsTextItTouches()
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

QTEST_MAIN(TestPen)

#include "tst_pen.moc"
