// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WINDOWACTIONS_H
#define WINDOWACTIONS_H

#include "app/canvas/widget.h"

#include <QList>
#include <QObject>
#include <QUndoGroup>

#include <array>
#include <utility>
#include <vector>

class MainWindow;
class MenuButton;
class QAction;
class QMenu;
class QToolBar;
class QToolButton;
class SidePanel;

// The actions of a window, its menus and its toolbars: makes them, and shows in them what the canvas
// and the window are set to. What an action does is the canvas's, the session's or the window's to
// do; the canvas is asked for when the action is chosen. Undo and Redo show what
// the undo stack of the canvas shown has to undo.
class WindowActions : public QObject
{
    Q_OBJECT

public:
    // Adds them to window, which owns this and them. The window's canvas takes the choices kept in
    // the settings: pressure, fill and pen buttons.
    WindowActions(MainWindow &window, SidePanel &sidePanel);

    // The actions the quick menu has buttons for, which show their icons.
    QAction *toolAction(Widget::Tool tool) const;
    struct QuickMenuActions {
        QAction *undo;
        QAction *redo;
        QAction *cut;
        QAction *copy;
        QAction *paste;
        QAction *deleteSelection;
        QAction *snapToGrid;
        QAction *fullscreen;
        QAction *pressure;
    };
    QuickMenuActions quickMenuActions() const;

    // Those View > show Toolbar shows and hides, all at once; it is checked while any shows.
    std::array<QToolBar *, 4> toolBars() const;
    void updateToolbarAction();
    // Once the window has the layout the user left: the button of the menus goes to its place.
    void toolBarsRestored();

    // Next Tab and Previous Tab are there with more than one; with one their keys are free for the
    // side panel's own tabs.
    void updateTabActions(int tabs);
    // Puts those that move the tab to another window (TabMover) after Close Tab.
    void addTabMoves(QAction *toNewWindow, QAction *toWindow);
    // The window shows another canvas: Undo and Redo are for it.
    void canvasShown();

    // The buttons of several tools show the one chosen last.
    void toolChosen(Widget::Tool tool);

    // Show what the canvas has: the tool in use, the pen, what can be done with the selection and the
    // clipboard, and with the pages.
    void updateToolActions();
    void updatePenActions();
    void updateEditActions();
    void updatePageRemoveAction();
    void updatePageDownAction();
    // Whether the window is full-screen, has its status bar, snaps to the grid and shows the ruler.
    void updateViewActions();
    void showFullscreen(bool fullscreen);
    void showRulerShown(bool shown);

    void snapToGrid();

    // Use a choice that is every window's for this one's canvas, and show it.
    void applyPenCursor(Widget::Cursor cursor);
    void applyPressure(bool enabled);
    void applyShapeFill(int fill);
    void applyButtonAction(PenButtons::Button button, const PenButtons::Action &action);

signals:
    // Pressure or fill, which the status bar tells with the tool.
    void toolDetailsChanged();

private:
    // Made in this order, which is the window's order of its actions.
    void createFileActions();
    void createEditActions();
    void createZoomActions();
    void createPageActions();
    void createToolActions();
    void createStrokeActions();
    void createPenButtonActions();
    void createPenActions();
    void createViewActions(SidePanel &sidePanel);
    void createColorActions();
    void createRotateAction();
    void createHelpActions();

    void createMenus();
    void createToolsMenu();
    void createToolBars();
    void createToolsToolBar(QSize iconSize);

    bool anyToolBarShown() const;
    void toggleToolBars();
    void toggleStatusBar();

    // The canvas the actions are for, asked for each time.
    Widget &canvas() const;

    MainWindow &m_window;

    QAction *m_newWindowAct;
    QAction *m_cloneWindowAct;
    QAction *m_closeTabAct;
    QAction *m_closeWindowAct;
    QAction *m_newFileAct;
    QAction *m_openFileAct;
    QAction *m_saveFileAct;
    QAction *m_saveFileAsAct;
    QAction *m_exportPDFAct;
    QAction *m_exitAct;

