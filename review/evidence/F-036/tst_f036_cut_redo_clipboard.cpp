// Review evidence for F-036 (QInk 1.0 review, commit 263abef). A Qt6::Test case, core only:
// add to tests/CMakeLists.txt with  qink_add_test(tst_f036_cut_redo_clipboard QInkCore)
// Fails at 263abef: redoing a cut writes the clipboard again.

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

class TestF036 : public QObject
{
    Q_OBJECT

private slots:
    void redoOfACutLeavesTheClipboardAlone();
};

void TestF036::redoOfACutLeavesTheClipboardAlone()
{
    Editor editor;
    Selection clipboard; // stands for the clipboard all windows share (Widget::clipboard())
    QUndoStack &stack = editor.undoStack();
    stack.push(new AddElementCommand(&editor, 0, strokeAt(100, 100)));
    stack.push(new CreateSelectionCommand(&editor, 0, lasso(0, QRectF(50, 50, 200, 200))));
    editor.cut(clipboard);
    QCOMPARE(clipboard.elements().size(), size_t(1));
    stack.undo();

    // Something else is copied meanwhile: in another window, or with Copy in the Saved list
    // (Widget::copyElements), neither of which touches this window's undo stack.
    Selection other;
    other.appendElement(strokeAt(1, 1));
    other.appendElement(strokeAt(2, 2));
    clipboard = other;

    stack.redo();
    qInfo() << "elements on the clipboard after redoing the cut:" << clipboard.elements().size() << "(2 were copied last)";
    QCOMPARE(clipboard.elements().size(), size_t(2));
}

QTEST_MAIN(TestF036)
#include "tst_f036_cut_redo_clipboard.moc"
