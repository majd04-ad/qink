// Review evidence for F-034 (QInk 1.0 review, commit 263abef). A Qt6::Test case, core only:
// add to tests/CMakeLists.txt with  qink_add_test(tst_f034_merged_gestures QInkCore)
// Fails at 263abef: moving, turning and resizing a selection are one undo step.

#include "core/editing/commands.h"
#include "core/editing/editor.h"
#include "core/formats/qinkdoc.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"

#include <QTest>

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

Selection lasso(size_t pageNum, QRectF rect)
{
    Selection selection;
    selection.setPageNum(pageNum);
    selection.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()}));
    return selection;
}
}

class TestF034 : public QObject
{
    Q_OBJECT

private slots:
    void separateGesturesAreSeparateUndoSteps();
};

void TestF034::separateGesturesAreSeparateUndoSteps()
{
    Editor editor;
    QUndoStack &stack = editor.undoStack();
    stack.push(new AddElementCommand(&editor, 0, strokeAt(100, 100)));
    stack.push(new CreateSelectionCommand(&editor, 0, lasso(0, QRectF(50, 50, 200, 200))));
    QVERIFY(editor.isSelectionShown());
    const int steps = stack.count();
    const auto first = [&]() {
        return static_cast<const Stroke *>(editor.selection().elements().at(0).get())->points.first();
    };

    // What SelectionTransformTool pushes (selecttool.cpp:194, 272, 375), and nothing between.
    // Gesture 1: the selection is dragged 200 to the right, in two pen moves.
    stack.push(new TransformSelectionCommand(&editor, 0, QTransform::fromTranslate(120, 0)));
    stack.push(new TransformSelectionCommand(&editor, 0, QTransform::fromTranslate(80, 0)));
    QCOMPARE(first(), QPointF(300, 100));
    // Gesture 2, later: it is turned by 90 degrees about its first point.
    QTransform turn;
    turn.translate(300, 100);
    turn.rotate(90);
    turn.translate(-300, -100);
    stack.push(new TransformSelectionCommand(&editor, 0, turn));
    // Gesture 3: it is made twice as large, from the page's corner.
    stack.push(new TransformSelectionCommand(&editor, 0, QTransform::fromScale(2, 2)));
    QCOMPARE(first(), QPointF(600, 200));

    qInfo() << "undo steps for the three gestures:" << stack.count() - steps;
    stack.undo(); // meant to take back the resize
    qInfo() << "after one Undo the stroke starts at" << first() << "- (300,100) is moved and turned, (100,100) is where it began";
    QCOMPARE(first(), QPointF(300, 100));
    QCOMPARE(stack.count() - steps, 3);
}

QTEST_MAIN(TestF034)
#include "tst_f034_merged_gestures.moc"
