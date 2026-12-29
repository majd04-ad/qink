// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/canvasclipboard.h"
#include "app/canvas/pengestures.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/xmltext.h"
#include "core/model/image.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QClipboard>
#include <QImage>
#include <QMimeData>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

namespace
{

// The clipboard of all windows, deleted along with the application object.
std::unique_ptr<QInkDoc::Selection> sharedClipboard;

void deleteSharedClipboard()
{
    sharedClipboard.reset();
}

void putOnSystemClipboard(const QInkDoc::Selection &elements, qreal zoom)
{
    // A picture on white for other applications, twice as fine as it is seen, beside the elements
    // for any QInk.
    QGuiApplication::clipboard()->setMimeData(QInkDoc::Clipboard::elementsData(elements, elements.picture(2.0 * zoom, Qt::white)));
}

}

CanvasClipboard::CanvasClipboard(Widget &canvas, PenGestures &gestures)
    : m_canvas(canvas)
    , m_gestures(gestures)
{
}

QInkDoc::Selection &CanvasClipboard::shared()
{
    if (!sharedClipboard) {
        sharedClipboard = std::make_unique<QInkDoc::Selection>();
        // Copied text holds fonts, which must not outlive the application.
        qAddPostRoutine(deleteSharedClipboard);
    }
    return *sharedClipboard;
}

bool CanvasClipboard::hasPage()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    return data && data->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::PageMime));
}

void CanvasClipboard::setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt)
{
    m_passwordPrompt = std::move(prompt);
}

void CanvasClipboard::copy()
{
    if (m_canvas.currentState() == CanvasState::SELECTED) {
        copyElements(m_canvas.editor().selection());
    }
    m_canvas.updateCanvas();
}

void CanvasClipboard::copyElements(const QInkDoc::Selection &elements)
{
    m_clipboard = elements;
    // Kept elements were never shown: other applications get them at their size.
    const qreal zoom = m_clipboard.buffer().isNull() ? 1.0 : m_canvas.zoom();
    m_clipboard.dropBuffer(); // drawn again when pasted
    putOnSystemClipboard(m_clipboard, zoom);
    emit changed();
}

void CanvasClipboard::cut()
{
    m_gestures.end();
    if (!m_canvas.editor().isSelectionShown()) {
        return;
    }
    m_canvas.editor().cut(m_clipboard);
    if (!m_clipboard.elements().empty()) {
        putOnSystemClipboard(m_clipboard, m_canvas.zoom());
    }
    emit changed();
}

void CanvasClipboard::paste()
{
    // What another QInk process copied last; this one's own copy as it was (a turned selection's
    // box and all) while the clipboard is still its own.
    const QClipboard *clipboard = QGuiApplication::clipboard();
    const QMimeData *copied = clipboard->mimeData();
    const bool ours = clipboard->ownsClipboard() && !m_clipboard.elements().empty();
    if (!ours && copied && copied->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime))) {
        if (const std::optional<QInkDoc::Selection> elements = QInkDoc::Clipboard::elements(*copied)) {
            pasteSelection(*elements);
            return;
        }
    }
    pasteSelection(m_clipboard);
}

void CanvasClipboard::pasteSelection(const QInkDoc::Selection &elements)
{
    if (elements.empty() || m_canvas.currentState() == CanvasState::TEXTING) {
        return;
    }
    m_gestures.end(); // a shortcut pressed while drawing: its end would hide what is pasted
    // Centered in the view, on the page in its middle.
    const size_t pageNum = m_canvas.currentPage();
    const QWidget *view = m_canvas.scrollArea()->viewport();
    const QPointF viewCenter = m_canvas.fromView(QPointF(view->width() / 2, view->height() / 2));
    QPointF offset = m_canvas.pageLayout().toPage(viewCenter, pageNum) - elements.boundingRect().center();
    if (m_canvas.snappingToGrid()) {
        offset = m_canvas.pagePosToGrid(offset);
    }

    m_canvas.editor().paste(elements, pageNum, offset);
}

