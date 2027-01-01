// SPDX-FileCopyrightText: 2027 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/tabmover.h"

#include "app/canvas/widget.h"
#include "app/ui/documenttabs.h"
#include "app/ui/mainwindow.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QTabBar>

#include <algorithm>

namespace
{

const QString TabFormat = QStringLiteral("application/x-qink-tab");

// The one whose tab is dragged, unless its window went meanwhile: one drag at a time. A tab of another QInk has the format, but none
// here, and is not taken.
QPointer<TabMover> &dragging()
{
    static QPointer<TabMover> mover;
    return mover;
}

}

TabMover::TabMover(DocumentTabs &tabs, MainWindow &window)
    : QObject(&window)
    , m_tabs(tabs)
    , m_window(window)
    , m_bar(tabs.bar())
    , m_newWindowAct(tr("Move Tab to New Window"))
    , m_windowsMenu(tr("Move Tab to Window"))
    , m_runDrag([](QDrag &drag) {
        return drag.exec(Qt::MoveAction);
    })
{
    m_newWindowAct.setStatusTip(tr("Show this document in a window of its own"));
    m_windowsMenu.menuAction()->setStatusTip(tr("Show this document in another window of QInk"));
    connect(&m_newWindowAct, &QAction::triggered, this, [this] {
        moveToNewWindow(&m_tabs.canvas());
    });
    connect(&m_windowsMenu, &QMenu::aboutToShow, this, [this] {
        fillWindowsMenu(m_windowsMenu, &m_tabs.canvas());
    });
    const auto update = [this](int count) {
        m_newWindowAct.setEnabled(count > 1); // the only one has a window of its own
    };
    connect(&m_tabs, &DocumentTabs::countChanged, this, update);
    update(m_tabs.count());
    m_bar.installEventFilter(this);
    m_window.setAcceptDrops(true);
    m_window.installEventFilter(this);
}

QAction *TabMover::newWindowAction()
{
    return &m_newWindowAct;
}

QMenu *TabMover::windowsMenu()
{
    return &m_windowsMenu;
}

void TabMover::setDragRunner(std::function<Qt::DropAction(QDrag &drag)> run)
{
    m_runDrag = std::move(run);
}

bool TabMover::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == &m_bar) {
        return barEvent(event);
    }
    return watched == &m_window && windowEvent(event);
}

bool TabMover::barEvent(QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        m_tabPressed = mouse->button() == Qt::LeftButton && m_bar.tabAt(mouse->position().toPoint()) >= 0;
        return false;
    }
    case QEvent::MouseButtonRelease:
        m_tabPressed = false;
        return false;
    case QEvent::MouseMove: {
        // Along the bar the tab moves in it, and a little beside it still.
        const QPoint pos = static_cast<QMouseEvent *>(event)->position().toPoint();
        const int beside = 2 * QApplication::startDragDistance();
        if (!m_tabPressed || m_bar.rect().adjusted(-beside, -beside, beside, beside).contains(pos)) {
            return false;
        }
        m_tabPressed = false;
        drag(pos);
        return true;
    }
    case QEvent::ContextMenu: {
        const auto *menu = static_cast<QContextMenuEvent *>(event);
        const int index = m_bar.tabAt(menu->pos());
        if (index >= 0) {
            showTabMenu(index, menu->globalPos());
        }
        return index >= 0;
    }
    default:
        return false;
    }
}

void TabMover::drag(QPoint pos)
{
    // The bar lets go of the tab: it hears of no release while a drag runs.
    QMouseEvent release(QEvent::MouseButtonRelease, pos, m_bar.mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&m_bar, &release);
    if (m_tabs.count() < 2 || m_tabs.reading() || dragging()) {
        return;
    }
    const QPointer<Widget> canvas = &m_tabs.canvas();
    const QRect tab = m_bar.tabRect(m_tabs.currentIndex());
    auto *drag = new QDrag(&m_bar); // which Qt deletes
    auto *data = new QMimeData;
    data->setData(TabFormat, QByteArray());
    drag->setMimeData(data);
    drag->setPixmap(m_bar.grab(tab));
    drag->setHotSpot(QPoint(tab.width() / 2, tab.height() / 2));
    m_dropWindow.clear();
    const QPointer<TabMover> here = this;
    dragging() = this;
    const auto run = m_runDrag; // this may go while it runs
    const Qt::DropAction action = run(*drag);
    dragging() = nullptr;
    // Meanwhile the window or the document may have been closed.
    if (!here || !canvas || m_tabs.indexOf(canvas) < 0) {
        return;
    }
    if (m_dropWindow) {
        moveTo(*m_dropWindow, canvas, m_dropIndex);
    } else if (action == Qt::IgnoreAction) {
        moveToNewWindow(canvas);
    }
}

