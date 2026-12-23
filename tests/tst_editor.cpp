// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the editing model: the document, the selection and the undo history that the undo
// commands work on, without a canvas. tst_commands checks the same commands on a real canvas.

#include "core/editing/commands.h"
#include "core/editing/editor.h"
#include "core/formats/qinkdoc.h"
#include "core/model/image.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include <QSignalSpy>
#include <QTest>
#include <QUndoStack>
#include <functional>

#include <memory>

using QInkDoc::PageBackground;

using QInkDoc::Editor;
using QInkDoc::Selection;
using QInkDoc::Stroke;

namespace
{

std::unique_ptr<QInkDoc::Element> strokeAt(qreal x, qreal y)
{
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(x, y), QPointF(x + 10, y + 5)});
    stroke.pressures = {1.0, 1.0};
    stroke.color = QInkDoc::blue;
    stroke.penWidth = 1.41;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke.clone();
}

// A clockwise lasso around rect on a page: the elements it touches are selected.
Selection lasso(size_t pageNum, QRectF rect)
{
    Selection selection;
    selection.setPageNum(pageNum);
    selection.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()}));
    return selection;
}

// An editor whose first page has strokes at (100, 100) and (300, 300).
struct TwoStrokes {
    Editor editor;

    TwoStrokes()
    {
        editor.undoStack().push(new AddElementCommand(&editor, 0, strokeAt(100, 100)));
        editor.undoStack().push(new AddElementCommand(&editor, 0, strokeAt(300, 300)));
    }

    // Selects the stroke at (100, 100).
    void selectFirst()
    {
        editor.undoStack().push(new CreateSelectionCommand(&editor, 0, lasso(0, QRectF(90, 90, 30, 30))));
    }

    auto elements(size_t pageNum = 0)
    {
        return editor.document().pages.at(pageNum).elements();
    }
};

}

class TestEditor : public QObject
{
    Q_OBJECT

private slots:
    void movePageMovesAndUndoes();
    void movePageOntoItselfChangesNothing();
    void insertPageInsertsThatPage();
    void startsWithOneEmptyPage();
    void setDocumentForgetsHistory();
    void addElementAndUndo();
    void removeElementAndUndo();
    void addPageCopiesThePageBefore();
    void removePageAndUndo();
    void pageSettingsAndUndo();
    void pageSettingsChangeTheBackgroundAndUndo();
    void addedPageTakesItsNeighboursBackground_data();
    void addedPageTakesItsNeighboursBackground();
    void selectionIsShownAndHidden();
    void undoStepsKeepNoPictures();
    void lassoOfNothingSelectsNothing();
    void releaseSelectionPutsElementsBack_data();
    void releaseSelectionPutsElementsBack();
    void pasteRemembersWhetherASelectionWasShown();
    void cutPutsTheSelectionOnTheClipboard();
    void deleteDropsTheSelection();
    void selectionChangesAreUndone();
    void selectAllSelectsThePage();
    void selectAllOnAnEmptyPageDoesNothing();
    void selectingTurnedTextTurnsTheBox();
    void releaseSelectionPutsItOnItsPage();
    void pasteMovesACopyAndLetsGoOfTheSelection();
    void cutAndDeleteNeedASelection();
    void sendSelectionToBack();
    void imagesAndTextBecomeSelections();
};

void TestEditor::startsWithOneEmptyPage()
{
    Editor editor;
    QCOMPARE(editor.document().pages.size(), size_t(1));
    QVERIFY(editor.document().pages.at(0).elements().empty());
    QVERIFY(!editor.isSelectionShown());
    QCOMPARE(editor.undoStack().count(), 0);
}

void TestEditor::setDocumentForgetsHistory()
{
    TwoStrokes two;
    QCOMPARE(two.editor.undoStack().count(), 2);

    QInkDoc::Document other;
    other.pages.push_back(QInkDoc::Page());
    two.editor.setDocument(other);
    QCOMPARE(two.editor.document().pages.size(), size_t(2));
    QCOMPARE(two.editor.undoStack().count(), 0);
}

