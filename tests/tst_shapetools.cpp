// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the pen's strokes at the page's edges and for the shape tools, sent to a real canvas.

#include "app/canvas/tools/shapegeometry.h"
#include "app/canvas/widget.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/model/stroke.h"
#include "testcanvas.h"

#include <QScrollBar>
#include <QTest>

using QInkDoc::Stroke;
using State = Widget::State;

class TestShapeTools : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void shiftPressedDuringADragIsSeen();
    void penStopsAtPageEdge_data();
    void penStopsAtPageEdge();
    void penResumesOnReturnToPage();
    void penDownOffPage_data();
    void penDownOffPage();
    void shapesStayOnPage_data();
    void shapesStayOnPage();
    void everyShapeIsOneStrokeOfThePen_data();
    void everyShapeIsOneStrokeOfThePen();
    void shiftDrawsASquare();
    void closedShapesTakeTheFill_data();
    void closedShapesTakeTheFill();
    void polygonTakesTheFillOnlyClosed();
    void polygonClosesOnTheFirstCorner();
    void polygonLeftOpenIsKeptWhenTheToolChanges();
    void polygonLeftOpenIsKeptWhenEditingFinishes();
    void polygonOfOneCornerLeavesNothing();
    void polygonNeedsThreeCornersToClose();
    void polygonShowsBetweenTaps();
    void polygonOnAnotherPageStartsAgain();
    void polygonPendingIsUndoneWhole();
    void squareShapesStaySquareAtThePageEdge_data();
    void squareShapesStaySquareAtThePageEdge();
    void shapePreviewFollowsThePen();
    void filledShapePreviewLeavesNoFillBehind();
};

void TestShapeTools::initTestCase()
{
    prepareAppTests();
}

void TestShapeTools::shiftPressedDuringADragIsSeen()
{
    // And let go again: the shape follows at the next move.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    const auto drag = [&](bool shiftAtTheEnd) {
        canvas.pen(QEvent::MouseButtonPress, {100, 100});
        canvas.pen(QEvent::MouseMove, {150, 200});
        QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
        canvas.pen(QEvent::MouseMove, {160, 220});
        if (!shiftAtTheEnd) {
            QTest::keyRelease(canvas.widget, Qt::Key_Shift);
        }
        canvas.pen(QEvent::MouseMove, {170, 230});
        canvas.pen(QEvent::MouseButtonRelease, {170, 230});
        if (shiftAtTheEnd) {
            QTest::keyRelease(canvas.widget, Qt::Key_Shift);
        }
        return canvas.stroke(0, canvas.page().elements().size() - 1)->points.boundingRect().size();
    };
    QCOMPARE(drag(true), QSizeF(130, 130));
    QCOMPARE(drag(false), QSizeF(70, 130));

    // At once, not only as the pen lifts: the eraser takes the next stroke whole.
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({{300, 300}, {400, 300}});
    const size_t count = canvas.page().elements().size();
    canvas.widget->setCurrentTool(Widget::Tool::ERASER);
    canvas.pen(QEvent::MouseButtonPress, {350, 250});
    QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
    canvas.pen(QEvent::MouseMove, {350, 300});
    QTest::keyRelease(canvas.widget, Qt::Key_Shift);
    canvas.pen(QEvent::MouseButtonRelease, {350, 300});
    QCOMPARE(canvas.page().elements().size(), count - 1);
}

// A pen stroke stays on the page it started on. When the pen leaves the page, the line ends exactly
// at the page edge and the pen draws nothing until it comes back.
void TestShapeTools::penStopsAtPageEdge_data()
{
    QTest::addColumn<QList<QPointF>>("path");
    QTest::addColumn<QPointF>("edge");
    QTest::newRow("down across the gap onto the next page") << QList<QPointF>({{100, 800}, {100, 830}, {100, 870}, {100, 900}}) << QPointF(100, 842);
    QTest::newRow("out of the side of the page") << QList<QPointF>({{500, 100}, {550, 100}, {650, 100}, {700, 150}}) << QPointF(595, 100);
}

void TestShapeTools::penStopsAtPageEdge()
{
    QFETCH(QList<QPointF>, path);
    QFETCH(QPointF, edge);

    Canvas canvas{QString()};
    canvas.twoPages();
    const int depth = canvas.stack().count();

    canvas.draw(path);
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QVERIFY(canvas.page(1).elements().empty());
    const QPolygonF points = canvas.stroke(0, 0)->points;
    QCOMPARE(points.first(), path.first());
    QCOMPARE(points.last(), edge);
    for (const QPointF &point : points) {
        QVERIFY2(QRectF(0, 0, 595, 842).contains(point), qPrintable(QStringLiteral("point %1,%2 is off the page").arg(point.x()).arg(point.y())));
    }
    QCOMPARE(canvas.stack().count(), depth + 1);
}

