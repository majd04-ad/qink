// Review evidence for F-039 (QInk 1.0 review, commit 263abef). A Qt6::Test case, core only:
// add to tests/CMakeLists.txt with  qink_add_test(tst_f039_outline_cast QInkCore)
// Passes; built with -fsanitize=undefined it prints a runtime error at strokeoutline.cpp:57.

#include "core/model/strokeoutline.h"

#include <QPainterPath>
#include <QPolygonF>
#include <QTest>

using namespace QInkDoc;

class TestF039 : public QObject
{
    Q_OBJECT

private slots:
    void outlineOfAVeryWideStroke();
};

void TestF039::outlineOfAVeryWideStroke()
{
    // A stroke 1e18 wide, as a file may hold: the round joins and caps have a radius for which
    // 1 - tolerance / radius is 1, the step is 0 and the number of points is infinite.
    QPolygonF points;
    points << QPointF(0, 0) << QPointF(10, 0) << QPointF(10, 10);
    const QPainterPath path = QInkDoc::strokeOutline(points, {1e18, 1e18}, 0.1);
    QVERIFY(!path.isEmpty());
}

QTEST_MAIN(TestF039)
#include "tst_f039_outline_cast.moc"
