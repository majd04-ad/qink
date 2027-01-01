// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/panelcontroller.h"
#include "app/canvas/widget.h"
#include "app/panels/dragpicture.h"
#include "app/panels/listgesture.h"
#include "app/panels/pagelist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/pagesettingsdialog.h"
#include "core/editing/commands.h"
#include "core/logging.h"

#include <QAction>
#include <QLineF>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QScrollArea>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>

#include <algorithm>
#include <initializer_list>

PanelController::PanelController(Widget &canvas, SnippetStore &store, QMainWindow &window)
    : QObject(&window)
    , m_canvas(&canvas)
    , m_store(store)
    , m_window(window)
{
    // The side panel: hidden until opened, on the left unless the user moved it.
    m_sidePanel = new SidePanel(&m_window);
    m_pageList = new PageList(m_canvas->editor());
    m_sidePanel->addTab(m_pageList, tr("Pages"));
    connect(m_pageList, &PageList::pageMenuRequested, this, &PanelController::showPageMenu);
    m_savedList = new SavedList(m_store);
    m_savedArea = m_sidePanel->addTab(m_savedList, tr("Saved"));
    connect(m_pageList, &PageList::pageClicked, this, [this](size_t pageNum) {
        m_canvas->scrollDocumentToPageNum(pageNum);
    });
    connect(m_pageList, &PageList::pageMoveRequested, this, [this](size_t from, size_t to) {
        m_canvas->movePage(from, to);
    });
    connect(m_savedList, &SavedList::itemMenuRequested, this, &PanelController::showSavedMenu);
    // Both lists draw thumbnails only while the canvas is not busy.
    for (PanelList *list : std::initializer_list<PanelList *>{m_pageList, m_savedList}) {
        list->setCanvasBusy([this] {
            return m_canvas->busy();
        });
    }
    m_dragPicture = new DragPicture(&m_window);
    connect(m_savedList, &SavedList::itemDragStarted, this, &PanelController::savedDragStarted);
    connect(m_savedList, &SavedList::itemDragMoved, this, [this](QPoint globalPos) {
        m_dragPicture->moveTo(m_window.mapFromGlobal(globalPos));
    });
    connect(m_savedList, &SavedList::itemDropped, this, &PanelController::savedDropped);
    connect(m_savedList, &SavedList::itemDragCancelled, m_dragPicture, &QWidget::hide);
    m_tabSwitchTimer.setSingleShot(true);
    m_tabSwitchTimer.setInterval(TabSwitchMilliseconds);
    connect(&m_tabSwitchTimer, &QTimer::timeout, this, [this] {
        m_sidePanel->tabs()->setCurrentWidget(m_savedArea);
    });
    m_window.addDockWidget(Qt::LeftDockWidgetArea, m_sidePanel);
}

void PanelController::setCanvas(Widget &canvas)
{
    endSelectionDrag();
    m_canvas = &canvas;
    m_pageList->setEditor(canvas.editor());
}

void PanelController::connectCanvas(Widget &canvas)
{
    canvas.setDropArea(m_savedArea->viewport());
    // The lists of the side panel draw what waited for the canvas.
    for (PanelList *list : std::initializer_list<PanelList *>{m_pageList, m_savedList}) {
        for (auto signal : {&Widget::settled, &Widget::stateChanged, &Widget::zoomSettled}) {
            connect(&canvas, signal, list, &PanelList::canvasSettled);
        }
    }
    connect(&canvas, &Widget::selectionDragMoved, this, &PanelController::selectionDragMoved);
    connect(&canvas, &Widget::selectionDragEnded, this, &PanelController::selectionDragEnded);
    connect(&canvas, &Widget::selectionDragCancelled, this, &PanelController::endSelectionDrag);
}

void PanelController::disconnectCanvas(Widget &canvas)
{
    canvas.setDropArea(nullptr);
    for (QObject *receiver : std::initializer_list<QObject *>{m_pageList, m_savedList, this}) {
        disconnect(&canvas, nullptr, receiver, nullptr);
    }
}

SidePanel &PanelController::sidePanel() const
{
    return *m_sidePanel;
}

void PanelController::showCurrentPage(size_t pageNum)
{
    m_pageList->setCurrentPage(pageNum);
}