void TestEditor::addElementAndUndo()
{
    Editor editor;
    editor.undoStack().push(new AddElementCommand(&editor, 0, strokeAt(100, 100)));
    editor.undoStack().push(new AddElementCommand(&editor, 0, strokeAt(300, 300), false, 0));
    const auto elements = editor.document().pages.at(0).elements();
    QCOMPARE(elements.size(), size_t(2));
    QCOMPARE(dynamic_cast<const Stroke *>(elements.at(0).get())->points.first(), QPointF(300, 300)); // inserted first
    editor.undoStack().undo();
    editor.undoStack().undo();
    QVERIFY(elements.empty());
}

void TestEditor::removeElementAndUndo()
{
    TwoStrokes two;
    two.editor.undoStack().push(new RemoveElementCommand(&two.editor, 0, 0));
    QCOMPARE(two.elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(0).get())->points.first(), QPointF(300, 300));
    two.editor.undoStack().undo();
    QCOMPARE(two.elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(0).get())->points.first(), QPointF(100, 100));
}

void TestEditor::addPageCopiesThePageBefore()
{
    // A new page has the size and background of the page before it (of the first page, when it
    // becomes the first page), and the editor says where it was inserted and removed.
    Editor editor;
    editor.document().pages.edit(0).setWidth(842);
    editor.document().pages.edit(0).setHeight(595);
    editor.document().pages.edit(0).setBackgroundColor(QInkDoc::yellow);
    QSignalSpy inserted(&editor, &Editor::pageInserted);
    QSignalSpy removed(&editor, &Editor::pageRemoved);

    editor.undoStack().push(new AddPageCommand(&editor, 1));
    editor.undoStack().push(new AddPageCommand(&editor, 0));
    QCOMPARE(editor.document().pages.size(), size_t(3));
    for (const auto &page : editor.document().pages) {
        QCOMPARE(page.width(), 842.0);
        QCOMPARE(page.height(), 595.0);
        QCOMPARE(page.backgroundColor(), QInkDoc::yellow);
    }
    QCOMPARE(inserted.size(), 2);
    QCOMPARE(inserted.at(0).at(0).value<size_t>(), size_t(1));
    QCOMPARE(inserted.at(1).at(0).value<size_t>(), size_t(0));

    editor.undoStack().undo();
    QCOMPARE(editor.document().pages.size(), size_t(2));
    QCOMPARE(removed.size(), 1);
    QCOMPARE(removed.at(0).at(0).value<size_t>(), size_t(0));
}

void TestEditor::removePageAndUndo()
{
    Editor editor;
    editor.undoStack().push(new AddPageCommand(&editor, 1));
    editor.undoStack().push(new AddElementCommand(&editor, 1, strokeAt(100, 100)));
    QSignalSpy inserted(&editor, &Editor::pageInserted);
    QSignalSpy removed(&editor, &Editor::pageRemoved);

    editor.undoStack().push(new RemovePageCommand(&editor, 1));
    QCOMPARE(editor.document().pages.size(), size_t(1));
    QCOMPARE(removed.size(), 1);
    QCOMPARE(removed.at(0).at(0).value<size_t>(), size_t(1));

    editor.undoStack().undo();
    QCOMPARE(editor.document().pages.size(), size_t(2));
    QCOMPARE(editor.document().pages.at(1).elements().size(), size_t(1)); // the page comes back whole
    QCOMPARE(inserted.size(), 1);
    QCOMPARE(inserted.at(0).at(0).value<size_t>(), size_t(1));
}

void TestEditor::pageSettingsAndUndo()
{
    Editor editor;
    QSignalSpy changed(&editor, &Editor::pageChanged);
    editor.undoStack().push(new ChangePageSettingsCommand(&editor, 0, QSizeF(842, 595), QInkDoc::lightblue, PageBackground()));
    const QInkDoc::Page &page = editor.document().pages.at(0);
    QCOMPARE(QSizeF(page.width(), page.height()), QSizeF(842, 595));
    QCOMPARE(page.backgroundColor(), QInkDoc::lightblue);
    editor.undoStack().undo();
    QCOMPARE(QSizeF(page.width(), page.height()), QSizeF(595, 842));
    QCOMPARE(page.backgroundColor(), QColor(Qt::white));
    QCOMPARE(changed.size(), 2);
    QCOMPARE(changed.at(1).at(0).value<size_t>(), size_t(0));
}

