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
    void cancel(const ToolEvent &event) override;

    // Ends editing: the text goes on the page, unless it is empty or only white space, which no one
    // could see there.
    void finish();
    // Whether a canvas position lies on the editor while it is open: the pen and fingers there are
    // the editor's, to put the cursor or select text.
    bool editorContains(QPointF canvasPos) const;
    // Whether the editor is open with text changed from what it opened with.
    bool hasUnsavedText() const;
    // Puts the text in the open editor, if there is any, on its page of a copy of the document, where
    // it will be when the editor closes.
    void putOpenTextOn(QInkDoc::Document &document) const;
    // Puts the editor where its place on the canvas is now.
    void placeEditor();

private:
    // The word an input method is still composing, such as an on-screen keyboard's, becomes text.
    void commitComposing();
    void startNew(QPointF mousePos);
    void startEditing(QPointF mousePos, size_t index);
    // The editor's font for a text in font, at the current zoom.
    QFont editorFont(const QFont &font) const;
    void styleEditor(size_t pageNum);

    ToolHost &m_host;
    QWidget *m_canvas;
    QPlainTextEdit *m_edit; // owned by the canvas, which deletes it after this tool
    QRect m_place; // the editor's, on the canvas
    QMetaObject::Connection m_editChanged;
    QInkDoc::Text m_text;
    size_t m_pageNum = 0; // the page the text is on
    // The text being edited, if it was on the page before: as it was, and its place among the
    // page's elements. It is off the page while the editor shows it, which is no undo step.
    struct Existing {
        QInkDoc::Text text;
        size_t index;
        QString inEditor; // as the editor gave it back when it opened: a no-break space as a space
    };
    std::optional<Existing> m_existing;
};

#endif // TEXTTOOL_H