void TestShapeTools::penResumesOnReturnToPage()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    const QByteArray before = snapshot(canvas.document());
    const int depth = canvas.stack().count();

    // Off the bottom of page 0, along the next page, and back up onto page 0.
    canvas.draw({{100, 800}, {100, 830}, {100, 870}, {200, 900}, {200, 830}, {200, 800}});
    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    QVERIFY(canvas.page(1).elements().empty());
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({{100, 800}, {100, 830}, {100, 842}}));
    QCOMPARE(canvas.stroke(0, 1)->points.first(), QPointF(200, 842));
    QCOMPARE(canvas.stroke(0, 1)->points.last(), QPointF(200, 800));

    // Both parts came from one pen stroke, so they are undone together.
    QCOMPARE(canvas.stack().count(), depth + 1);
    canvas.stack().undo();
    QCOMPARE(snapshot(canvas.document()), before);
}

// A pen put down off the pages (here in the 10 pixel gap below page 0, which ends at 842) draws
// on the first page it moves onto, starting at that page's edge, and then stays on that page.
void TestShapeTools::penDownOffPage_data()
{
    QTest::addColumn<QList<QPointF>>("path");
    QTest::addColumn<int>("pageNum");
    QTest::addColumn<QPolygonF>("points"); // on that page

    QTest::newRow("down onto the next page") << QList<QPointF>({{100, 846}, {100, 860}, {100, 900}}) << 1 << QPolygonF({{100, 0}, {100, 8}, {100, 48}});
    QTest::newRow("up onto the page above") << QList<QPointF>({{100, 846}, {100, 830}, {100, 800}}) << 0 << QPolygonF({{100, 842}, {100, 830}, {100, 800}});
    QTest::newRow("down, then back up past the gap") << QList<QPointF>({{100, 846}, {100, 900}, {100, 800}}) << 1 << QPolygonF({{100, 0}, {100, 48}, {100, 0}});
}

void TestShapeTools::penDownOffPage()
{
    QFETCH(QList<QPointF>, path);
    QFETCH(int, pageNum);
    QFETCH(QPolygonF, points);

    Canvas canvas{QString()};
    canvas.twoPages();
    // Show the bottom of page 0 and the top of page 1, where the pen is (only pages in view have
    // their buffers drawn).
    canvas.area.verticalScrollBar()->setValue(500);
    canvas.widget->updateAllPageBuffers(true);
    const int depth = canvas.stack().count();

    canvas.draw(path);
    QCOMPARE(canvas.page(pageNum).elements().size(), size_t(1));
    QVERIFY(canvas.page(1 - pageNum).elements().empty());
    const QPolygonF drawn = canvas.stroke(pageNum, 0)->points;
    QCOMPARE(drawn.first(), points.first());
    QCOMPARE(drawn.last(), points.last());
    QVERIFY(drawn.contains(points.at(1)));
    QCOMPARE(canvas.stack().count(), depth + 1);
}

// Ruler lines, circles and rectangles stay whole on their page (595 x 842): dragged past the
// edge, the ruler line ends where it meets the edge, the rectangle's corner stops at the edge,
// and the circle's radius stops where the circle touches the edge.
void TestShapeTools::shapesStayOnPage_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<QPointF>("from");
    QTest::addColumn<QPointF>("to");
    QTest::addColumn<QPointF>("expected"); // a point the shape has

    QTest::newRow("line down across the gap") << Widget::Tool::LINE << QPointF(100, 700) << QPointF(100, 900) << QPointF(100, 842);
    QTest::newRow("line out of the corner") << Widget::Tool::LINE << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("arrow out of the corner") << Widget::Tool::ARROW << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("double arrow out of the corner") << Widget::Tool::DOUBLE_ARROW << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("rectangle out of the corner") << Widget::Tool::RECT << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 842);
    QTest::newRow("square out of the corner") << Widget::Tool::SQUARE << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 795);
    QTest::newRow("ellipse out of the corner") << Widget::Tool::ELLIPSE << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 771);
    QTest::newRow("circle past the bottom") << Widget::Tool::CIRCLE << QPointF(300, 800) << QPointF(300, 900) << QPointF(258, 800);
    QTest::newRow("triangle out of the corner") << Widget::Tool::TRIANGLE << QPointF(500, 700) << QPointF(700, 900) << QPointF(547.5, 700);
    QTest::newRow("right triangle out of the corner") << Widget::Tool::RIGHT_TRIANGLE << QPointF(500, 700) << QPointF(700, 900) << QPointF(500, 842);
    QTest::newRow("axes out of the corner") << Widget::Tool::AXES << QPointF(500, 700) << QPointF(700, 900) << QPointF(595, 700);
}

