// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PANELCONTROLLER_H
#define PANELCONTROLLER_H

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QTimer>

class DragPicture;
class PageList;
class QMainWindow;
class QScrollArea;
class SavedList;
class SidePanel;
class SnippetStore;
class Widget;

// The side panel of a window, with the canvas and the saved drawings it works on: the Pages and Saved
// tabs and their menus, a saved drawing dragged onto the page, a selection dragged out of the view
// and kept, and Page Settings, which the menu of a page opens too.
class PanelController : public QObject
{
    Q_OBJECT

public:
    // How long a dragged selection rests on the Saved tab before it shows, in milliseconds.
    static constexpr int TabSwitchMilliseconds = 500;
    // How long a message such as a failure to keep a drawing shows in the status bar.
    static constexpr int StatusMessageMilliseconds = 5000;

    // Adds the panel to window, which owns this and it. It shows the drawings kept in store.
    PanelController(Widget &canvas, SnippetStore &store, QMainWindow &window);

    // Connects a canvas's signals to the panel, once for each canvas of the window. Apart from the
    // constructor, so that the window can connect its own first: they are told in that order.
    void connectCanvas(Widget &canvas);
    // As it goes to another window.
    void disconnectCanvas(Widget &canvas);
    // The panel is for this canvas from now on, as the window shows it. The one before may go after
    // this.
    void setCanvas(Widget &canvas);

    SidePanel &sidePanel() const;
    void showCurrentPage(size_t pageNum);
    // Page Settings for that page.
    void pageSettingsOf(size_t pageNum);
    // Keeps the selection shown, if any, and opens the panel at it.
    void saveToSidePanel();

private:
    // The menu of a page in the side panel, at a position on the screen.
    void showPageMenu(size_t pageNum, QPoint globalPos);
    void showSavedMenu(const QString &id, QPoint globalPos);
    // A saved drawing dragged from the Saved tab: its picture follows; let go over the view, it is
    // pasted there.
    void savedDragStarted(const QString &id, QPoint globalPos);
    void savedDropped(const QString &id, QPoint globalPos);
    // The selection dragged out of the view: its picture follows; resting on the Saved tab shows
    // it; let go over the Saved list, it is kept.
    void selectionDragMoved(QPoint globalPos, QRect seen);
    void selectionDragEnded(QPoint globalPos, QRect seen);
    void endSelectionDrag();
    // Keeps the selection shown in the Saved tab; false, saying so, when it could not be written.
    bool keepSelection();

    Widget *m_canvas; // the one shown
    SnippetStore &m_store;
    QMainWindow &m_window;

    SidePanel *m_sidePanel;
    PageList *m_pageList;
    SavedList *m_savedList;
    QScrollArea *m_savedArea; // the Saved tab
    DragPicture *m_dragPicture;
    bool m_selectionDragged = false;
    QTimer m_tabSwitchTimer; // runs while a dragged selection rests on the Saved tab
    QPoint m_restPos; // where it rests, on the screen
};

#endif // PANELCONTROLLER_H
