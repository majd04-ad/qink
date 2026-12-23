// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/editing/commands.h"
#include "core/model/element.h"
#include <QCoreApplication>
#include <algorithm>
#include <memory>
#include <utility>

namespace
{

QString commandText(const char *text)
{
    return QCoreApplication::translate("Commands", text);
}

}

/******************************************************************************
** AddElementCommand
*/

/**
 * @brief AddElementCommand::AddElementCommand
 * @param newEditor
 * @param newPageNum
 * @param newElement
 * @param newElementNum
 * @param newUpdate
 * @param newUpdateSuccessive
 * @param parent
 * @todo remove parameter newUpdate
 */
AddElementCommand::AddElementCommand(QInkDoc::Editor *newEditor,
                                     size_t newPageNum,
                                     std::unique_ptr<QInkDoc::Element> newElement,
                                     bool newAtEnd,
                                     size_t newElementNum,
                                     bool newUpdate,
                                     bool newUpdateSuccessive,
                                     QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Add Element"));
    pageNum = newPageNum;
    editor = newEditor;
    element = std::move(newElement);
    elementNum = newElementNum;
    update = newUpdate;
    updateSuccessive = newUpdateSuccessive;
    atEnd = newAtEnd;
}

void AddElementCommand::undo()
{
    if (atEnd) {
        editor->document().pages.edit(pageNum).removeElementAt(editor->document().pages[pageNum].elements().size() - 1);
    } else {
        editor->document().pages.edit(pageNum).removeElementAt(elementNum);
    }
}

void AddElementCommand::redo()
{
    if (atEnd) {
        editor->document().pages.edit(pageNum).appendElement(element->clone());
    } else {
        editor->document().pages.edit(pageNum).insertElement(elementNum, element->clone());
    }
}

/******************************************************************************
** RemoveElementCommand
*/

/**
 * @brief RemoveElementCommand::RemoveElementCommand
 * @param newEditor
 * @param newPageNum
 * @param newElementNum
 * @param newUpdate
 * @param parent
 * @todo remove parameter newUpdate
 */
RemoveElementCommand::RemoveElementCommand(QInkDoc::Editor *newEditor, size_t newPageNum, size_t newElementNum, bool newUpdate, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Remove Element"));
    pageNum = newPageNum;
    editor = newEditor;
    elementNum = newElementNum;
    element = editor->document().pages[pageNum].elements()[elementNum]->clone();
    update = newUpdate;
}

void RemoveElementCommand::undo()
{
    editor->document().pages.edit(pageNum).insertElement(elementNum, element->clone());
}

void RemoveElementCommand::redo()
{
    editor->document().pages.edit(pageNum).removeElementAt(elementNum);
}

/******************************************************************************
** CreateSelectionCommand
*/

CreateSelectionCommand::CreateSelectionCommand(QInkDoc::Editor *editor, size_t pageNum, const QInkDoc::Selection &selection, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Create Selection"));
    m_editor = editor;
    m_pageNum = pageNum;
    m_selection = selection;
    m_selectionPolygon = selection.selectionPolygon();

    m_elementsAndPositions = editor->document().pages[pageNum].getElements(m_selectionPolygon);

    // Last first, as they are found; in the page's order in the selection.
    std::for_each(m_elementsAndPositions.crbegin(), m_elementsAndPositions.crend(), [this](const auto &found) {
        m_selection.appendElement(found.first->clone());
    });
    m_selection.turnBoxToElements();
    m_selection.finalize();
}

bool CreateSelectionCommand::selectsNothing() const
{
    return m_elementsAndPositions.empty();
}

void CreateSelectionCommand::undo()
{
    m_editor->document().pages.edit(m_pageNum).insertElements(m_elementsAndPositions);

    m_editor->setSelectionShown(false);
}

void CreateSelectionCommand::redo()
{
    // One shown already would lose its elements: whoever selects lets it go first.
    Q_ASSERT(!m_editor->isSelectionShown());
    for (auto &sAndP : m_elementsAndPositions) {
        m_editor->document().pages.edit(m_pageNum).removeElementAt(sAndP.second);
    }
    m_editor->selection() = m_selection;
    m_editor->setSelectionShown(true);
}

/******************************************************************************
** ReleaseSelectionCommand
*/

ReleaseSelectionCommand::ReleaseSelectionCommand(QInkDoc::Editor *newEditor, size_t newPageNum, bool toTheBack, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Release Selection"));

    editor = newEditor;
    selection = editor->selection();
    selection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    pageNum = newPageNum;
    m_toTheBack = toTheBack;
}

void ReleaseSelectionCommand::undo()
{
    editor->selection() = selection;
    for (size_t i = 0; i < editor->selection().elements().size(); ++i) {
        if (m_toTheBack) {
            editor->document().pages.edit(pageNum).removeFirstElement();
        } else {
            editor->document().pages.edit(pageNum).removeLastElement();
        }
    }
    editor->setSelectionShown(true);
}