void TestShapeTools::everyShapeIsOneStrokeOfThePen_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<Shape>("shape");
    QTest::newRow("line") << Widget::Tool::LINE << Shape::Line;
    QTest::newRow("arrow") << Widget::Tool::ARROW << Shape::Arrow;
    QTest::newRow("double arrow") << Widget::Tool::DOUBLE_ARROW << Shape::DoubleArrow;
    QTest::newRow("rectangle") << Widget::Tool::RECT << Shape::Rectangle;
    QTest::newRow("square") << Widget::Tool::SQUARE << Shape::Square;
    QTest::newRow("ellipse") << Widget::Tool::ELLIPSE << Shape::Ellipse;
    QTest::newRow("circle") << Widget::Tool::CIRCLE << Shape::Circle;
    QTest::newRow("triangle") << Widget::Tool::TRIANGLE << Shape::Triangle;
    QTest::newRow("right triangle") << Widget::Tool::RIGHT_TRIANGLE << Shape::RightTriangle;
    QTest::newRow("axes") << Widget::Tool::AXES << Shape::Axes;
}

void TestShapeTools::everyShapeIsOneStrokeOfThePen()
{
    // Each shape is one stroke in the pen's colour, width and line pattern, pressed fully all along.
    QFETCH(Widget::Tool, tool);
    QFETCH(Shape, shape);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // canvas positions are page positions
    const QVector<qreal> dashed{4.0, 2.0};
    canvas.widget->setPenColor(Qt::red);
    canvas.widget->setPenWidth(3.0);
    canvas.widget->setPenPattern(dashed);
    canvas.widget->setCurrentTool(tool);
    // Every shape of this drag fits on the page, the circle around its start too.
    canvas.draw({QPointF(200, 200), QPointF(250, 225), QPointF(300, 250)});

    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const Stroke *stroke = canvas.stroke(0, 0);
    QVERIFY(stroke);
    const QPolygonF expected = shapePoints(shape, QPointF(200, 200), QPointF(300, 250), 3.0, false);
    QCOMPARE(stroke->points.size(), expected.size());
    for (qsizetype i = 0; i < expected.size(); ++i) {
        QVERIFY2(QLineF(stroke->points.at(i), expected.at(i)).length() < 1e-6, qPrintable(QStringLiteral("point %1").arg(i)));
    }
    QCOMPARE(stroke->pressures.size(), expected.size());
    for (const qreal pressure : stroke->pressures) {
        QCOMPARE(pressure, 1.0);
    }
    QCOMPARE(stroke->color, QColor(Qt::red));
    QCOMPARE(stroke->penWidth, 3.0);
    QCOMPARE(stroke->pattern, dashed);
}

void TestShapeTools::shiftDrawsASquare()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // canvas positions are page positions
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
    const auto letGo = qScopeGuard([&canvas] {
        QTest::keyRelease(canvas.widget, Qt::Key_Shift);
    });
    QCOMPARE(qApp->queryKeyboardModifiers(), Qt::ShiftModifier);
    canvas.draw({QPointF(100, 100), QPointF(150, 125), QPointF(200, 150)});
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, shapePoints(Shape::Square, QPointF(100, 100), QPointF(200, 150), canvas.stroke(0, 0)->penWidth, false));
}

void TestShapeTools::closedShapesTakeTheFill_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<bool>("closed");
    QTest::newRow("line") << Widget::Tool::LINE << false;
    QTest::newRow("arrow") << Widget::Tool::ARROW << false;
    QTest::newRow("double arrow") << Widget::Tool::DOUBLE_ARROW << false;
    QTest::newRow("rectangle") << Widget::Tool::RECT << true;
    QTest::newRow("square") << Widget::Tool::SQUARE << true;
    QTest::newRow("ellipse") << Widget::Tool::ELLIPSE << true;
    QTest::newRow("circle") << Widget::Tool::CIRCLE << true;
    QTest::newRow("triangle") << Widget::Tool::TRIANGLE << true;
    QTest::newRow("right triangle") << Widget::Tool::RIGHT_TRIANGLE << true;
    QTest::newRow("axes") << Widget::Tool::AXES << false;
}

