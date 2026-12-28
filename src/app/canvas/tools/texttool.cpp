// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/texttool.h"
#include "core/editing/commands.h"
#include "core/formats/xmltext.h"
#include "core/logging.h"

#include <QFontMetrics>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTransform>
#include <QWidget>

#include <utility>

namespace
{

// Whether nothing of a text would show on the page: it has no characters but white space.
bool isBlank(const QString &text)
{
    return text.trimmed().isEmpty();
}

}

TextTool::TextTool(ToolHost &host, QWidget *canvas)
    : m_host(host)
    , m_canvas(canvas)
    , m_edit(new QPlainTextEdit(canvas))
{
    m_edit->setWordWrapMode(QTextOption::NoWrap);
    m_edit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editChanged = QObject::connect(m_edit, &QPlainTextEdit::textChanged, m_edit, [this]() {
        // The editor grows with its text.
        QFontMetrics fm(m_edit->font());
        QRectF textRect = fm.boundingRect(QRect(), Qt::AlignLeft, m_edit->toPlainText());
        QRectF place = m_place;
        place.setWidth(textRect.width() + 5 * m_host.zoom());
        place.setHeight(textRect.height() + 5 * m_host.zoom());
        m_place = place.toRect();
        placeEditor();
        m_text.m_text = QInkDoc::XmlText::cleaned(m_edit->toPlainText());
        m_host.editedTextChanged();
    });
    m_edit->hide();
    QObject::connect(m_edit->document(), &QTextDocument::modificationChanged, m_edit, [this] {
        m_host.editedTextChanged();
    });
    // The on-screen keyboard: a pen tap that also makes QInk's window the active one opens the
    // editor before the window has the keyboard focus, and the keyboard did not come up then. It is
    // asked for again once the window is active.
    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, m_edit, [edit = m_edit](QWindow *window) {
        if (window && edit->isVisible() && edit->hasFocus()) {
            QGuiApplication::inputMethod()->show();
        }
    });
}

TextTool::~TextTool()
{
    QObject::disconnect(m_editChanged);
}

void TextTool::press(const ToolEvent &event)
{
    Q_UNUSED(event)
}

void TextTool::move(const ToolEvent &event)
{
    Q_UNUSED(event)
}

void TextTool::cancel(const ToolEvent &event)
{
    Q_UNUSED(event) // the text would start as the pen lifts
}

void TextTool::release(const ToolEvent &event)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(event.pos.y());
    const QPointF pagePos = layout.toPage(event.pos, pageNum);

    // The topmost first: later elements lie over earlier ones.
    const auto &elements = m_host.editor().document().pages.at(pageNum).elements();
    for (size_t i = elements.size(); i-- > 0;) {
        if (dynamic_cast<const QInkDoc::Text *>(elements.at(i).get()) && elements.at(i)->boundingRect().contains(pagePos)) {
            startEditing(event.pos, i);
            return;
        }
    }
    startNew(event.pos);
}

void TextTool::placeEditor()
{
    m_edit->setGeometry(QRect(m_host.toEditorPlace(m_place.topLeft()), m_place.size()));
    m_place.setSize(m_edit->size()); // no smaller than its style lets it be
    // It ends where the canvas does, though its widget goes on over the desk.
    const QRect canvas = m_host.canvasRect();
    if (canvas.contains(m_edit->geometry())) {
        m_edit->clearMask();
    } else {
        m_edit->setMask(canvas.translated(-m_edit->pos()));
    }
}

void TextTool::startNew(QPointF mousePos)
{
    m_host.setInputEnabled(false);

    m_host.setCurrentState(CanvasState::TEXTING);

    const PenStyle style = m_host.penStyle();
    const qreal zoom = m_host.zoom();
    const size_t pageNum = m_host.pageLayout().pageAt(mousePos.y());
    m_pageNum = pageNum;
    // The text's top is half its size above the pen; its point size is in page units.
    QPointF pagePos = m_host.pageLayout().toPage(mousePos, pageNum) - QPointF(0.0, style.font.pointSizeF() / 2.0);

    QTransform myTrans;
    myTrans = myTrans.translate(pagePos.x(), pagePos.y());
    m_text.m_color = style.color;
    m_text.m_transform = myTrans;

    m_text.m_font = style.font;

    QFont font = editorFont(style.font);
    m_place = QRect(static_cast<int>(mousePos.x()), static_cast<int>(mousePos.y() - style.font.pointSizeF() * zoom / 2.0), 100, 100);
    placeEditor();
    qCDebug(lcUi) << "Text editor font" << font << "word spacing" << font.wordSpacing() << "letter spacing" << font.letterSpacing();
    m_edit->setFont(font);
    styleEditor(pageNum);
    m_edit->setPlainText((""));
    m_edit->setFocus();
    m_edit->show();
    QGuiApplication::inputMethod()->show(); // the on-screen keyboard, where there is one
}

QFont TextTool::editorFont(const QFont &font) const
{
    // As large as the text on the page at the current zoom: its point size is in page units.
    QFont zoomed = font;
    if (font.pointSizeF() > 0) {
        zoomed.setPointSizeF(font.pointSizeF() * m_host.zoom());
    }
    return QInkDoc::Text::fontForDpi(zoomed, m_canvas->logicalDpiY());
}

