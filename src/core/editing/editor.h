// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef EDITOR_H
#define EDITOR_H

#include "core/model/document.h"
#include "core/model/selection.h"

#include <QObject>
#include <QSizeF>
#include <QUndoStack>

namespace QInkDoc
{

// What a QInk window edits: a document, a selection lifted off one of its pages, and the undo
// history of both. The undo commands (commands.h) change them through an Editor, which tells
// views what changed, so that the commands need not know about the canvas. Elements added to or
// removed from a page mark the page's dirty rect, which views redraw.
class Editor : public QObject
{
    Q_OBJECT

public:
    explicit Editor(QObject *parent = nullptr);
    // Destroys the undo stack without its signals: clearing it as it goes would tell listeners,
    // such as a window being destroyed around the editor, that its index changed.
    ~Editor() override;

    Document &document();
    const Document &document() const;
    // Replaces the document and forgets the undo history.
    void setDocument(Document document);

    // The selection: elements taken off a page to be moved, changed, cut or copied together.
    Selection &selection();
    const Selection &selection() const;
    // Whether the selection is shown (its elements are off their page). Setting it, whether or not
    // it changes, emits selectionShown.
    bool isSelectionShown() const;
    void setSelectionShown(bool shown);

    QUndoStack &undoStack();

    // Whether the document differs from its file: an undo step was done or undone since it was
    // saved, or it was imported and not yet saved as a QInk document. Every edit is an undo step.
    bool isModified() const;
    // The document was just saved: it is unmodified until the next edit, undo or redo.
    void setSaved();

    // Edits as the user makes them: each is one undo step, or does nothing.
    // Selects every element on a page; false, changing nothing, if the page has none.
    bool selectAll(size_t pageNum);
    // Puts the shown selection back onto its page.
    void releaseSelection();
    // Shows a copy of elements on a page, moved by offset (page units), as the selection, after
    // letting go of a shown selection.
    void paste(const Selection &elements, size_t pageNum, QPointF offset);
    // Moves the shown selection back onto its page if it was let go outside it, where it could not
    // be seen: part of the move, resize or turn before it, not an undo step of its own.
    void keepSelectionOnPage();
    // Takes the shown selection off into clipboard.
    void cut(Selection &clipboard);
    void deleteSelection();
    // Puts the shown selection back onto its page, below everything else.
    void sendSelectionToBack();

    // Selections to paste: an image (at half its pixel size, made smaller past Image::MaxPixels) or
    // a text, at the page's top left.
    static Selection imageSelection(const QImage &image);
    static Selection textSelection(const QString &text);

    // Page changes, each followed by its signal.
    void insertPage(size_t pageNum, const Page &page);
    void removePage(size_t pageNum);
    // Moves the page at from so that it is at to afterwards; nothing when they are the same.
    void movePage(size_t from, size_t to);
    void setPageSettings(size_t pageNum, QSizeF size, QColor backgroundColor, const PageBackground &background);

signals:
    void pageInserted(size_t pageNum);
    void pageRemoved(size_t pageNum);
    void pageMoved(size_t from, size_t to); // to: where the page is now
    void pageChanged(size_t pageNum); // its size, background color or paper
    void selectionShown(bool shown);
    void modifiedChanged();

private:
    Document m_document;
    Selection m_selection;
    bool m_selectionShown = false;
    QUndoStack m_undoStack;
};

}

#endif // EDITOR_H