void TestEditor::pageSettingsChangeTheBackgroundAndUndo()
{
    Editor editor;
    const PageBackground graph = PageBackground::fromXournal(u"graph", u"m1=40,rm=1");
    editor.undoStack().push(new ChangePageSettingsCommand(&editor, 0, QSizeF(595, 842), Qt::white, graph));
    QCOMPARE(editor.document().pages.at(0).background(), graph);
    editor.undoStack().undo();
    QCOMPARE(editor.document().pages.at(0).background(), PageBackground());
    editor.undoStack().redo();
    QCOMPARE(editor.document().pages.at(0).background(), graph);
}

void TestEditor::addedPageTakesItsNeighboursBackground_data()
{
    // A page added takes the paper of the page before it, or of the first page when it comes first.
    QTest::addColumn<size_t>("at");
    QTest::addColumn<QString>("style");
    QTest::newRow("at the beginning") << size_t(0) << QStringLiteral("graph");
    QTest::newRow("between") << size_t(1) << QStringLiteral("graph");
    QTest::newRow("at the end") << size_t(2) << QStringLiteral("dotted");
}

void TestEditor::addedPageTakesItsNeighboursBackground()
{
    QFETCH(size_t, at);
    QFETCH(QString, style);
    Editor editor;
    editor.undoStack().push(new AddPageCommand(&editor, 1));
    editor.document().pages.edit(0).setBackground(PageBackground::fromXournal(u"graph", u"r1=20"));
    editor.document().pages.edit(1).setBackground(PageBackground::fromXournal(u"dotted", u""));
    editor.undoStack().push(new AddPageCommand(&editor, at));
    QCOMPARE(editor.document().pages.at(at).background().styleName(), style);
}

void TestEditor::selectionIsShownAndHidden()
{
    // Selecting lifts the touched elements off the page into the shown selection; undoing puts
    // them back where they were and hides it. The editor says so every time.
    TwoStrokes two;
    QSignalSpy shown(&two.editor, &Editor::selectionShown);

    two.selectFirst();
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.editor.selection().elements().size(), size_t(1));
    QCOMPARE(two.elements().size(), size_t(1));
    QCOMPARE(shown.size(), 1);
    QCOMPARE(shown.at(0).at(0).toBool(), true);

    two.editor.undoStack().undo();
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(0).get())->points.first(), QPointF(100, 100));
    QCOMPARE(shown.size(), 2);
    QCOMPARE(shown.at(1).at(0).toBool(), false);
}

void TestEditor::releaseSelectionPutsElementsBack_data()
{
    QTest::addColumn<bool>("toTheBack");
    QTest::newRow("on top") << false;
    QTest::newRow("to the back") << true;
}

void TestEditor::releaseSelectionPutsElementsBack()
{
    QFETCH(bool, toTheBack);
    TwoStrokes two;
    two.selectFirst();

    two.editor.undoStack().push(new ReleaseSelectionCommand(&two.editor, 0, toTheBack));
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(2));
    const size_t released = toTheBack ? 0 : 1;
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(released).get())->points.first(), QPointF(100, 100));

    two.editor.undoStack().undo();
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(0).get())->points.first(), QPointF(300, 300));
}

void TestEditor::pasteRemembersWhetherASelectionWasShown()
{
    TwoStrokes two;
    Selection pasted;
    pasted.setPageNum(0);
    pasted.appendElement(strokeAt(400, 400));
    pasted.finalize();

    two.editor.undoStack().push(new PasteCommand(&two.editor, pasted));
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.editor.selection().elements().size(), size_t(1));
    two.editor.undoStack().undo();
    QVERIFY(!two.editor.isSelectionShown());

    two.selectFirst();
    two.editor.undoStack().push(new PasteCommand(&two.editor, pasted));
    two.editor.undoStack().undo();
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(dynamic_cast<const Stroke *>(two.editor.selection().elements().at(0).get())->points.first(), QPointF(100, 100));
}

void TestEditor::cutPutsTheSelectionOnTheClipboard()
{
    TwoStrokes two;
    two.selectFirst();
    Selection clipboard;

    two.editor.undoStack().push(new CutCommand(&two.editor, clipboard));
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(clipboard.elements().size(), size_t(1));
    QCOMPARE(two.elements().size(), size_t(1));

    two.editor.undoStack().undo();
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.editor.selection().elements().size(), size_t(1));
}

