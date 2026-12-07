// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// The ruler on its own: its outline, edges and angle in canvas pixels, and its painting, in the
// page's millimetres at the canvas's zoom.

#include "app/canvas/ruler.h"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QTest>
#include <QTransform>

#include <cmath>
#include <vector>

namespace
{

// A ruler of 4 pixels a millimetre (840 × 100 pixels), its centre at (500, 300).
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
    void outlineIsInMillimetres();
    void containsInsideOnly();
    void edgeNearFindsEitherEdge();
    void edgeNearWorksTurned();
    void onEdgeProjects();
    void snappedAngle_data();
    void snappedAngle();
    void shownAngleIsUnderAHalfTurn();
    void centimetreTicksAreCentimetres();
    void numbersRunFromZeroToTwenty();
    void paintsOnlyWhereAsked();
};

void TestRuler::outlineIsInMillimetres()
{
    // 21 cm long, so that its numbers run from 0 to 20 with 5 mm free at each end, and 2.5 cm across.
    Ruler r = ruler();
    QRectF box = r.outline().boundingRect();
    QCOMPARE(box.size(), QSizeF(840, 100));
    QCOMPARE(box.center(), r.centre);

    r.pixelsPerMm = 2.0;
    QCOMPARE(r.outline().boundingRect().size(), QSizeF(420, 50));

    r = ruler(90);
    box = r.outline().boundingRect();
    QVERIFY(std::abs(box.width() - 100) < 1e-6);
    QVERIFY(std::abs(box.height() - 840) < 1e-6);
}

void TestRuler::containsInsideOnly()
{
    const Ruler r = ruler();
    QVERIFY(r.contains(r.centre));
    QVERIFY(r.contains(r.centre + QPointF(410, 40)));
    QVERIFY(!r.contains(r.centre + QPointF(0, 51)));
    QVERIFY(!r.contains(r.centre + QPointF(421, 0)));
}

void TestRuler::edgeNearFindsEitherEdge()
{
    const Ruler r = ruler();
    const std::optional<QLineF> top = r.edgeNear(QPointF(500, 300 - 50 - 5), 12);
    QVERIFY(top);
    QCOMPARE(top->y1(), 250.0);
    QCOMPARE(top->y2(), 250.0);
    QCOMPARE(std::abs(top->dx()), 840.0);

    const std::optional<QLineF> bottom = r.edgeNear(QPointF(500, 300 + 50 - 5), 12);
    QVERIFY(bottom);
    QCOMPARE(bottom->y1(), 350.0);

    QVERIFY(!r.edgeNear(r.centre, 12));
    QVERIFY(!r.edgeNear(QPointF(500, 300 - 50 - 13), 12));
    QVERIFY(!r.edgeNear(QPointF(500 + 421, 250), 12)); // past an end
}