void ReleaseSelectionCommand::redo()
{
    size_t pageNum = editor->selection().pageNum();
    if (m_toTheBack) {
        editor->document().pages.edit(pageNum).prependElements(editor->selection().elements());
    } else {
        editor->document().pages.edit(pageNum).appendElements(editor->selection().elements());
    }
    editor->setSelectionShown(false);
}

/******************************************************************************
** TransformSelectionCommand
*/

TransformSelectionCommand::TransformSelectionCommand(QInkDoc::Editor *newEditor, size_t newPageNum, QTransform newTransform, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Transform Selection"));

    editor = newEditor;
    pageNum = newPageNum;
    selection = editor->selection();
    selection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    transform = newTransform;
}

void TransformSelectionCommand::undo()
{
    editor->selection() = selection;
}

void TransformSelectionCommand::redo()
{
    editor->selection().transform(transform, pageNum);
}

bool TransformSelectionCommand::mergeWith(const QUndoCommand *other)
{
    if (other->id() != id())
        return false;
    transform *= static_cast<const TransformSelectionCommand *>(other)->transform;
    pageNum = static_cast<const TransformSelectionCommand *>(other)->pageNum;
    // Moved and moved back: nothing to undo.
    setObsolete(transform.isIdentity() && pageNum == selection.pageNum());

    return true;
}

/******************************************************************************
** ChangeFontOfSelectionCommand
*/

ChangeFontOfSelectionCommand::ChangeFontOfSelectionCommand(QInkDoc::Editor *editor, QFont font, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Change Font"));

    m_editor = editor;
    m_selection = m_editor->selection();
    m_selection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    m_font = font;
}

void ChangeFontOfSelectionCommand::undo()
{
    m_editor->selection() = m_selection;
}

void ChangeFontOfSelectionCommand::redo()
{
    for (size_t i = 0; i < m_editor->selection().elements().size(); ++i) {
        m_editor->selection().changeFont(i, m_font);
    }
}

/******************************************************************************
** ChangeColorOfSelectionCommand
*/

ChangeColorOfSelectionCommand::ChangeColorOfSelectionCommand(QInkDoc::Editor *editor, QColor color, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Change Color"));

    m_editor = editor;
    m_selection = m_editor->selection();
    m_selection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    m_color = color;
}

void ChangeColorOfSelectionCommand::undo()
{
    m_editor->selection() = m_selection;
}

void ChangeColorOfSelectionCommand::redo()
{
    for (size_t i = 0; i < m_editor->selection().elements().size(); ++i) {
        m_editor->selection().changeStrokeColor(i, m_color);
    }
}

/******************************************************************************
** ChangePatternOfSelectionCommand
*/

ChangePatternOfSelectionCommand::ChangePatternOfSelectionCommand(QInkDoc::Editor *editor, QVector<qreal> pattern, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Change Pattern"));

    m_editor = editor;
    m_selection = m_editor->selection();
    m_selection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    m_pattern = pattern;
}

void ChangePatternOfSelectionCommand::undo()
{
    m_editor->selection() = m_selection;
}

void ChangePatternOfSelectionCommand::redo()
{
    for (size_t i = 0; i < m_editor->selection().elements().size(); ++i) {
        m_editor->selection().changeStrokePattern(i, m_pattern);
    }
}

/******************************************************************************
** ChangePenWidthOfSelection
*/

ChangePenWidthOfSelectionCommand::ChangePenWidthOfSelectionCommand(QInkDoc::Editor *newEditor, qreal penWidth, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Change Pen Width"));

    editor = newEditor;
    selection = editor->selection();
    selection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    m_penWidth = penWidth;
}

void ChangePenWidthOfSelectionCommand::undo()
{
    editor->selection() = selection;
}

void ChangePenWidthOfSelectionCommand::redo()
{
    for (size_t i = 0; i < editor->selection().elements().size(); ++i) {
        editor->selection().changePenWidth(i, m_penWidth);
    }
}

/******************************************************************************
** AddPageCommand
*/

AddPageCommand::AddPageCommand(QInkDoc::Editor *newEditor, size_t newPageNum, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Add Page"));
    editor = newEditor;
    pageNum = newPageNum;
}

void AddPageCommand::undo()
{
    editor->removePage(pageNum);
}

void AddPageCommand::redo()
{
    page = QInkDoc::Page();
    size_t pageNumForSettings;

    if (pageNum == 0)
        pageNumForSettings = pageNum;
    else
        pageNumForSettings = pageNum - 1;

    page.setWidth(editor->document().pages[pageNumForSettings].width());
    page.setHeight(editor->document().pages[pageNumForSettings].height());
    page.setBackgroundColor(editor->document().pages[pageNumForSettings].backgroundColor());
    page.setBackground(editor->document().pages[pageNumForSettings].background()); // the same paper

    editor->insertPage(pageNum, page);
}