void TestEditor::deleteDropsTheSelection()
{
    TwoStrokes two;
    two.selectFirst();

    two.editor.undoStack().push(new DeleteCommand(&two.editor));
    QVERIFY(!two.editor.isSelectionShown());
    QVERIFY(two.editor.selection().elements().empty());
    QCOMPARE(two.elements().size(), size_t(1));

    two.editor.undoStack().undo();
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.editor.selection().elements().size(), size_t(1));
}

void TestEditor::selectionChangesAreUndone()
{
    TwoStrokes two;
    two.selectFirst();
    const auto selected = [&]() {
        return dynamic_cast<const Stroke *>(two.editor.selection().elements().at(0).get());
    };

    two.editor.undoStack().push(new ChangeColorOfSelectionCommand(&two.editor, QInkDoc::red));
    two.editor.undoStack().push(new ChangePenWidthOfSelectionCommand(&two.editor, 5.0));
    two.editor.undoStack().push(new ChangePatternOfSelectionCommand(&two.editor, QInkDoc::dashLinePattern));
    two.editor.undoStack().push(new TransformSelectionCommand(&two.editor, 0, QTransform::fromTranslate(10, 20)));
    QCOMPARE(selected()->color, QInkDoc::red);
    QCOMPARE(selected()->penWidth, 5.0);
    QCOMPARE(selected()->pattern, QInkDoc::dashLinePattern);
    QCOMPARE(selected()->points.first(), QPointF(110, 120));

    for (int i = 0; i < 4; ++i) {
        two.editor.undoStack().undo();
    }
    QCOMPARE(selected()->color, QInkDoc::blue);
    QCOMPARE(selected()->penWidth, 1.41);
    QCOMPARE(selected()->pattern, QInkDoc::solidLinePattern);
    QCOMPARE(selected()->points.first(), QPointF(100, 100));
}

// The operations the canvas calls, each one undo step.

void TestEditor::selectAllSelectsThePage()
{
    TwoStrokes two;
    QVERIFY(two.editor.selectAll(0));
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.editor.selection().pageNum(), size_t(0));
    QCOMPARE(two.editor.selection().elements().size(), size_t(2));
    QVERIFY(two.elements().empty());

    two.editor.undoStack().undo();
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(2));
}

void TestEditor::selectAllOnAnEmptyPageDoesNothing()
{
    Editor editor;
    QVERIFY(!editor.selectAll(0));
    QVERIFY(!editor.isSelectionShown());
    QCOMPARE(editor.undoStack().count(), 0);
}

void TestEditor::selectingTurnedTextTurnsTheBox()
{
    // Text turned and let go of comes back in a box turned as it is, by lasso or Select All.
    Editor editor;
    QInkDoc::Text text;
    text.m_text = QStringLiteral("turned");
    text.transform(QTransform().translate(200, 200).rotate(30));
    editor.undoStack().push(new AddElementCommand(&editor, 0, text.clone()));

    QVERIFY(editor.selectAll(0));
    QCOMPARE(editor.selection().boxAngle(), 30.0);
    editor.releaseSelection();
    editor.undoStack().push(new CreateSelectionCommand(&editor, 0, lasso(0, QRectF(150, 150, 150, 150))));
    QVERIFY(editor.isSelectionShown());
    QCOMPARE(editor.selection().boxAngle(), 30.0);
}

void TestEditor::releaseSelectionPutsItOnItsPage()
{
    TwoStrokes two;
    two.editor.releaseSelection(); // nothing shown: nothing to do
    QCOMPARE(two.editor.undoStack().count(), 2);

    two.selectFirst();
    two.editor.releaseSelection();
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(1).get())->points.first(), QPointF(100, 100));
}

