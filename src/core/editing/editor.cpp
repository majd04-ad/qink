// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/editing/editor.h"
#include "core/editing/commands.h"
#include "core/formats/xmltext.h"
#include "core/model/image.h"
#include "core/model/text.h"

#include <algorithm>
#include <memory>

namespace QInkDoc
{

Editor::Editor(QObject *parent)
    : QObject(parent)
{
    connect(&m_undoStack, &QUndoStack::cleanChanged, this, &Editor::modifiedChanged);
}

Editor::~Editor()
{
    m_undoStack.blockSignals(true);
}

Document &Editor::document()
{
    return m_document;
}

const Document &Editor::document() const
{
    return m_document;
}

void Editor::setDocument(Document document)
{
    m_document = std::move(document);
    m_undoStack.clear();
    emit modifiedChanged(); // whether or not the undo stack was clean, the document may differ
}

Selection &Editor::selection()
{
    return m_selection;
}

const Selection &Editor::selection() const
{
    return m_selection;
}

bool Editor::isSelectionShown() const
{
    return m_selectionShown;
}

void Editor::setSelectionShown(bool shown)
{
    m_selectionShown = shown;
    emit selectionShown(shown);
}

QUndoStack &Editor::undoStack()
{
    return m_undoStack;
}

bool Editor::isModified() const
{
    return m_document.documentChanged() || !m_undoStack.isClean();
}

void Editor::setSaved()
{
    m_document.setDocumentChanged(false);
    m_undoStack.setClean();
    emit modifiedChanged();
}

bool Editor::selectAll(size_t pageNum)
{
    releaseSelection(); // before the elements are looked for: it may hold some of the page's
    QRectF selectRect;
    for (const auto &element : m_document.pages.at(pageNum).elements()) {
        selectRect = selectRect.united(element->boundingRect());
    }
    Selection selection;
    selection.setPageNum(pageNum);
    selection.setSelectionPolygon(QPolygonF(selectRect));
    auto command = std::make_unique<CreateSelectionCommand>(this, pageNum, selection);
    if (command->selectsNothing()) {
        return false;
    }
    m_undoStack.push(command.release());
    return true;
}

void Editor::releaseSelection()
{
    if (m_selectionShown) {
        m_undoStack.push(new ReleaseSelectionCommand(this, m_selection.pageNum()));
    }
}

void Editor::paste(const Selection &elements, size_t pageNum, QPointF offset)
{
    Selection pasted = elements;
    pasted.setPageNum(pageNum);
    pasted.transform(QTransform::fromTranslate(offset.x(), offset.y()), pageNum);
    const Page &page = m_document.pages.at(pageNum);
    if (const QPointF back = pasted.offsetOntoPage(QSizeF(page.width(), page.height())); !back.isNull()) {
        pasted.transform(QTransform::fromTranslate(back.x(), back.y()), pageNum);
    }
    pasted.finalize();

    m_undoStack.beginMacro(QStringLiteral("Paste"));
    releaseSelection();
    m_undoStack.push(new PasteCommand(this, pasted));
    m_undoStack.endMacro();
}

void Editor::keepSelectionOnPage()
{
    if (!m_selectionShown) {
        return;
    }
    const Page &page = m_document.pages.at(m_selection.pageNum());
    if (const QPointF back = m_selection.offsetOntoPage(QSizeF(page.width(), page.height())); !back.isNull()) {
        // Merged into the change before it, which put it there.
        m_undoStack.push(new TransformSelectionCommand(this,
                                                       m_selection.pageNum(),
                                                       QTransform::fromTranslate(back.x(), back.y()),
                                                       TransformSelectionCommand::Part::EndOfGesture));
    }
}

void Editor::cut(Selection &clipboard)
{
    if (m_selectionShown) {
        clipboard = m_selection;
        clipboard.dropBuffer(); // drawn again when pasted
        m_undoStack.push(new CutCommand(this));
    }
}

void Editor::deleteSelection()
{
    if (m_selectionShown) {
        m_undoStack.push(new DeleteCommand(this));
    }
}

void Editor::sendSelectionToBack()
{
    if (m_selectionShown) {
        m_undoStack.push(new ReleaseSelectionCommand(this, m_selection.pageNum(), true));
    }
}

Selection Editor::imageSelection(const QImage &image)
{
    Image element(QPointF(0, 0));
    element.m_image = Image::fitted(image);
    element.transform(QTransform::fromScale(0.5, 0.5));
    Selection selection;
    selection.appendElement(element.clone());
    selection.finalize();
    return selection;
}

Selection Editor::textSelection(const QString &text)
{
    Text element;
    element.m_text = XmlText::cleaned(text);
    Selection selection;
    selection.appendElement(element.clone());
    selection.finalize();
    return selection;
}

void Editor::insertPage(size_t pageNum, const Page &page)
{
    m_document.pages.insert(pageNum, page);
    emit pageInserted(pageNum);
}

void Editor::removePage(size_t pageNum)
{
    m_document.pages.erase(pageNum);
    emit pageRemoved(pageNum);
}

void Editor::movePage(size_t from, size_t to)
{
    if (from == to) {
        return;
    }
    m_document.pages.move(from, to);
    emit pageMoved(from, to);
}

void Editor::setPageSettings(size_t pageNum, QSizeF size, QColor backgroundColor, const PageBackground &background)
{
    Page &page = m_document.pages.edit(pageNum);
    page.setWidth(size.width());
    page.setHeight(size.height());
    page.setBackgroundColor(backgroundColor);
    page.setBackground(background);
    emit pageChanged(pageNum);
}

}