void TextTool::styleEditor(size_t pageNum)
{
    // Show the text as it will look on the page: in its own color on the page's background, so it
    // is legible whatever the desktop theme, with a border in the theme's highlight color to mark
    // the editor. Selected text swaps the two colors.
    const QColor text = m_text.m_color;
    const QColor background = m_host.editor().document().pages.at(pageNum).backgroundColor();
    const QColor border = m_canvas->palette().color(QPalette::Highlight);
    m_edit->setStyleSheet(QStringLiteral("QPlainTextEdit { border: 1px solid %1; border-radius: 10px; min-width: 20px; padding: 0px; "
                                         "color: %2; background-color: %3; selection-color: %3; selection-background-color: %2; }")
                              .arg(border.name(QColor::HexArgb), text.name(QColor::HexArgb), background.name(QColor::HexArgb)));
}

void TextTool::commitComposing()
{
    if (m_edit->hasFocus()) {
        QGuiApplication::inputMethod()->commit();
    }
    // What the input method has not given by itself is still in the editor, underlined.
    const QString composing = m_edit->textCursor().block().layout()->preeditAreaText();
    if (!composing.isEmpty()) {
        QInputMethodEvent commit;
        commit.setCommitString(composing);
        QCoreApplication::sendEvent(m_edit, &commit);
    }
}

void TextTool::finish()
{
    qCDebug(lcUi) << "Text editing stopped";

    commitComposing();
    m_text.m_text = QInkDoc::XmlText::cleaned(m_edit->toPlainText());

    QInkDoc::Editor &editor = m_host.editor();
    if (m_existing) {
        const Existing existing = *std::exchange(m_existing, std::nullopt);
        // Back where it was, under what was drawn over it.
        editor.document().pages.edit(m_pageNum).insertElement(existing.index, existing.text.clone());
        if (m_edit->toPlainText() != existing.inEditor) {
            editor.undoStack().beginMacro(QStringLiteral("Edit text"));
            editor.undoStack().push(new RemoveElementCommand(&editor, m_pageNum, existing.index));
            if (!isBlank(m_text.m_text)) {
                editor.undoStack().push(new AddElementCommand(&editor, m_pageNum, m_text.clone(), false, existing.index));
            }
            editor.undoStack().endMacro();
        }
        m_host.updateCanvas();
    } else if (!isBlank(m_text.m_text)) {
        editor.undoStack().push(new AddElementCommand(&editor, m_pageNum, m_text.clone()));
        m_host.updateCanvas();
    }

    m_edit->hide();
    QGuiApplication::inputMethod()->hide();
    m_host.setCurrentState(CanvasState::IDLE);
    m_host.setInputEnabled(true);
    m_host.editedTextChanged(); // in the document now, or nothing
}

void TextTool::putOpenTextOn(QInkDoc::Document &document) const
{
    const bool unchanged = m_existing && m_edit->toPlainText() == m_existing->inEditor;
    const QInkDoc::Text &text = unchanged ? m_existing->text : m_text;
    if (!m_edit->isVisible() || (!unchanged && isBlank(text.m_text)) || m_pageNum >= document.pages.size()) {
        return;
    }
    QInkDoc::Page &page = document.pages.edit(m_pageNum);
    page.insertElement(m_existing ? m_existing->index : page.elements().size(), text.clone());
}

bool TextTool::hasUnsavedText() const
{
    return m_edit->isVisible() && m_edit->document()->isModified();
}

bool TextTool::editorContains(QPointF canvasPos) const
{
    return m_edit->isVisible() && QRectF(m_place).contains(canvasPos);
}

void TextTool::startEditing(QPointF mousePos, size_t index)
{
    m_host.setInputEnabled(false);

    m_host.setCurrentState(CanvasState::TEXTING);

    const size_t pageNum = m_host.pageLayout().pageAt(mousePos.y());
    m_pageNum = pageNum;
    auto text = dynamic_cast<const QInkDoc::Text *>(m_host.editor().document().pages.at(pageNum).elements().at(index).get());
    if (!text) {
        qCDebug(lcUi) << "Element" << index << "on page" << pageNum << "is not text: not editing it";
        return;
    }
    m_text.m_font = text->m_font;
    m_text.m_text = text->m_text;
    m_text.m_color = text->m_color;
    m_text.m_transform = text->m_transform;
    m_existing = Existing{*text, index, QString()};
    m_host.editor().document().pages.edit(pageNum).removeElementAt(index);

    mousePos = m_host.pageLayout().toCanvas(QPointF(m_text.m_transform.m31(), m_text.m_transform.m32()), pageNum);

    m_place = QRect(static_cast<int>(mousePos.x()), static_cast<int>(mousePos.y()), 100, 100);
    placeEditor();
    m_edit->setFont(editorFont(m_text.m_font));
    styleEditor(pageNum);
    m_edit->setPlainText(m_text.m_text);
    m_existing->inEditor = m_edit->toPlainText();
    m_edit->setFocus();
    m_edit->show();
    QGuiApplication::inputMethod()->show(); // the on-screen keyboard, where there is one
}