void CanvasClipboard::pasteSelectionAt(const QInkDoc::Selection &elements, QPointF canvasPos)
{
    if (elements.empty()) {
        return;
    }
    // The text being written is finished first, as a click beside it would.
    if (m_canvas.currentState() == CanvasState::TEXTING) {
        m_canvas.finishEditing();
    }
    m_gestures.end(); // dropped with a finger while the pen draws
    const QInkDoc::PageLayout layout = m_canvas.pageLayout();
    const auto &pages = m_canvas.editor().document().pages;
    size_t pageNum = layout.pageAt(canvasPos.y());
    // The gap below a page is the page's: nearer the next page, it is the next's.
    if (pageNum + 1 < pages.size()) {
        const qreal bottom = layout.toCanvas(QPointF(0, pages[pageNum].height()), pageNum).y();
        const qreal nextTop = layout.pageTop(pageNum + 1);
        if (canvasPos.y() > bottom && nextTop - canvasPos.y() < canvasPos.y() - bottom) {
            ++pageNum;
        }
    }
    const QInkDoc::Page &page = pages[pageNum];
    QPointF centre = layout.toPage(canvasPos, pageNum);
    centre = QPointF(std::clamp(centre.x(), 0.0, page.width()), std::clamp(centre.y(), 0.0, page.height()));
    QPointF offset = centre - elements.boundingRect().center();
    if (m_canvas.snappingToGrid()) {
        offset = m_canvas.pagePosToGrid(offset);
    }
    m_canvas.editor().paste(elements, pageNum, offset);
}

void CanvasClipboard::pasteImage()
{
    const QMimeData *mimeData = QApplication::clipboard()->mimeData();
    if (mimeData && mimeData->hasImage()) {
        const QImage image = qvariant_cast<QImage>(mimeData->imageData());
        if (image.isNull()) {
            emit pictureUnreadable(QString());
            return;
        }
        pasteSelection(QInkDoc::Editor::imageSelection(image));
        if (!QInkDoc::Image::fits(image.size())) {
            emit pictureMadeSmaller(image.size(), QInkDoc::Image::fittedSize(image.size()));
        }
    }
}

void CanvasClipboard::pasteText()
{
    const QMimeData *mimeData = QApplication::clipboard()->mimeData();
    if (!mimeData) {
        return;
    }
    // Nothing, if the text holds only characters a document cannot.
    if (const QString text = QInkDoc::XmlText::cleaned(mimeData->text()); !text.isEmpty()) {
        pasteSelection(QInkDoc::Editor::textSelection(text));
    }
}

void CanvasClipboard::copyPage(size_t pageNum)
{
    m_canvas.finishEditing();
    if (pageNum < m_canvas.editor().document().pages.size()) {
        QGuiApplication::clipboard()->setMimeData(QInkDoc::Clipboard::pageData(m_canvas.editor().document().pages.at(pageNum)));
        // The clipboard holds a page now, not elements to paste.
        m_clipboard = QInkDoc::Selection();
        emit changed();
    }
}

void CanvasClipboard::pastePage(size_t pageNum)
{
    m_canvas.finishEditing();
    const QMimeData *copied = QGuiApplication::clipboard()->mimeData();
    if (!copied || pageNum > m_canvas.editor().document().pages.size()) {
        return;
    }
    // A PDF this document shows already is shared, and its password not asked again.
    const auto known = [this](const QString &entryName) -> QInkDoc::PdfRef {
        for (const QInkDoc::Page &page : m_canvas.editor().document().pages) {
            if (page.hasPdf() && page.pdf()->entryName == entryName) {
                return page.pdf();
            }
        }
        return nullptr;
    };
    if (const std::optional<QInkDoc::Page> page = QInkDoc::Clipboard::page(*copied, m_passwordPrompt, known)) {
        m_canvas.editor().undoStack().push(new InsertPageCommand(&m_canvas.editor(), pageNum, *page));
        m_canvas.updateCanvas();
    }
}