void TestShapeTools::closedShapesTakeTheFill()
{
    // The fill chosen fills the shapes that have an inside; lines, arrows and axes have none.
    QFETCH(Widget::Tool, tool);
    QFETCH(bool, closed);
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(tool);
    canvas.widget->setShapeFill(128);
    canvas.draw({QPointF(200, 200), QPointF(250, 225), QPointF(300, 250)});
    canvas.widget->setShapeFill(-1);
    canvas.draw({QPointF(200, 400), QPointF(250, 425), QPointF(300, 450)});

    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    QCOMPARE(canvas.stroke(0, 0)->fill, closed ? 128 : -1);
    QCOMPARE(canvas.stroke(0, 1)->fill, -1);
}

void TestShapeTools::shapesStayOnPage()
{
    QFETCH(Widget::Tool, tool);
    QFETCH(QPointF, from);
    QFETCH(QPointF, to);
    QFETCH(QPointF, expected);

    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(tool);
    canvas.draw({from, (from + to) / 2, to});

    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QVERIFY(canvas.page(1).elements().empty());
    const QPolygonF points = canvas.stroke(0, 0)->points;
    bool hasExpected = false;
    for (const QPointF &point : points) {
        QVERIFY2(QRectF(0, 0, 595, 842).contains(point), qPrintable(QStringLiteral("point %1,%2 is off the page").arg(point.x()).arg(point.y())));
        hasExpected = hasExpected || QLineF(point, expected).length() < 0.01;
    }
    QVERIFY2(hasExpected, qPrintable(QStringLiteral("no point at %1,%2").arg(expected.x()).arg(expected.y())));
}

namespace
{

// A polygon tool on two pages at zoom 1, where canvas positions on page 0 are page positions.
struct PolygonCanvas : Canvas {
    PolygonCanvas()
        : Canvas(QString())
    {
        twoPages();
        widget->setCurrentTool(Widget::Tool::POLYGON);
    }

    void tap(QPointF pos)
    {
        pen(QEvent::MouseButtonPress, pos);
        pen(QEvent::MouseButtonRelease, pos);
    }
};

}

void TestShapeTools::polygonClosesOnTheFirstCorner()
{
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({200, 200});
    QVERIFY(canvas.page(0).elements().empty());
    canvas.tap({103, 102}); // near the first corner
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100), QPointF(200, 200), QPointF(100, 100)}));
    QCOMPARE(canvas.stroke(0, 0)->pressures, QVector<qreal>(4, 1.0));
    canvas.stack().undo();
    QVERIFY(canvas.page(0).elements().empty());
    // The next tap starts a new polygon.
    canvas.tap({300, 300});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(canvas.page(0).elements().empty());
}

void TestShapeTools::polygonTakesTheFillOnlyClosed()
{
    PolygonCanvas canvas;
    canvas.widget->setShapeFill(255);
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({200, 200});
    canvas.tap({103, 102}); // closes it
    canvas.tap({300, 300});
    canvas.tap({400, 300});
    canvas.widget->setCurrentTool(Widget::Tool::PEN); // keeps it open
    QCOMPARE(canvas.page(0).elements().size(), size_t(2));
    QCOMPARE(canvas.stroke(0, 0)->fill, 255);
    QCOMPARE(canvas.stroke(0, 1)->fill, -1);
}

void TestShapeTools::polygonLeftOpenIsKeptWhenTheToolChanges()
{
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({200, 200});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100), QPointF(200, 200)}));
}

void TestShapeTools::polygonLeftOpenIsKeptWhenEditingFinishes()
{
    // As before the document is saved, replaced or the window closed.
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.widget->finishEditing();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100)}));
}

void TestShapeTools::polygonOfOneCornerLeavesNothing()
{
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(canvas.page(0).elements().empty());
}

void TestShapeTools::polygonNeedsThreeCornersToClose()
{
    // Near the first corner with only two, a tap would draw back over the same line: it adds nothing.
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({102, 101});
    QVERIFY(canvas.page(0).elements().empty());
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100)}));
}

void TestShapeTools::polygonShowsBetweenTaps()
{
    PolygonCanvas canvas;
    canvas.tap({100, 300});
    canvas.tap({300, 300});
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    const qreal scale = image.devicePixelRatio();
    const QColor page = canvas.page(0).backgroundColor();
    QVERIFY(image.pixelColor((QPointF(200, 300) * scale).toPoint()) != page); // the first edge
    QCOMPARE(image.pixelColor((QPointF(200, 320) * scale).toPoint()), page); // beside it
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    // Ended, it is a stroke on the page, shown as the others are.
    QVERIFY(pictureOfAll(*canvas.widget).pixelColor((QPointF(200, 300) * scale).toPoint()) != page);
}