/******************************************************************************
** RemovePageCommand
*/

RemovePageCommand::RemovePageCommand(QInkDoc::Editor *newEditor, size_t newPageNum, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Remove Page"));
    editor = newEditor;
    pageNum = newPageNum;
    page = editor->document().pages[pageNum];
}

void RemovePageCommand::undo()
{
    editor->insertPage(pageNum, page);
}

void RemovePageCommand::redo()
{
    editor->removePage(pageNum);
}

/******************************************************************************
** MovePageCommand
*/

MovePageCommand::MovePageCommand(QInkDoc::Editor *newEditor, size_t newFrom, size_t newTo, QUndoCommand *parent)
    : QUndoCommand(parent)
    , editor(newEditor)
    , from(newFrom)
    , to(newTo)
{
    setText(commandText("Move Page"));
}

void MovePageCommand::undo()
{
    editor->movePage(to, from);
}

void MovePageCommand::redo()
{
    editor->movePage(from, to);
}

/******************************************************************************
** InsertPageCommand
*/

InsertPageCommand::InsertPageCommand(QInkDoc::Editor *newEditor, size_t newPageNum, const QInkDoc::Page &newPage, QUndoCommand *parent)
    : QUndoCommand(parent)
    , editor(newEditor)
    , page(newPage)
    , pageNum(newPageNum)
{
    setText(commandText("Insert Page"));
}

void InsertPageCommand::undo()
{
    editor->removePage(pageNum);
}

void InsertPageCommand::redo()
{
    editor->insertPage(pageNum, page);
}

/******************************************************************************
** PasteCommand
*/

PasteCommand::PasteCommand(QInkDoc::Editor *newEditor, const QInkDoc::Selection &newSelection, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Paste"));
    editor = newEditor;
    pasteSelection = newSelection;
    previousSelection = editor->selection();
    previousSelection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    previousShown = editor->isSelectionShown();
}

void PasteCommand::undo()
{
    editor->selection() = previousSelection;
    editor->setSelectionShown(previousShown);
}

void PasteCommand::redo()
{
    editor->selection() = pasteSelection;
    editor->setSelectionShown(true);
}

/******************************************************************************
** CutCommand
*/

CutCommand::CutCommand(QInkDoc::Editor *newEditor, QInkDoc::Selection &clipboard, QUndoCommand *parent)
    : QUndoCommand(parent)
    , m_clipboard(clipboard)
{
    setText(commandText("Cut"));
    editor = newEditor;
    previousSelection = editor->selection();
    previousSelection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    previousShown = editor->isSelectionShown();
}

void CutCommand::undo()
{
    editor->selection() = previousSelection;
    editor->setSelectionShown(previousShown);
}

void CutCommand::redo()
{
    m_clipboard = previousSelection;
    editor->selection() = QInkDoc::Selection();
    editor->setSelectionShown(false);
}

/******************************************************************************
** DeleteCommand
*/

DeleteCommand::DeleteCommand(QInkDoc::Editor *newEditor, QUndoCommand *parent)
    : QUndoCommand(parent)
{
    setText(commandText("Delete"));
    editor = newEditor;
    previousSelection = editor->selection();
    previousSelection.dropBuffer(); // drawn again when shown: an undo step keeps no picture
    previousShown = editor->isSelectionShown();
}

void DeleteCommand::undo()
{
    editor->selection() = previousSelection;
    editor->setSelectionShown(previousShown);
}

void DeleteCommand::redo()
{
    editor->selection() = QInkDoc::Selection();
    editor->setSelectionShown(false);
}

/******************************************************************************
** ChangePageSettingsCommand
*/

ChangePageSettingsCommand::ChangePageSettingsCommand(QInkDoc::Editor *newEditor,
                                                     size_t newPageNum,
                                                     QSizeF newSize,
                                                     QColor newBackgroundColor,
                                                     QInkDoc::PageBackground newBackground,
                                                     QUndoCommand *parent)
    : QUndoCommand(parent)
{
    editor = newEditor;
    pageNum = newPageNum;
    prevSize = QSizeF(editor->document().pages[pageNum].width(), editor->document().pages[pageNum].height());
    size = newSize;
    prevBackgroundColor = editor->document().pages[pageNum].backgroundColor();
    backgroundColor = newBackgroundColor;
    prevBackground = editor->document().pages[pageNum].background();
    background = std::move(newBackground);
    // A page showing a PDF page keeps the PDF's size and no paper, whatever is applied to it.
    if (editor->document().pages[pageNum].hasPdf()) {
        size = prevSize;
        backgroundColor = prevBackgroundColor;
        background = prevBackground;
    }
}

void ChangePageSettingsCommand::undo()
{
    editor->setPageSettings(pageNum, prevSize, prevBackgroundColor, prevBackground);
}

void ChangePageSettingsCommand::redo()
{
    editor->setPageSettings(pageNum, size, backgroundColor, background);
}
