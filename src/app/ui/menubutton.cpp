// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/menubutton.h"
#include "app/ui/icons.h"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QToolButton>

#include <algorithm>

MenuButton::MenuButton(QMainWindow &window)
    : QToolBar(tr("Menu"), &window)
    , m_window(window)
    , m_menuBar(window.menuBar())
{
    setObjectName(QStringLiteral("menuToolBar"));
    setMovable(false);
    // Not among the toolbars that the menu of the toolbars shows and hides.
    toggleViewAction()->setVisible(false);

    // One widget with the room before the button in it: a toolbar with two would move the button,
    // its last, into its overflow in a narrow window.
    auto row = new QWidget(this);
    auto button = new QToolButton(row);
    button->setObjectName(QStringLiteral("menuButton"));
    button->setIcon(Icons::themed(QStringLiteral("application-menu")));
    button->setToolTip(tr("Menu"));
    button->setAccessibleName(tr("Menu"));
    button->setAutoRaise(true);
    button->setPopupMode(QToolButton::InstantPopup);
    button->setIconSize(iconSize());
    connect(this, &QToolBar::iconSizeChanged, button, &QToolButton::setIconSize);

    auto menu = new QMenu(button);
    menu->addActions(m_menuBar->actions());
    button->setMenu(menu);

    auto layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addStretch();
    layout->addWidget(button);
    addWidget(row);

    m_menuBar->installEventFilter(this);
    updateShown();
}

void MenuButton::goToTopRow()
{
    m_window.removeToolBar(this);
    const QList<QToolBar *> toolBars = m_window.findChildren<QToolBar *>(Qt::FindDirectChildrenOnly);
    const auto nextRow = std::find_if(toolBars.begin(), toolBars.end(), [this](QToolBar *toolBar) {
        return toolBar != this && m_window.toolBarArea(toolBar) == Qt::TopToolBarArea && m_window.toolBarBreak(toolBar);
    });
    if (nextRow == toolBars.end()) {
        m_window.addToolBar(Qt::TopToolBarArea, this); // at the end of the only row
    } else {
        // Qt has no call for the end of a row: first in the next one, then that row without the
        // others, then joined to the row above.
        m_window.insertToolBar(*nextRow, this);
        m_window.insertToolBarBreak(*nextRow);
        m_window.removeToolBarBreak(this);
    }
}

void MenuButton::setAllowed(bool allowed)
{
    m_allowed = allowed;
    updateShown();
}

bool MenuButton::eventFilter(QObject *watched, QEvent *event)
{
    // Sent when the menu bar itself is shown or hidden, not when its window is.
    if (watched == m_menuBar && (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent)) {
        updateShown();
    }
    return QToolBar::eventFilter(watched, event);
}

bool MenuButton::menuBarInWindow() const
{
    return !m_menuBar->isNativeMenuBar() && !m_menuBar->isHidden();
}

void MenuButton::updateShown()
{
    setVisible(m_allowed && !menuBarInWindow());
}