void TestEditor::pasteMovesACopyAndLetsGoOfTheSelection()
{
    TwoStrokes two;
    two.selectFirst();
    const int steps = two.editor.undoStack().count();
    Selection clipboard;
    clipboard.appendElement(strokeAt(400, 400));
    clipboard.finalize();

    two.editor.paste(clipboard, 0, QPointF(-100, 50));
    QCOMPARE(two.editor.undoStack().count(), steps + 1);
    QVERIFY(two.editor.isModified());
    QCOMPARE(two.elements().size(), size_t(2)); // the selected stroke is back on its page
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.editor.selection().pageNum(), size_t(0));
    QCOMPARE(dynamic_cast<const Stroke *>(two.editor.selection().elements().at(0).get())->points.first(), QPointF(300, 450));
    QCOMPARE(dynamic_cast<const Stroke *>(clipboard.elements().at(0).get())->points.first(), QPointF(400, 400));

    two.editor.undoStack().undo();
    QVERIFY(two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const Stroke *>(two.editor.selection().elements().at(0).get())->points.first(), QPointF(100, 100));
}

void TestEditor::cutAndDeleteNeedASelection()
{
    TwoStrokes two;
    Selection clipboard;
    two.editor.cut(clipboard);
    two.editor.deleteSelection();
    QCOMPARE(two.editor.undoStack().count(), 2);

    two.selectFirst();
    two.editor.cut(clipboard);
    QCOMPARE(clipboard.elements().size(), size_t(1));
    QVERIFY(!two.editor.isSelectionShown());
    two.editor.undoStack().undo();

    two.editor.deleteSelection();
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(two.elements().size(), size_t(1));
}

void TestEditor::sendSelectionToBack()
{
    TwoStrokes two;
    two.editor.undoStack().push(new CreateSelectionCommand(&two.editor, 0, lasso(0, QRectF(290, 290, 30, 30))));
    two.editor.sendSelectionToBack();
    QVERIFY(!two.editor.isSelectionShown());
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(0).get())->points.first(), QPointF(300, 300));
    QCOMPARE(dynamic_cast<const Stroke *>(two.elements().at(1).get())->points.first(), QPointF(100, 100));
}

void TestEditor::imagesAndTextBecomeSelections()
{
    QImage picture(200, 100, QImage::Format_ARGB32);
    picture.fill(Qt::red);
    const Selection image = Editor::imageSelection(picture);
    QCOMPARE(image.elements().size(), size_t(1));
    QCOMPARE(image.boundingRect().size(), QSizeF(100, 50)); // pasted at half size

    const Selection text = Editor::textSelection(QStringLiteral("hello"));
    QCOMPARE(text.elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(text.elements().at(0).get())->m_text, QStringLiteral("hello"));
}

namespace
{

// An editor with pages whose widths are 101, 102, … to tell them apart.
void numberedPages(Editor &editor, int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < count; ++i) {
        QInkDoc::Page page;
        page.setWidth(101 + i);
        document.pages.push_back(page);
    }
    editor.setDocument(document);
}

QList<int> widths(const Editor &editor)
{
    QList<int> result;
    for (const QInkDoc::Page &page : editor.document().pages) {
        result.append(qRound(page.width()));
    }
    return result;
}

}

void TestEditor::movePageMovesAndUndoes()
{
    Editor editor;
    numberedPages(editor, 4);
    QSignalSpy moved(&editor, &Editor::pageMoved);
    editor.undoStack().push(new MovePageCommand(&editor, 0, 2));
    QCOMPARE(widths(editor), QList<int>({102, 103, 101, 104}));
    QCOMPARE(moved.size(), 1);
    QCOMPARE(moved.at(0).at(0).value<size_t>(), size_t(0));
    QCOMPARE(moved.at(0).at(1).value<size_t>(), size_t(2));
    QCOMPARE(editor.undoStack().undoText(), QStringLiteral("Move Page"));

    editor.undoStack().undo();
    QCOMPARE(widths(editor), QList<int>({101, 102, 103, 104}));
    QCOMPARE(moved.size(), 2);
    QCOMPARE(moved.at(1).at(0).value<size_t>(), size_t(2));
    QCOMPARE(moved.at(1).at(1).value<size_t>(), size_t(0));

    // Backwards too.
    editor.undoStack().push(new MovePageCommand(&editor, 3, 1));
    QCOMPARE(widths(editor), QList<int>({101, 104, 102, 103}));
    editor.undoStack().undo();
    QCOMPARE(widths(editor), QList<int>({101, 102, 103, 104}));
}