bool TabMover::windowEvent(QEvent *event)
{
    if (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove && event->type() != QEvent::Drop) {
        return false;
    }
    auto *drop = static_cast<QDropEvent *>(event);
    if (!dragging() || !drop->mimeData()->hasFormat(TabFormat) || m_tabs.reading()) {
        return false;
    }
    drop->setDropAction(Qt::MoveAction);
    drop->accept();
    if (event->type() == QEvent::Drop) {
        dragging()->m_dropWindow = &m_window;
        dragging()->m_dropIndex = indexAt(*drop);
    }
    return true;
}

int TabMover::indexAt(const QDropEvent &event) const
{
    const QPoint pos = m_bar.mapFrom(&m_window, event.position().toPoint());
    if (!m_bar.isVisible() || !m_bar.rect().contains(pos)) {
        // On its own window, but not its bar, a tab stays where it was.
        return dragging() == this ? m_tabs.currentIndex() : m_tabs.currentIndex() + 1;
    }
    const int index = m_bar.tabAt(pos);
    if (index < 0) {
        return m_tabs.count();
    }
    const bool rightHalf = pos.x() > m_bar.tabRect(index).center().x();
    return dragging() != this && rightHalf != m_bar.isRightToLeft() ? index + 1 : index;
}

void TabMover::showTabMenu(int index, QPoint globalPos)
{
    const QPointer<Widget> canvas = m_tabs.canvases().at(static_cast<size_t>(index));
    auto *menu = new QMenu(&m_window);
    menu->setObjectName(QStringLiteral("tabMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction *newWindow = menu->addAction(m_newWindowAct.text());
    newWindow->setEnabled(m_newWindowAct.isEnabled());
    connect(newWindow, &QAction::triggered, this, [this, canvas] {
        moveToNewWindow(canvas);
    });
    QMenu *windows = menu->addMenu(m_windowsMenu.title());
    fillWindowsMenu(*windows, canvas);
    menu->addSeparator();
    connect(menu->addAction(tr("Close Tab")), &QAction::triggered, this, [this, canvas] {
        if (const int closed = m_tabs.indexOf(canvas); closed >= 0) {
            m_tabs.closeTab(closed);
        }
    });
    menu->popup(globalPos);
}

void TabMover::fillWindowsMenu(QMenu &menu, Widget *canvas)
{
    menu.clear();
    QList<MainWindow *> windows = MainWindow::all();
    windows.removeIf([this](const MainWindow *window) {
        return window == &m_window || !window->isVisible();
    });
    // Qt gives them in no order.
    std::sort(windows.begin(), windows.end(), [](const MainWindow *a, const MainWindow *b) {
        return QString::localeAwareCompare(a->tabs().shownName(), b->tabs().shownName()) < 0;
    });
    for (MainWindow *window : std::as_const(windows)) {
        const int others = window->tabs().count() - 1;
        const QString name = window->tabs().shownName();
        connect(menu.addAction(others > 0 ? tr("%1 (and %2 more)").arg(name).arg(others) : name),
                &QAction::triggered,
                this,
                [this, target = QPointer<MainWindow>(window), moved = QPointer<Widget>(canvas)] {
                    if (target && target->isVisible()) {
                        moveTo(*target, moved, target->tabs().currentIndex() + 1);
                    }
                });
    }
    if (windows.isEmpty()) {
        menu.addAction(tr("No Other Window"))->setEnabled(false);
    }
}

void TabMover::moveToNewWindow(Widget *canvas)
{
    if (m_tabs.count() > 1 && m_tabs.indexOf(canvas) >= 0 && !m_tabs.reading()) {
        moveTo(*m_window.newWindow(), canvas, 0);
    }
}

void TabMover::moveTo(MainWindow &target, Widget *canvas, int index)
{
    const int from = m_tabs.indexOf(canvas);
    if (from >= 0 && m_tabs.moveTab(from, target.tabs(), index)) {
        target.bringToFront();
    }
}