void TestRuler::edgeNearWorksTurned()
{
    const Ruler r = ruler(30);
    const std::optional<QLineF> edge = r.edgeNear(onRuler(r, QPointF(50, -50 - 5)), 12);
    QVERIFY(edge);
    QVERIFY(fuzzyEqual(edge->p1(), onRuler(r, QPointF(-420, -50))) || fuzzyEqual(edge->p1(), onRuler(r, QPointF(420, -50))));
    QVERIFY(fuzzyEqual(edge->p2(), onRuler(r, QPointF(-420, -50))) || fuzzyEqual(edge->p2(), onRuler(r, QPointF(420, -50))));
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

namespace
{

// The ruler painted on a transparent canvas of 1000 × 600 pixels.
QImage painted(const Ruler &r, const QRectF &region = QRectF())
{
    QImage image(1000, 600, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    r.paint(painter, QPalette(), region);
    return image;
}

// The middles of the dark runs along a row of an image, leaving out the ruler's ends (its outline).
std::vector<qreal> darkRuns(const QImage &image, int row, int from, int to)
{
    std::vector<qreal> runs;
    int runStart = -1;
    for (int x = from; x <= to; ++x) {
        const bool dark = x < to && qGray(image.pixel(x, row)) < 128 && qAlpha(image.pixel(x, row)) > 128;
        if (dark && runStart < 0) {
            runStart = x;
        } else if (!dark && runStart >= 0) {
            runs.push_back((runStart + x - 1) / 2.0);
            runStart = -1;
        }
    }
    return runs;
}

}

void TestRuler::centimetreTicksAreCentimetres()
{
    // Along a row 4.5 mm inside the top edge, which only the centimetre ticks reach: 40 pixels
    // apart at 4 pixels a millimetre.
    const Ruler r = ruler();
    const QImage image = painted(r);
    const int row = qRound(300 - 50 + 4.5 * r.pixelsPerMm);
    const std::vector<qreal> ticks = darkRuns(image, row, 500 - 420 + 4, 500 + 420 - 4);
    QCOMPARE(ticks.size(), size_t(21));
    QVERIFY(std::abs(ticks.front() - (500 - 420 + 20)) <= 1.0); // 0 is 5 mm in from the left end
    for (size_t i = 1; i < ticks.size(); ++i) {
        QVERIFY2(std::abs(ticks[i] - ticks[i - 1] - 40.0) <= 1.0, qPrintable(QStringLiteral("%1 to %2").arg(ticks[i - 1]).arg(ticks[i])));
    }
}

namespace
{

// How many dark pixels a rectangle of an image holds.
int ink(const QImage &image, const QRect &rect)
{
    int dark = 0;
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        for (int x = rect.left(); x <= rect.right(); ++x) {
            dark += qGray(image.pixel(x, y)) < 128 && qAlpha(image.pixel(x, y)) > 128 ? 1 : 0;
        }
    }
    return dark;
}

}

void TestRuler::numbersRunFromZeroToTwenty()
{
    // Each number under its centimetre tick, 5.5 mm in from the top edge: 0 at the first, 20 at
    // the last, and no 21 past it.
    QCOMPARE(Ruler::LengthMm, 210.0);
    QCOMPARE(Ruler::WidthMm, 25.0);
    const Ruler r = ruler();
    const int top = 300 - 50 + 22; // 5.5 mm
    const auto label = [top](qreal x) {
        return QRect(qRound(x - 16), top, 32, 16);
    };
    const qreal zero = 500 - 420 + 20;
    const qreal twenty = zero + 200 * 4;
    const QImage whole = painted(r);
    QVERIFY(ink(whole, label(zero)) > 0);
    QVERIFY(ink(whole, label(zero + 40)) > 0); // 1
    QVERIFY(ink(whole, label(twenty)) > 0);
    // Wider than the 0: two digits.
    QVERIFY(ink(whole, QRect(qRound(twenty - 16), top, 15, 16)) > 0);
    QVERIFY(ink(whole, QRect(qRound(twenty + 1), top, 15, 16)) > 0);
    // Between the 20 and the right end, nothing but the ticks above.
    QCOMPARE(ink(whole, QRect(qRound(twenty + 14), top, 3, 16)), 0);

    // Painted only near the right end, as a small repaint there, the 20 is still drawn.
    const QRectF region(twenty - 30, 250, 60, 100);
    const QImage part = painted(r, region);
    QCOMPARE(ink(part, label(twenty)), ink(whole, label(twenty)));
}

void TestRuler::paintsOnlyWhereAsked()
{
    // Painted for a region, the ruler leaves the rest of the canvas as it was, and paints the
    // region as it does when painted whole.
    const Ruler r = ruler(20);
    const QRectF region(450, 250, 120, 80);
    const QImage part = painted(r, region);
    const QImage whole = painted(r);
    for (int y = 0; y < 600; y += 7) {
        for (int x = 0; x < 1000; x += 7) {
            if (region.adjusted(1, 1, -1, -1).contains(QPointF(x, y))) {
                QCOMPARE(part.pixel(x, y), whole.pixel(x, y));
            } else if (!region.adjusted(-1, -1, 1, 1).contains(QPointF(x, y))) {
                QCOMPARE(qAlpha(part.pixel(x, y)), 0);
            }
        }
    }
}

QTEST_MAIN(TestRuler)
#include "tst_ruler.moc"
