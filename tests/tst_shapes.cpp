// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/shapegeometry.h"
#include "app/canvas/tools/shapetool.h"

#include <QLineF>
#include <QPolygonF>
#include <QTest>

#include <cmath>
#include <optional>
#include <utility>

namespace
{

const QPointF S(100, 100);
const QPointF E(200, 150);

// Turned by degrees counterclockwise as seen on the screen, where y points down.
QPointF turned(QPointF v, qreal degrees)
{
    const qreal a = qDegreesToRadians(degrees);
    return QPointF(v.x() * std::cos(a) + v.y() * std::sin(a), -v.x() * std::sin(a) + v.y() * std::cos(a));
}

QPointF unit(QPointF v)
{
    return v / std::hypot(v.x(), v.y());
}

// The end of one side of an arrowhead at tip, on a shaft pointing in direction, of length length.
QPointF headSide(QPointF tip, QPointF direction, qreal length, qreal degrees)
{
    return tip + length * turned(unit(direction), degrees);
}

void compareFuzzy(const QPolygonF &actual, const QPolygonF &expected)
{
    QCOMPARE(actual.size(), expected.size());
    for (qsizetype i = 0; i < actual.size(); ++i) {
        QVERIFY2(QLineF(actual.at(i), expected.at(i)).length() < 1e-9,
                 qPrintable(QStringLiteral("point %1: (%2, %3), expected (%4, %5)")
                                .arg(i)
                                .arg(actual.at(i).x())
                                .arg(actual.at(i).y())
                                .arg(expected.at(i).x())
                                .arg(expected.at(i).y())));
    }
}

}

class TestShapes : public QObject
{
    Q_OBJECT

private slots:
    void shapeToolsAreTheirShapes();
    void line();
    void arrow();
    void doubleArrow();
    void rectangle();
    void square();
    void ellipse();
    void circle();
    void triangle();
    void rightTriangle();
    void polygonHasNoPoints();
    void axes();
    void shiftTurnsLinesIn15DegreeSteps();
    void shiftMakesRectangleASquare();
    void shiftMakesEllipseACircle();
    void arrowHeadIsAtMostHalfTheShaft();
    void aDragThatDoesNotMoveHasNoNaN();
};

void TestShapes::line()
{
    QCOMPARE(shapePoints(Shape::Line, S, E, 1.0, false), QPolygonF({S, E}));
}

void TestShapes::arrow()
{
    const qreal head = 10.0; // 4 pen widths and 6 points
    compareFuzzy(shapePoints(Shape::Arrow, S, E, 1.0, false), QPolygonF({S, E, headSide(E, E - S, head, 150), E, headSide(E, E - S, head, -150)}));
}

void TestShapes::doubleArrow()
{
    const qreal head = 10.0;
    compareFuzzy(
        shapePoints(Shape::DoubleArrow, S, E, 1.0, false),
        QPolygonF({headSide(S, S - E, head, 150), S, headSide(S, S - E, head, -150), S, E, headSide(E, E - S, head, 150), E, headSide(E, E - S, head, -150)}));
}

void TestShapes::rectangle()
{
    QCOMPARE(shapePoints(Shape::Rectangle, S, E, 1.0, false), QPolygonF({S, QPointF(100, 150), E, QPointF(200, 100), S}));
}

void TestShapes::square()
{
    // Sides as long as the drag's longer side, in the drag's direction.
    QCOMPARE(shapePoints(Shape::Square, S, E, 1.0, false), QPolygonF({S, QPointF(100, 200), QPointF(200, 200), QPointF(200, 100), S}));
    QCOMPARE(shapePoints(Shape::Square, S, QPointF(70, 20), 1.0, false), QPolygonF({S, QPointF(100, 20), QPointF(20, 20), QPointF(20, 100), S}));
}

void TestShapes::ellipse()
{
    const QPolygonF points = shapePoints(Shape::Ellipse, S, E, 1.0, false);
    QCOMPARE(points.size(), 101);
    QCOMPARE(points.last(), points.first());
    // In the box of the drag: centre (150, 125), half axes 50 and 25.
    for (const QPointF &p : points) {
        const qreal x = (p.x() - 150.0) / 50.0;
        const qreal y = (p.y() - 125.0) / 25.0;
        QVERIFY(std::abs(x * x + y * y - 1.0) < 1e-9);
    }
}

void TestShapes::circle()
{
    // Around the start, through the end.
    const QPolygonF points = shapePoints(Shape::Circle, S, E, 1.0, false);
    QCOMPARE(points.size(), 101);
    QVERIFY(QLineF(points.first(), E).length() < 1e-9);
    QVERIFY(QLineF(points.last(), points.first()).length() < 1e-9);
    const qreal radius = QLineF(S, E).length();
    for (const QPointF &p : points) {
        QVERIFY(std::abs(QLineF(S, p).length() - radius) < 1e-9);
    }
}

void TestShapes::triangle()
{
    QCOMPARE(shapePoints(Shape::Triangle, S, E, 1.0, false), QPolygonF({QPointF(100, 150), QPointF(150, 100), E, QPointF(100, 150)}));
}

void TestShapes::rightTriangle()
{
    QCOMPARE(shapePoints(Shape::RightTriangle, S, E, 1.0, false), QPolygonF({S, QPointF(100, 150), E, S}));
}

