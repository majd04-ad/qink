// SPDX-FileCopyrightText: 2027 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TABMOVER_H
#define TABMOVER_H

#include <QAction>
#include <QMenu>
#include <QObject>
#include <QPointer>

#include <functional>

class DocumentTabs;
class MainWindow;
class QDrag;
class QDropEvent;
class QTabBar;
class Widget;

// Moves the tabs of a window to other windows of this QInk: a tab pulled off its bar is dragged as
// between programs, since Wayland tells no program where its windows are, and dropped anywhere on
// another window goes there; dropped on none, it gets a window of its own. Its menu, and the File
// menu for the document shown, do the same without dragging (ADR 0064). What moving a document
// takes is DocumentTabs::moveTab()'s.
class TabMover : public QObject
{
    Q_OBJECT

public:
    TabMover(DocumentTabs &tabs, MainWindow &window);

    // For the File menu: of the document shown.
    QAction *newWindowAction();
    QMenu *windowsMenu();

    // What runs a drag until it is dropped; QDrag::exec() unless tests set another.
    void setDragRunner(std::function<Qt::DropAction(QDrag &drag)> run);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool barEvent(QEvent *event);
    bool windowEvent(QEvent *event);
    // Drags the tab shown, which is the one pressed, off the bar.
    void drag(QPoint pos);
    // The index a tab dropped here gets.
    int indexAt(const QDropEvent &event) const;
    void showTabMenu(int index, QPoint globalPos);
    void fillWindowsMenu(QMenu &menu, Widget *canvas);
    void moveToNewWindow(Widget *canvas);
    void moveTo(MainWindow &target, Widget *canvas, int index);

    DocumentTabs &m_tabs;
    MainWindow &m_window;
    QTabBar &m_bar;
    QAction m_newWindowAct;
    QMenu m_windowsMenu;
    std::function<Qt::DropAction(QDrag &drag)> m_runDrag;
    bool m_tabPressed = false; // the left button, on a tab
    // Where the tab dragged from here was dropped; moved once the drag is over.
    QPointer<MainWindow> m_dropWindow;
    int m_dropIndex = 0;
};

#endif // TABMOVER_H