void TestShapeTools::polygonOnAnotherPageStartsAgain()
{
    // A polygon stays on its page: a tap on another ends it, open, and starts a new one there.
    PolygonCanvas canvas;
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.tap({100, 900}); // page 1
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(100, 100), QPointF(200, 100)}));
    canvas.tap({200, 900});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page(1).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(1, 0)->points, QPolygonF({QPointF(100, 48), QPointF(200, 48)}));
}

void TestShapeTools::polygonPendingIsUndoneWhole()
{
    // Undo while corners wait ends the polygon first and undoes it whole: the page it is on stays,
    // and nothing waits on a page undo could take away.
    PolygonCanvas canvas;
    canvas.tap({100, 900}); // page 1, which the last command on the stack added
    canvas.tap({200, 900});
    canvas.widget->undo();
    QCOMPARE(canvas.document().pages.size(), size_t(2));
    QVERIFY(canvas.page(1).elements().empty());
    canvas.widget->undo(); // now page 1 goes
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    canvas.tap({100, 100});
    canvas.tap({200, 100});
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    // Redo, while corners wait, ends them too.
    canvas.widget->setCurrentTool(Widget::Tool::POLYGON);
    canvas.stack().undo();
    canvas.tap({300, 300});
    canvas.tap({400, 300});
    canvas.widget->redo();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points, QPolygonF({QPointF(300, 300), QPointF(400, 300)}));
}

void TestShapeTools::squareShapesStaySquareAtThePageEdge_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::addColumn<bool>("shift");
    QTest::newRow("square") << Widget::Tool::SQUARE << false;
    QTest::newRow("rectangle with shift") << Widget::Tool::RECT << true;
    QTest::newRow("ellipse with shift") << Widget::Tool::ELLIPSE << true;
}

void TestShapeTools::squareShapesStaySquareAtThePageEdge()
{
    // Dragged past the page's corner, a square stays square and a circle round, as large as the
    // page has room for: 95 across from x 500 to the edge at 595.
    QFETCH(Widget::Tool, tool);
    QFETCH(bool, shift);
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(tool);
    if (shift) {
        QTest::keyPress(canvas.widget, Qt::Key_Shift, Qt::ShiftModifier);
    }
    const auto letGo = qScopeGuard([&canvas, shift] {
        if (shift) {
            QTest::keyRelease(canvas.widget, Qt::Key_Shift);
        }
    });
    canvas.draw({QPointF(500, 700), QPointF(600, 800), QPointF(700, 900)});
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const QRectF box = canvas.stroke(0, 0)->points.boundingRect();
    QVERIFY2(qAbs(box.width() - 95.0) < 1e-6 && qAbs(box.height() - 95.0) < 1e-6, qPrintable(QStringLiteral("%1 x %2").arg(box.width()).arg(box.height())));
    QVERIFY(QRectF(0, 0, 595, 842).contains(box));
}

void TestShapeTools::shapePreviewFollowsThePen()
{
    // While the ruler is dragged, its line is drawn up to the pen, at any display scale (ctest
    // runs these tests at 125% too). At 125% it used to end at 80% of the way, at 200% halfway.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::LINE);
    canvas.pen(QEvent::MouseButtonPress, {100, 400});
    canvas.pen(QEvent::MouseMove, {300, 400});
    canvas.pen(QEvent::MouseMove, {500, 400});
    QCOMPARE(canvas.widget->currentState(), State::SHAPING);
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {500, 400});

    const qreal scale = image.devicePixelRatio(); // the image has device pixels
    const QColor page = canvas.page().backgroundColor();
    QVERIFY(image.pixelColor((QPointF(490, 400) * scale).toPoint()) != page); // the line, near the pen
    QCOMPARE(image.pixelColor((QPointF(300, 410) * scale).toPoint()), page); // off the line
}

void TestShapeTools::filledShapePreviewLeavesNoFillBehind()
{
    // A filled rectangle dragged large, then small: where the large one's inside was, the page
    // shows again; the small one is filled.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::RECT);
    canvas.widget->setShapeFill(255);
    canvas.pen(QEvent::MouseButtonPress, {100, 300});
    canvas.pen(QEvent::MouseMove, {300, 450});
    canvas.pen(QEvent::MouseMove, {500, 600});
    canvas.pen(QEvent::MouseMove, {200, 400});
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {200, 400});

    const qreal scale = image.devicePixelRatio();
    const QColor page = canvas.page().backgroundColor();
    QVERIFY(image.pixelColor((QPointF(150, 350) * scale).toPoint()) != page); // inside the small one
    QCOMPARE(image.pixelColor((QPointF(350, 500) * scale).toPoint()), page); // where only the large one was
}

QTEST_MAIN(TestShapeTools)

#include "tst_shapetools.moc"
