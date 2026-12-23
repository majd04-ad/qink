// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMMANDS_H
#define COMMANDS_H

#include "core/editing/editor.h"
#include "core/formats/qinkdoc.h"
#include "core/model/page.h"
#include <QUndoCommand>
#include <memory>

// The undo commands. Each changes the document or the selection of an Editor, which tells the
// views what changed.

class AddElementCommand : public QUndoCommand
{
public:
    AddElementCommand(QInkDoc::Editor *newEditor,
                      size_t newPageNum,
                      std::unique_ptr<QInkDoc::Element> newElement,
                      bool newAtEnd = true,
                      size_t newElementNum = 0,
                      bool newUpdate = true,
                      bool newUpdateSuccessive = true,
                      QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    std::unique_ptr<QInkDoc::Element> element;
    size_t elementNum;
    size_t pageNum;
    bool update;
    bool updateSuccessive;
    bool atEnd;
};

class RemoveElementCommand : public QUndoCommand
{
public:
    RemoveElementCommand(QInkDoc::Editor *newEditor, size_t newPageNum, size_t newElementNum, bool newUpdate = true, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    std::unique_ptr<QInkDoc::Element> element;
    size_t elementNum;
    size_t pageNum;
    bool update;
};

class CreateSelectionCommand : public QUndoCommand
{
public:
    CreateSelectionCommand(QInkDoc::Editor *editor, size_t pageNum, const QInkDoc::Selection &selection, QUndoCommand *parent = nullptr);
    // Whether the lasso found nothing: whoever made the command then lets it go.
    bool selectsNothing() const;
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *m_editor;
    QPolygonF m_selectionPolygon;
    std::vector<QPair<std::unique_ptr<QInkDoc::Element>, size_t>> m_elementsAndPositions;
    QInkDoc::Selection m_selection;
    size_t m_pageNum;
};

class ReleaseSelectionCommand : public QUndoCommand
{
public:
    ReleaseSelectionCommand(QInkDoc::Editor *newEditor, size_t newPageNum, bool toTheBack = false, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Selection selection;
    size_t pageNum;
    bool m_toTheBack;
};

class TransformSelectionCommand : public QUndoCommand
{
public:
    // Each is an undo step of its own, except the end of a gesture: a transform that belongs to the
    // one just pushed (the selection brought back onto its page), and is merged into it.
    enum class Part {
        Gesture,
        EndOfGesture
    };
    TransformSelectionCommand(QInkDoc::Editor *newEditor,
                              size_t newPageNum,
                              QTransform newTransform,
                              Part newPart = Part::Gesture,
                              QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;
    int id() const override
    {
        return 1;
    }
    bool mergeWith(const QUndoCommand *other) override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Selection selection;
    QTransform transform;
    size_t pageNum;
    Part part;
};

class ChangeFontOfSelectionCommand : public QUndoCommand
{
public:
    ChangeFontOfSelectionCommand(QInkDoc::Editor *editor, QFont font, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *m_editor;
    QInkDoc::Selection m_selection;
    QFont m_font;
};

class ChangeColorOfSelectionCommand : public QUndoCommand
{
public:
    ChangeColorOfSelectionCommand(QInkDoc::Editor *editor, QColor color, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *m_editor;
    QInkDoc::Selection m_selection;
    QColor m_color;
};

class ChangePatternOfSelectionCommand : public QUndoCommand
{
public:
    ChangePatternOfSelectionCommand(QInkDoc::Editor *editor, QVector<qreal> pattern, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *m_editor;
    QInkDoc::Selection m_selection;
    QVector<qreal> m_pattern;
};

class ChangePenWidthOfSelectionCommand : public QUndoCommand
{
public:
    ChangePenWidthOfSelectionCommand(QInkDoc::Editor *newEditor, qreal penWidth, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Selection selection;
    qreal m_penWidth;
};

class AddPageCommand : public QUndoCommand
{
public:
    AddPageCommand(QInkDoc::Editor *newEditor, size_t newPageNum, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Page page;
    size_t pageNum;
};

class RemovePageCommand : public QUndoCommand
{
public:
    RemovePageCommand(QInkDoc::Editor *newEditor, size_t newPageNum, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Page page;
    size_t pageNum;
};

// Moves the page at from to to (its place afterwards).
class MovePageCommand : public QUndoCommand
{
public:
    MovePageCommand(QInkDoc::Editor *newEditor, size_t newFrom, size_t newTo, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    size_t from;
    size_t to;
};

// Inserts a given page, such as a copy of another, at pageNum.
class InsertPageCommand : public QUndoCommand
{
public:
    InsertPageCommand(QInkDoc::Editor *newEditor, size_t newPageNum, const QInkDoc::Page &newPage, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Page page;
    size_t pageNum;
};

class PasteCommand : public QUndoCommand
{
public:
    PasteCommand(QInkDoc::Editor *newEditor, const QInkDoc::Selection &newSelection, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Selection pasteSelection;
    QInkDoc::Selection previousSelection;
    bool previousShown;
};

class CutCommand : public QUndoCommand
{
public:
    // Takes the selection away; Editor::cut() puts it on the clipboard, once: redone, the cut
    // leaves what was copied since.
    explicit CutCommand(QInkDoc::Editor *newEditor, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Selection previousSelection;
    bool previousShown;
};

class DeleteCommand : public QUndoCommand
{
public:
    DeleteCommand(QInkDoc::Editor *newEditor, QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    QInkDoc::Selection previousSelection;
    bool previousShown;
};

class ChangePageSettingsCommand : public QUndoCommand
{
public:
    ChangePageSettingsCommand(QInkDoc::Editor *newEditor,
                              size_t newPageNum,
                              QSizeF newSize,
                              QColor newBackgroundColor,
                              QInkDoc::PageBackground newBackground,
                              QUndoCommand *parent = nullptr);
    void undo() override;
    void redo() override;

private:
    QInkDoc::Editor *editor;
    size_t pageNum;
    QSizeF prevSize;
    QSizeF size;
    QColor prevBackgroundColor;
    QColor backgroundColor;
    QInkDoc::PageBackground prevBackground;
    QInkDoc::PageBackground background;
};

#endif
