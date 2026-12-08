// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TEXTTOOL_H
#define TEXTTOOL_H

#include "app/canvas/tools/canvastool.h"
#include "core/model/text.h"

#include <QMetaObject>

#include <optional>
#include <utility>

class QPlainTextEdit;
class QWidget;

// Writes text. Lifting the pen on a text opens it in an editor over the canvas (taking it off the
// page until editing ends); lifting it anywhere else opens an empty editor there. While the editor
// is open the canvas takes no other input, and the next lift of the pen ends editing.
class TextTool : public CanvasTool
{
public:
    // The editor is a child of the canvas.
    TextTool(ToolHost &host, QWidget *canvas);
    ~TextTool() override;

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;

    // Ends editing: the text goes on the page, unless it is empty.
    void finish();
    // Whether a canvas position lies on the editor while it is open: the pen and fingers there are
    // the editor's, to put the cursor or select text.
    bool editorContains(QPointF canvasPos) const;
    // Whether the editor is open with text changed from what it opened with.
    bool hasUnsavedText() const;
    // The text in the open editor and the page it is on; std::nullopt when the editor is closed or
    // empty.
    std::optional<std::pair<size_t, QInkDoc::Text>> openText() const;

private:
    void startNew(QPointF mousePos);
    void startEditing(QPointF mousePos, size_t index);
    // The editor's font for a text in font, at the current zoom.
    QFont editorFont(const QFont &font) const;
    void styleEditor(size_t pageNum);

    ToolHost &m_host;
    QWidget *m_canvas;
    QPlainTextEdit *m_edit; // owned by the canvas, which deletes it after this tool
    QMetaObject::Connection m_editChanged;
    QInkDoc::Text m_text;
    size_t m_pageNum = 0; // the page the text is on
    // Whether existing text is being edited: taking it off the page and putting it back are one
    // undo step.
    bool m_editingExisting = false;
};

#endif // TEXTTOOL_H