void TestEditor::movePageOntoItselfChangesNothing()
{
    Editor editor;
    numberedPages(editor, 3);
    QSignalSpy moved(&editor, &Editor::pageMoved);
    editor.movePage(1, 1);
    QCOMPARE(widths(editor), QList<int>({101, 102, 103}));
    QCOMPARE(moved.size(), 0);
}

void TestEditor::insertPageInsertsThatPage()
{
    Editor editor;
    numberedPages(editor, 2);
    QInkDoc::Page page;
    page.appendElement(strokeAt(100, 100));
    page.setBackground(PageBackground::fromXournal(u"graph", u""));
    QSignalSpy inserted(&editor, &Editor::pageInserted);
    QSignalSpy removed(&editor, &Editor::pageRemoved);
    editor.undoStack().push(new InsertPageCommand(&editor, 1, page));
    QCOMPARE(editor.document().pages.size(), size_t(3));
    QCOMPARE(editor.document().pages.at(1).elements().size(), size_t(1));
    QCOMPARE(editor.document().pages.at(1).background(), page.background());
    QCOMPARE(inserted.size(), 1);
    QCOMPARE(inserted.at(0).at(0).value<size_t>(), size_t(1));
    QCOMPARE(editor.undoStack().undoText(), QStringLiteral("Insert Page"));
    editor.undoStack().undo();
    QCOMPARE(widths(editor), QList<int>({101, 102}));
    QCOMPARE(removed.size(), 1);
    QCOMPARE(removed.at(0).at(0).value<size_t>(), size_t(1));
}

void TestEditor::undoStepsKeepNoPictures()
{
    // A selection's picture may have 96 MB: each undo step would keep its own.
    TwoStrokes two;
    two.selectFirst();
    QUndoStack &stack = two.editor.undoStack();
    Selection clipboard;
    const auto drawn = [&two]() {
        two.editor.selection().updateBuffer(1.0, 1.0);
        return !two.editor.selection().buffer().isNull();
    };
    const QList<std::function<QUndoCommand *()>> commands = {
        [&] {
            return new TransformSelectionCommand(&two.editor, 0, QTransform::fromTranslate(5, 5));
        },
        [&] {
            return new ChangeColorOfSelectionCommand(&two.editor, Qt::red);
        },
        [&] {
            return new ChangePatternOfSelectionCommand(&two.editor, QInkDoc::dashLinePattern);
        },
        [&] {
            return new ChangePenWidthOfSelectionCommand(&two.editor, 7.0);
        },
        [&] {
            return new ChangeFontOfSelectionCommand(&two.editor, QFont());
        },
        [&] {
            return new ReleaseSelectionCommand(&two.editor, 0);
        },
        [&] {
            return new CutCommand(&two.editor, clipboard);
        },
        [&] {
            return new DeleteCommand(&two.editor);
        },
        [&] {
            return new PasteCommand(&two.editor, Selection());
        },
    };
    for (qsizetype i = 0; i < commands.size(); ++i) {
        QVERIFY(drawn());
        stack.push(commands.at(i)());
        stack.undo();
        QVERIFY2(two.editor.isSelectionShown() && two.editor.selection().elements().size() == 1, qPrintable(QString::number(i)));
        QVERIFY2(two.editor.selection().buffer().isNull(), qPrintable(QString::number(i)));
    }
}

void TestEditor::lassoOfNothingSelectsNothing()
{
    TwoStrokes two;
    QVERIFY(CreateSelectionCommand(&two.editor, 0, lasso(0, QRectF(500, 500, 30, 30))).selectsNothing());
    QVERIFY(!CreateSelectionCommand(&two.editor, 0, lasso(0, QRectF(90, 90, 30, 30))).selectsNothing());
    Editor empty;
    QVERIFY(!empty.selectAll(0));
    QCOMPARE(empty.undoStack().count(), 0);
    // In the page's order, whatever order they are found in.
    QVERIFY(two.editor.selectAll(0));
    QCOMPARE(two.editor.selection().elements().size(), size_t(2));
    QVERIFY(two.editor.selection().elements()[0]->boundingRect().top() < two.editor.selection().elements()[1]->boundingRect().top());
}

QTEST_MAIN(TestEditor)
#include "tst_editor.moc"