void TestShapes::polygonHasNoPoints()
{
    QVERIFY(shapePoints(Shape::Polygon, S, E, 1.0, false).isEmpty());
}

void TestShapes::axes()
{
    const QPointF xTip(200, 100);
    const QPointF yTip(100, 150);
    const qreal head = 10.0;
    compareFuzzy(shapePoints(Shape::Axes, S, E, 1.0, false),
                 QPolygonF({headSide(yTip, yTip - S, head, 150),
                            yTip,
                            headSide(yTip, yTip - S, head, -150),
                            yTip,
                            S,
                            xTip,
                            headSide(xTip, xTip - S, head, 150),
                            xTip,
                            headSide(xTip, xTip - S, head, -150)}));
}

void TestShapes::shiftTurnsLinesIn15DegreeSteps()
{
    for (const Shape shape : {Shape::Line, Shape::Arrow, Shape::DoubleArrow}) {
        const QPolygonF flat = shapePoints(shape, S, QPointF(200, 104), 1.0, true);
        const QPolygonF slanted = shapePoints(shape, S, QPointF(200, 160), 1.0, true);
        // The shaft keeps its length and turns to the nearest 15°.
        const QPointF flatEnd = shape == Shape::Line ? flat.at(1) : shape == Shape::Arrow ? flat.at(1) : flat.at(4);
        const QPointF slantedEnd = shape == Shape::Line ? slanted.at(1) : shape == Shape::Arrow ? slanted.at(1) : slanted.at(4);
        QVERIFY(std::abs(QLineF(S, flatEnd).angle() - 0.0) < 1e-9 || std::abs(QLineF(S, flatEnd).angle() - 360.0) < 1e-9);
        QVERIFY(std::abs(QLineF(S, flatEnd).length() - QLineF(S, QPointF(200, 104)).length()) < 1e-9);
        QVERIFY(std::abs(QLineF(S, slantedEnd).angle() - 330.0) < 1e-9);
        QVERIFY(std::abs(QLineF(S, slantedEnd).length() - QLineF(S, QPointF(200, 160)).length()) < 1e-9);
    }
}

void TestShapes::shiftMakesRectangleASquare()
{
    QCOMPARE(shapePoints(Shape::Rectangle, S, E, 1.0, true), shapePoints(Shape::Square, S, E, 1.0, false));
}

void TestShapes::shiftMakesEllipseACircle()
{
    // A circle in the square box of the drag: centre (150, 150), radius 50.
    const QPolygonF points = shapePoints(Shape::Ellipse, S, E, 1.0, true);
    QCOMPARE(points.size(), 101);
    for (const QPointF &p : points) {
        QVERIFY(std::abs(QLineF(QPointF(150, 150), p).length() - 50.0) < 1e-9);
    }
}

void TestShapes::arrowHeadIsAtMostHalfTheShaft()
{
    QCOMPARE(arrowHeadLength(1.0, 100.0), 10.0);
    QCOMPARE(arrowHeadLength(2.0, 100.0), 14.0);
    QCOMPARE(arrowHeadLength(1.0, 4.0), 2.0);
    const QPolygonF points = shapePoints(Shape::Arrow, S, S + QPointF(4, 0), 1.0, false);
    QVERIFY(std::abs(QLineF(points.at(1), points.at(2)).length() - 2.0) < 1e-9);
}

void TestShapes::aDragThatDoesNotMoveHasNoNaN()
{
    for (const Shape shape : {Shape::Line,
                              Shape::Arrow,
                              Shape::DoubleArrow,
                              Shape::Rectangle,
                              Shape::Square,
                              Shape::Ellipse,
                              Shape::Circle,
                              Shape::Triangle,
                              Shape::RightTriangle,
                              Shape::Polygon,
                              Shape::Axes}) {
        for (const bool keep : {false, true}) {
            for (const QPointF &p : shapePoints(shape, S, S, 1.0, keep)) {
                QVERIFY(std::isfinite(p.x()) && std::isfinite(p.y()));
            }
        }
    }
}

void TestShapes::shapeToolsAreTheirShapes()
{
    // Each tool of the Shapes menu draws its shape; the other tools draw none.
    const std::pair<Tool, Shape> pairs[] = {{Tool::LINE, Shape::Line},
                                            {Tool::ARROW, Shape::Arrow},
                                            {Tool::DOUBLE_ARROW, Shape::DoubleArrow},
                                            {Tool::RECT, Shape::Rectangle},
                                            {Tool::SQUARE, Shape::Square},
                                            {Tool::ELLIPSE, Shape::Ellipse},
                                            {Tool::CIRCLE, Shape::Circle},
                                            {Tool::TRIANGLE, Shape::Triangle},
                                            {Tool::RIGHT_TRIANGLE, Shape::RightTriangle},
                                            {Tool::POLYGON, Shape::Polygon},
                                            {Tool::AXES, Shape::Axes}};
    for (const auto &[tool, shape] : pairs) {
        QCOMPARE(shapeOf(tool), std::optional<Shape>(shape));
    }
    for (const Tool tool : {Tool::PEN, Tool::HIGHLIGHTER, Tool::TEXT, Tool::ERASER, Tool::STROKE_ERASER, Tool::SELECT, Tool::RECT_SELECT, Tool::HAND}) {
        QCOMPARE(shapeOf(tool), std::nullopt);
    }
}

QTEST_GUILESS_MAIN(TestShapes)
#include "tst_shapes.moc"
