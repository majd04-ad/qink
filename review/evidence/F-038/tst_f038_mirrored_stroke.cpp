// Review evidence for F-038 (QInk 1.0 review, commit 263abef). A Qt6::Test case, core only:
// add to tests/CMakeLists.txt with  qink_add_test(tst_f038_mirrored_stroke QInkCore)
// Fails at 263abef: a mirrored stroke has a NaN pen width.

#include "core/formats/qinkdoc.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"

#include <QTest>

#include <cmath>
#include <memory>

using namespace QInkDoc;

namespace
{
std::unique_ptr<Element> strokeAt(qreal x, qreal y)
{
    Stroke stroke;
    stroke.points << QPointF(x, y) << QPointF(x + 40, y + 10);
    stroke.pressures << 1.0 << 1.0;
    stroke.penWidth = 2.0;
    stroke.color = black;
    stroke.pattern = solidLinePattern;
    return stroke.clone();
}
}

class TestF038 : public QObject
{
    Q_OBJECT

private slots:
    void mirroredStrokeKeepsItsPenWidth();
    void mirroredSelectionKeepsItsPenWidths();
};

void TestF038::mirroredStrokeKeepsItsPenWidth()
{
    const std::unique_ptr<Element> element = strokeAt(10, 10);
    element->transform(QTransform::fromScale(-1, 1));
    const auto *stroke = static_cast<const Stroke *>(element.get());
    qInfo() << "pen width after mirroring:" << stroke->penWidth;
    QCOMPARE(stroke->penWidth, 2.0);
}

void TestF038::mirroredSelectionKeepsItsPenWidths()
{
    Selection selection;
    selection.appendElement(strokeAt(10, 10));
    selection.transform(QTransform::fromScale(1, -1), 0);
    const auto *stroke = static_cast<const Stroke *>(selection.elements().at(0).get());
    QVERIFY2(std::isfinite(stroke->penWidth), "the selection's stroke has no pen width any more");
}

QTEST_MAIN(TestF038)
#include "tst_f038_mirrored_stroke.moc"
