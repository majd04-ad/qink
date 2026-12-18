// Review evidence for F-036 (QInk 1.0 review, commit 263abef), added by the verifier. A Qt6::Test
// case on real canvases: add to tests/CMakeLists.txt with
//   qink_add_test(tst_f036_paste_after_redo QInkApp)
//   target_sources(tst_f036_paste_after_redo PRIVATE cursors.qrc)
// Both functions fit tests/tst_commands.cpp.
// Fails at 263abef: redoing a cut writes QInk's own clipboard (Widget::clipboard()) but not the
// system clipboard, so the two differ, and Paste brings back the cut elements although something
// else was copied since.

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/editing/editor.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace QInkDoc;

namespace
{
std::unique_ptr<Element> strokeAt(qreal x, qreal y)
{
    auto stroke = std::make_unique<Stroke>();
    stroke->points << QPointF(x, y) << QPointF(x + 20, y + 10);
    stroke->pressures << 1.0 << 1.0;
    stroke->penWidth = 2.0;
    stroke->color = QColor(Qt::black);
    stroke->pattern = solidLinePattern;
    return stroke;
}

Selection lasso(size_t pageNum, QRectF rect)
{
    Selection selection;
    selection.setPageNum(pageNum);
    selection.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()}));
    return selection;
}

// A canvas in a scroll area, as a window has it, with one stroke at (100,100), selected.
struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.setWidget(widget);
        area.show();
        widget->setDocument(Document());
        widget->zoomTo(1.0);
    }
    void addAndSelectOneStroke()
    {
        Editor &editor = widget->editor();
        editor.undoStack().push(new AddElementCommand(&editor, 0, strokeAt(100, 100)));
        editor.undoStack().push(new CreateSelectionCommand(&editor, 0, lasso(0, QRectF(50, 50, 200, 200))));
        widget->setCurrentState(Widget::State::SELECTED);
    }
};

size_t elementsOnSystemClipboard()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data || !data->hasFormat(QString::fromLatin1(Clipboard::ElementsMime))) {
        return 0;
    }
    const std::optional<Selection> elements = Clipboard::elements(*data);
    return elements ? elements->elements().size() : 0;
}
}

class TestF036Paste : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void redoOfACutLeavesBothClipboardsAlike();
    void redoOfACutBringsNothingBackAfterAPageWasCopied();
};

void TestF036Paste::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

// Cut, Undo, Copy of a kept drawing in the Saved list (MainWindow calls Widget::copyElements,
// mainwindow.cpp:2402, which pushes nothing), Redo.
void TestF036Paste::redoOfACutLeavesBothClipboardsAlike()
{
    Canvas canvas;
    canvas.addAndSelectOneStroke();
    canvas.widget->cut();
    QCOMPARE(Widget::clipboard().elements().size(), size_t(1));
    canvas.widget->undo();
    QVERIFY(canvas.widget->editor().undoStack().canRedo());

    Selection kept; // two strokes, as a drawing of the Saved list
    kept.appendElement(strokeAt(1, 1));
    kept.appendElement(strokeAt(40, 40));
    kept.finalize();
    canvas.widget->copyElements(kept);
    QCOMPARE(Widget::clipboard().elements().size(), size_t(2));
    QCOMPARE(elementsOnSystemClipboard(), size_t(2));
    QVERIFY(canvas.widget->editor().undoStack().canRedo()); // copying is no undo step

    canvas.widget->redo(); // the cut again
    qInfo() << "after the redo: QInk's own clipboard holds" << Widget::clipboard().elements().size() << "element(s), the system clipboard"
            << elementsOnSystemClipboard() << "- this platform says QInk owns the system clipboard:" << QGuiApplication::clipboard()->ownsClipboard();
    // Widget::paste() pastes its own clipboard when ownsClipboard() is true (every real desktop),
    // the system clipboard's elements otherwise (the offscreen platform never owns it).
    QCOMPARE(Widget::clipboard().elements().size(), elementsOnSystemClipboard());
}

// Two windows of one process share Widget::clipboard(). Cut and Undo in the first, Copy Page in
// the second (the clipboard then "holds a page, not elements to paste", widget.cpp:2127), Redo in
// the first, Paste.
void TestF036Paste::redoOfACutBringsNothingBackAfterAPageWasCopied()
{
    Canvas first;
    Canvas second;
    first.addAndSelectOneStroke();
    first.widget->cut();
    first.widget->undo();

    second.widget->copyPage(0);
    QVERIFY(Widget::clipboardHasPage());
    QVERIFY(Widget::clipboard().empty());

    first.widget->redo(); // the cut again: the stroke leaves the page
    QVERIFY(!first.widget->editor().isSelectionShown());
    QVERIFY(Widget::clipboardHasPage()); // the system clipboard still holds the page
    const int steps = first.widget->editor().undoStack().count();
    first.widget->paste();
    qInfo() << "after Copy Page and the redo: QInk's own clipboard holds" << Widget::clipboard().elements().size()
            << "element(s); Paste added" << first.widget->editor().undoStack().count() - steps << "undo step(s), selection shown:"
            << first.widget->editor().isSelectionShown();
    QVERIFY(Widget::clipboard().empty());
    QCOMPARE(first.widget->editor().undoStack().count(), steps); // nothing to paste
}

QTEST_MAIN(TestF036Paste)
#include "tst_f036_paste_after_redo.moc"