    QAction *m_importXournalAct;
    QAction *m_insertPdfAct;
    QAction *m_exportXournalppAct;

    QUndoGroup m_undoGroup; // of the canvases shown so far
    QAction *m_undoAct;
    QAction *m_redoAct;

    QAction *m_saveToPanelAct;
    QAction *m_selectAllAct;
    QAction *m_copyAct;
    QAction *m_pasteAct;
    QAction *m_pasteImageAct;
    QAction *m_pasteTextAct;
    QAction *m_cutAct;
    QAction *m_deleteAct;
    QAction *m_toTheBackAct;

    QAction *m_zoomInAct;
    QAction *m_zoomOutAct;
    QAction *m_zoomFitWidthAct;
    QAction *m_zoomFitHeightAct;
    QAction *m_realSizeAct;
    QAction *m_calibrateRealSizeAct;

    QAction *m_pageFirstAct;
    QAction *m_pageLastAct;
    QAction *m_pageUpAct;
    QAction *m_pageDownAct;

    QAction *m_pageAddAct;
    QAction *m_pageAddEndAct;
    QAction *m_pageAddBeginningAct;
    QAction *m_pageAddBeforeAct;
    QAction *m_pageAddAfterAct;

    QAction *m_pageRemoveAct;

    QAction *m_pageSettingsAct;

    QAction *m_fontAct;

    QAction *m_rotateAct;

    QAction *m_toolbarAct;
    QAction *m_statusbarAct;
    QAction *m_nextTabAct;
    QAction *m_previousTabAct;
    QAction *m_fullscreenAct;
    QAction *m_maximizeAct;

    // grid actions
    QAction *m_snapToGridAct;
    QAction *m_rulerAct;
    QAction *m_sidePanelAct; // the side panel's own toggle action

    // Actions that each choose a value of a setting, such as a colour. The one of the current
    // value is checked.
    template<typename T>
    using Choices = std::vector<std::pair<T, QAction *>>;
    Choices<Widget::Tool> m_toolActions;
    Choices<QColor> m_colorActions;
    Choices<qreal> m_widthActions;
    QAction *m_pressureAct;
    QList<QAction *> m_fillActions; // no, light and solid fill
    Choices<QVector<qreal>> m_patternActions;
    Choices<Widget::Cursor> m_cursorActions;
    // For each pen button, in the order of PenButtons::Button: a tool to lend, or another action.
    std::array<Choices<PenButtons::Action>, 4> m_penButtonActions;

    QAction *m_helpAct;
    QAction *m_aboutAct;
    QAction *m_aboutQtAct;

    QToolBar *m_fileToolBar;
    QToolBar *m_editToolBar;
    QToolBar *m_viewToolBar;
    QToolBar *m_toolsToolBar;
    MenuButton *m_menuButton;

    QToolButton *m_patternToolButton;
    QToolButton *m_eraserToolButton;
    // The eraser button shows the eraser in use, or else the one chosen last.
    QAction *m_chosenEraserAct = nullptr;
    // The line pattern the pattern button shows: the one chosen last.
    QAction *m_chosenPatternAct = nullptr;
    QToolButton *m_selectToolButton;
    // The Shapes button shows the shape chosen last, which Last Shape (2) chooses again.
    QToolButton *m_shapeToolButton;
    QAction *m_lastShapeAct;
    Widget::Tool m_chosenShape = Widget::Tool::LINE;
    QToolButton *m_pageAddToolButton;

    QMenu *m_fileMenu;
    QMenu *m_editMenu;
    QMenu *m_pageMenu;
    QMenu *m_pageAddMenu;
    QMenu *m_toolsMenu;
    QMenu *m_penWidthMenu;
    QMenu *m_patternMenu;
    QMenu *m_viewMenu;
    QMenu *m_helpMenu;
    QMenu *m_penIconMenu;
    QMenu *m_penButtonsMenu;
};

#endif // WINDOWACTIONS_H
