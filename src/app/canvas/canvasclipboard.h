// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CANVASCLIPBOARD_H
#define CANVASCLIPBOARD_H

#include "core/formats/pdfreader.h"
#include "core/model/selection.h"

#include <QObject>
#include <QPointF>
#include <QSize>
#include <QString>

#include <cstddef>

class PenGestures;
class Widget;

// Copy, cut and paste on the canvas: elements, pictures, text and whole pages, through the clipboard
// all windows share and the system's.
class CanvasClipboard : public QObject
{
    Q_OBJECT

public:
    CanvasClipboard(Widget &canvas, PenGestures &gestures);

    // The elements copied or cut, shared by all windows so that they can be pasted in any.
    static QInkDoc::Selection &shared();
    // Whether the system clipboard holds a page a QInk copied.
    static bool hasPage();

    // What asks for the password of a PDF pasted from another document.
    void setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt);

    // Copies or cuts the selection, if there is one.
    void copy();
    void cut();
    // Copies elements as Copy copies a selection: Paste then pastes them, here or in any QInk.
    void copyElements(const QInkDoc::Selection &elements);

    // Pastes in the middle of the view, as the selection.
    void paste();
    void pasteImage();
    void pasteText();
    // Pastes copies of elements centred on a canvas position, as the selection: on the page there,
    // or the nearest page with the centre on its edge; snapped to the grid when that is on.
    void pasteSelectionAt(const QInkDoc::Selection &elements, QPointF canvasPos);

    // Copies the page, whole, to the system clipboard, where any QInk can paste it.
    void copyPage(size_t pageNum);
    // Inserts the clipboard's page at pageNum, one undo step; nothing when it holds none.
    void pastePage(size_t pageNum);

signals:
    // Something was copied or cut into the clipboard, which all windows share.
    void changed();
    // The picture pasted was not added, as it cannot be read (name is empty: it has no file); or it
    // was, made smaller to what a document holds.
    void pictureUnreadable(const QString &name);
    void pictureMadeSmaller(QSize from, QSize to);

private:
    // Pastes copies of elements in the middle of the view, as the selection.
    void pasteSelection(const QInkDoc::Selection &elements);

    Widget &m_canvas;
    PenGestures &m_gestures;
    QInkDoc::Selection &m_clipboard = shared();
    QInkDoc::Pdf::PasswordPrompt m_passwordPrompt;
};

#endif // CANVASCLIPBOARD_H
