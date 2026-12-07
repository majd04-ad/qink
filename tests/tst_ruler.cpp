// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// The ruler on its own: its outline, edges and angle in canvas pixels, and its picture, in real
// millimetres of the screen.

#include "app/canvas/ruler.h"

#include <QGuiApplication>
#include <QImage>
#include <QPalette>
#include <QTest>
#include <QTransform>

#include <cmath>
#include <vector>

namespace
{

// A ruler of 4 pixels a millimetre (800 × 140 pixels), its centre at (500, 300).
Ruler ruler(qreal angle = 0.0)
{
    Ruler r;
    r.centre = QPointF(500, 300);
    r.angle = angle;
    r.pixelsPerMm = 4.0;
    return r;
}

// A position given in the ruler's own frame (x along it, y across it, from its centre) on the
// canvas.
QPointF onRuler(const Ruler &r, QPointF local)
{
    return r.centre + QTransform().rotate(r.angle).map(local);
}

bool fuzzyEqual(QPointF a, QPointF b)
{
    return std::abs(a.x() - b.x()) < 1e-6 && std::abs(a.y() - b.y()) < 1e-6;
}

}

class TestRuler : public QObject
{
    Q_OBJECT

private slots:
    void outlineIsRealMillimetres();
    void containsInsideOnly();
    void edgeNearFindsEitherEdge();
    void edgeNearWorksTurned();
    void onEdgeProjects();
    void snappedAngle_data();
    void snappedAngle();
    void shownAngleIsUnderAHalfTurn();
    void centimetreTicksAreRealCentimetres();
};

void TestRuler::outlineIsRealMillimetres()
{
    Ruler r = ruler();
    QRectF box = r.outline().boundingRect();
    QCOMPARE(box.size(), QSizeF(800, 140));
    QCOMPARE(box.center(), r.centre);

    r.pixelsPerMm = 2.0;
    QCOMPARE(r.outline().boundingRect().size(), QSizeF(400, 70));

    r = ruler(90);
    box = r.outline().boundingRect();
    QVERIFY(std::abs(box.width() - 140) < 1e-6);
    QVERIFY(std::abs(box.height() - 800) < 1e-6);
}

void TestRuler::containsInsideOnly()
{
    const Ruler r = ruler();
    QVERIFY(r.contains(r.centre));
    QVERIFY(r.contains(r.centre + QPointF(390, 60)));
    QVERIFY(!r.contains(r.centre + QPointF(0, 71)));
    QVERIFY(!r.contains(r.centre + QPointF(401, 0)));
}

void TestRuler::edgeNearFindsEitherEdge()
{
    const Ruler r = ruler();
    const std::optional<QLineF> top = r.edgeNear(QPointF(500, 300 - 70 - 5), 12);
    QVERIFY(top);
    QCOMPARE(top->y1(), 230.0);
    QCOMPARE(top->y2(), 230.0);
    QCOMPARE(std::abs(top->dx()), 800.0);

    const std::optional<QLineF> bottom = r.edgeNear(QPointF(500, 300 + 70 - 5), 12);
    QVERIFY(bottom);
    QCOMPARE(bottom->y1(), 370.0);

    QVERIFY(!r.edgeNear(r.centre, 12));
    QVERIFY(!r.edgeNear(QPointF(500, 300 - 70 - 13), 12));
    QVERIFY(!r.edgeNear(QPointF(500 + 401, 230), 12)); // past an end
}

void TestRuler::edgeNearWorksTurned()
{
    const Ruler r = ruler(30);
    const std::optional<QLineF> edge = r.edgeNear(onRuler(r, QPointF(50, -70 - 5)), 12);
    QVERIFY(edge);
    QVERIFY(fuzzyEqual(edge->p1(), onRuler(r, QPointF(-400, -70))) || fuzzyEqual(edge->p1(), onRuler(r, QPointF(400, -70))));
    QVERIFY(fuzzyEqual(edge->p2(), onRuler(r, QPointF(-400, -70))) || fuzzyEqual(edge->p2(), onRuler(r, QPointF(400, -70))));
}

void TestRuler::onEdgeProjects()
{
    QVERIFY(fuzzyEqual(Ruler::onEdge(QLineF(0, 0, 100, 0), QPointF(40, 7)), QPointF(40, 0)));
    QVERIFY(fuzzyEqual(Ruler::onEdge(QLineF(0, 0, 100, 100), QPointF(100, 0)), QPointF(50, 50)));
    // Past the ends too: the line goes on.
    QVERIFY(fuzzyEqual(Ruler::onEdge(QLineF(0, 0, 100, 0), QPointF(150, -3)), QPointF(150, 0)));
}

void TestRuler::snappedAngle_data()
{
    QTest::addColumn<qreal>("degrees");
    QTest::addColumn<qreal>("snapped");
    QTest::newRow("44") << 44.0 << 45.0;
    QTest::newRow("47.5") << 47.5 << 47.5;
    QTest::newRow("1.5") << 1.5 << 0.0;
    QTest::newRow("-1") << -1.0 << 0.0;
    QTest::newRow("89") << 89.0 << 90.0;
    QTest::newRow("37") << 37.0 << 37.0;
    QTest::newRow("181") << 181.0 << 180.0;
    QTest::newRow("29") << 29.0 << 30.0;
}

void TestRuler::snappedAngle()
{
    QFETCH(qreal, degrees);
    QFETCH(qreal, snapped);
    QCOMPARE(Ruler::snappedAngle(degrees), snapped);
}

void TestRuler::shownAngleIsUnderAHalfTurn()
{
    // Counterclockwise, as in geometry: a ruler rising to the right (turned counterclockwise on the
    // screen, a negative angle) shows that angle.
    QCOMPARE(ruler(-30).shownAngle(), 30.0);
    QCOMPARE(ruler(30).shownAngle(), 150.0);
    QCOMPARE(ruler(190).shownAngle(), 170.0);
    QCOMPARE(ruler(-190).shownAngle(), 10.0);
    QCOMPARE(ruler(0).shownAngle(), 0.0);
    QCOMPARE(ruler(180).shownAngle(), 0.0);
}

void TestRuler::centimetreTicksAreRealCentimetres()
{
    const Ruler r = ruler();
    QPointF offset;
    const QImage picture = r.render(1.0, QPalette(), &offset).toImage();
    QVERIFY(!picture.isNull());
    QVERIFY(offset.x() <= -400 && offset.y() <= -70);

    // Along a row 4.5 mm inside the top edge, which only the centimetre ticks reach.
    const int row = qRound(-offset.y() - 70 + 4.5 * r.pixelsPerMm);
    std::vector<qreal> ticks;
    int runStart = -1;
    for (int x = 0; x <= picture.width(); ++x) {
        const bool dark = x < picture.width() && qGray(picture.pixel(x, row)) < 128 && qAlpha(picture.pixel(x, row)) > 128;
        if (dark && runStart < 0) {
            runStart = x;
        } else if (!dark && runStart >= 0) {
            // Not the outline's ends, at the picture's sides.
            if (runStart > 4 && x < picture.width() - 4) {
                ticks.push_back((runStart + x - 1) / 2.0);
            }
            runStart = -1;
        }
    }
    QVERIFY2(ticks.size() >= 10, qPrintable(QString::number(ticks.size())));
    for (size_t i = 1; i < ticks.size(); ++i) {
        QVERIFY2(std::abs(ticks[i] - ticks[i - 1] - 40.0) <= 1.0, qPrintable(QStringLiteral("%1 to %2").arg(ticks[i - 1]).arg(ticks[i])));
    }
}

QTEST_MAIN(TestRuler)
#include "tst_ruler.moc"