void PanelController::showPageMenu(size_t pageNum, QPoint globalPos)
{
    const size_t pageCount = m_canvas->editor().document().pages.size();
    if (pageNum >= pageCount) {
        return;
    }
    auto *menu = new QMenu(&m_window);
    menu->setObjectName(QStringLiteral("pageMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // Each acts on the page when chosen, unless the page is gone by then, or another tab shown.
    const QPointer<Widget> menuCanvas = m_canvas;
    const auto add = [this, menu, menuCanvas, pageNum](const QString &text, auto act) {
        QAction *action = menu->addAction(text);
        connect(action, &QAction::triggered, this, [this, menuCanvas, pageNum, act] {
            if (menuCanvas == m_canvas && pageNum < m_canvas->editor().document().pages.size()) {
                act(pageNum);
            }
        });
        return action;
    };
    Widget *canvas = m_canvas;
    add(tr("Add Page Before"), [canvas](size_t page) {
        canvas->insertPageAt(page);
    });
    add(tr("Add Page After"), [canvas](size_t page) {
        canvas->insertPageAt(page + 1);
    });
    add(tr("Duplicate"), [canvas](size_t page) {
        canvas->duplicatePage(page);
    });
    add(tr("Delete"), [canvas](size_t page) {
        canvas->removePageAt(page);
    })->setEnabled(pageCount > 1);
    menu->addSeparator();
    add(tr("Copy Page"), [canvas](size_t page) {
        canvas->copyPage(page);
    });
    const bool canPaste = Widget::clipboardHasPage();
    add(tr("Paste Page Before"), [canvas](size_t page) {
        canvas->pastePage(page);
    })->setEnabled(canPaste);
    add(tr("Paste Page After"), [canvas](size_t page) {
        canvas->pastePage(page + 1);
    })->setEnabled(canPaste);
    menu->addSeparator();
    add(tr("Page Settings…"), [this](size_t page) {
        pageSettingsOf(page);
    });
    menu->popup(globalPos);
}

void PanelController::showSavedMenu(const QString &id, QPoint globalPos)
{
    if (!m_store.find(id)) {
        return;
    }
    auto *menu = new QMenu(&m_window);
    menu->setObjectName(QStringLiteral("savedMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // Each acts on the drawing when chosen, unless it is gone by then.
    connect(menu->addAction(tr("Copy")), &QAction::triggered, this, [this, id] {
        if (const Snippet *snippet = m_store.find(id)) {
            m_canvas->copyElements(snippet->elements);
        }
    });
    connect(menu->addAction(tr("Delete…")), &QAction::triggered, this, [this, id] {
        if (!m_store.find(id)) {
            return;
        }
        const auto answer = QMessageBox::question(&m_window, tr("Delete Saved Drawing"), tr("Delete this saved drawing? This cannot be undone."));
        if (answer == QMessageBox::Yes) {
            m_store.remove(id);
        }
    });
    menu->popup(globalPos);
}

void PanelController::savedDragStarted(const QString &id, QPoint globalPos)
{
    const Snippet *snippet = m_store.find(id);
    if (!snippet) {
        return;
    }
    // As large as it lands on the page, but no larger than the window.
    const QRectF box = SavedList::box(snippet->elements);
    qreal zoom = m_canvas->zoom();
    if (!box.isEmpty()) {
        zoom = std::min({zoom, m_window.width() / box.width(), m_window.height() / box.height()});
    }
    m_dragPicture->showAt(SavedList::picture(snippet->elements, zoom, m_window.devicePixelRatioF()), m_window.mapFromGlobal(globalPos));
}

void PanelController::savedDropped(const QString &id, QPoint globalPos)
{
    m_dragPicture->hide();
    const Snippet *snippet = m_store.find(id);
    QWidget *view = m_canvas->scrollArea()->viewport();
    if (snippet && view->rect().contains(view->mapFromGlobal(globalPos))) {
        m_canvas->pasteSelectionAt(snippet->elements, m_canvas->fromGlobal(QPointF(globalPos)));
    }
}

void PanelController::selectionDragMoved(QPoint globalPos, QRect seen)
{
    // The picture stays where the selection is seen, its middle where the visible part's is.
    const QRect inWindow = seen & QRect(m_window.mapToGlobal(QPoint()), m_window.size());
    const QPoint pictureAt = m_window.mapFromGlobal(inWindow.isEmpty() ? globalPos : inWindow.center());
    if (!m_selectionDragged) {
        m_selectionDragged = true;
        const QInkDoc::Selection &selection = m_canvas->editor().selection();
        const QRectF box = SavedList::box(selection);
        qreal zoom = m_canvas->zoom();
        if (!box.isEmpty()) {
            zoom = std::min({zoom, m_window.width() / box.width(), m_window.height() / box.height()});
        }
        m_dragPicture->showAt(SavedList::picture(selection, zoom, m_window.devicePixelRatioF()), pictureAt);
    } else {
        m_dragPicture->moveTo(pictureAt);
    }
    // Resting on the Saved tab shows it.
    QTabBar *tabBar = m_sidePanel->tabs()->tabBar();
    const int savedTab = m_sidePanel->tabs()->indexOf(m_savedArea);
    const bool overSavedTab = m_sidePanel->isVisible() && tabBar->tabAt(tabBar->mapFromGlobal(globalPos)) == savedTab && tabBar->currentIndex() != savedTab;
    // A rest: the time starts again when the pen moves on.
    if (!overSavedTab) {
        m_tabSwitchTimer.stop();
    } else if (!m_tabSwitchTimer.isActive() || QLineF(m_restPos, globalPos).length() > ListGesture::SlopDistance) {
        m_restPos = globalPos;
        m_tabSwitchTimer.start();
    }
}

void PanelController::selectionDragEnded(QPoint globalPos, QRect seen)
{
    endSelectionDrag();
    // Let go with the pen or the selection over the Saved list (as when it left the page), or the
    // pen over the Saved tab's name.
    QWidget *listView = m_savedArea->viewport();
    QTabBar *tabBar = m_sidePanel->tabs()->tabBar();
    const QRect listOnScreen(listView->mapToGlobal(QPoint()), listView->size());
    const bool overList = m_savedList->isVisible() && (listOnScreen.contains(globalPos) || listOnScreen.intersects(seen));
    const bool overTab = m_sidePanel->isVisible() && tabBar->tabAt(tabBar->mapFromGlobal(globalPos)) == m_sidePanel->tabs()->indexOf(m_savedArea);
    if (overList || overTab) {
        keepSelection();
    }
}

void PanelController::endSelectionDrag()
{
    m_selectionDragged = false;
    m_tabSwitchTimer.stop();
    m_dragPicture->hide();
}

bool PanelController::keepSelection()
{
    if (!m_store.add(m_canvas->editor().selection())) {
        m_window.statusBar()->showMessage(tr("Could not save the drawing"), StatusMessageMilliseconds);
        return false;
    }
    return true;
}

void PanelController::saveToSidePanel()
{
    if (m_canvas->currentState() != Widget::State::SELECTED || !keepSelection()) {
        return;
    }
    m_sidePanel->show();
    m_sidePanel->raise();
    m_sidePanel->tabs()->setCurrentWidget(m_savedArea);
}

void PanelController::pageSettingsOf(size_t pageNum)
{
    // Another tab may be shown while the dialog is open.
    const QPointer<Widget> canvas = m_canvas;
    canvas->finishEditing();
    qreal width = canvas->editor().document().pages[pageNum].width();
    qreal height = canvas->editor().document().pages[pageNum].height();
    const QInkDoc::Page &page = canvas->editor().document().pages[pageNum];
    PageSettingsDialog pageDialog(QSizeF(width, height), page.backgroundColor(), page.background(), &m_window);
    pageDialog.setPdfPage(page.hasPdf());
    pageDialog.setWindowModality(Qt::WindowModal);
    if (pageDialog.exec() == QDialog::Accepted && canvas) {
        if (pageDialog.currentPageSize.isValid()) {
            qCDebug(lcUi) << "Page settings accepted: size" << pageDialog.currentPageSize << "background" << pageDialog.backgroundColor << "paper"
                          << pageDialog.background().styleName() << pageDialog.background().configString() << "all pages" << pageDialog.applyToAllPages();
            QInkDoc::Editor &editor = canvas->editor();
            const auto changes = [&](size_t i) {
                const QInkDoc::Page &other = editor.document().pages[i];
                return (pageDialog.applyToAllPages() || i == pageNum) && !other.hasPdf() // which keeps the PDF's
                    && !(QSizeF(other.width(), other.height()) == pageDialog.currentPageSize && other.backgroundColor() == pageDialog.backgroundColor
                         && other.background() == pageDialog.background());
            };
            // All pages change in one undo step; none if OK changes nothing.
            QList<size_t> changed;
            for (size_t i = 0; i < editor.document().pages.size(); ++i) {
                if (changes(i)) {
                    changed.append(i);
                }
            }
            if (!changed.isEmpty()) {
                editor.undoStack().beginMacro(tr("Page Settings"));
                for (const size_t i : changed) {
                    editor.undoStack().push(
                        new ChangePageSettingsCommand(&editor, i, pageDialog.currentPageSize, pageDialog.backgroundColor, pageDialog.background()));
                }
                editor.undoStack().endMacro();
            }
        }
    }
}
