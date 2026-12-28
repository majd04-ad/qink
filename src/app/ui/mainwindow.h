// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDialog>
#include <QLabel>
#include <QMainWindow>
#include <QPointer>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>

#include "app/canvas/widget.h"
#include "app/panels/dragpicture.h"
#include "app/panels/pagelist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/documentsession.h"
#include "app/ui/statuslabel.h"
#include "app/ui/windowactions.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"

class Autosave;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    using SaveWait = DocumentSession::SaveWait;
    // How long a dragged selection rests on the Saved tab before it shows, in milliseconds.
    static constexpr int TabSwitchMilliseconds = 500;
    // How long a message such as a failure to keep a drawing shows in the status bar.
    static constexpr int StatusMessageMilliseconds = 5000;

    // Shows the drawings kept in store in its side panel.
    explicit MainWindow(SnippetStore &store = SnippetStore::shared(), QWidget *parent = nullptr);
    ~MainWindow() override;

    // QInk's windows, shown or not.
    static QList<MainWindow *> all();

    Widget &canvas() const;
    // The file work of the document on the canvas.
    DocumentSession &session();
    WindowActions &windowActions();

    // What keeps a copy of the window's unsaved work.
    Autosave &autosave();

    void setTitle();
    // Open, insert and restore into the window's document, as its session does.
    bool loadFile(const QString &fileName);
    bool insertPdf(const QString &fileName);
    bool restore(const QInkDoc::Recovery::Leftover &leftover);
    bool wasCancelled() const;
    void setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt);
    static QString xoppLossMessage(const QInkDoc::XoppLosses &losses);
    // Opens a file the system asks QInk to open (macOS), in a window of its own, and says so if it
    // cannot; while a window reads a file, it waits for that to end.
    static void openFromSystem(const QString &fileName);
    // Opens the files QInk is started with: one in first, while it shows a new, empty document, the
    // others in windows of their own. Those that cannot be opened are told, each by its name.
    static void openFiles(MainWindow *first, const QStringList &fileNames);
    // The window showing the document of this file, if one of this QInk's does.
    static MainWindow *windowShowing(const QString &fileName);
    void bringToFront();
    // Offers the leftovers at the start of QInk, after deleting what was discarded a week ago: the
    // first restored goes into first if it shows a new, empty document, the others into windows of
    // their own.
    static void offerRecovery(MainWindow *first);

    Widget::Tool currentTool();
    QColor currentColor();
    // Also used by the quick menu.
    void setTool(Widget::Tool tool);
    void setPenColor(const QColor &color);

    // The actions the quick menu has buttons for, which show their icons.
    QAction *toolAction(Widget::Tool tool) const;
    using QuickMenuActions = WindowActions::QuickMenuActions;
    QuickMenuActions quickMenuActions() const;

    bool snappingToGrid();

    // Quitting asks every window whether it may close, as closing it does, before any closes: true if
    // this one may, and its close() then does not ask again. stayOpen() takes the answer back.
    bool askToQuit();
    void stayOpen();

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    // The view's resizes: another page can come to its middle without a scroll.
    bool eventFilter(QObject *watched, QEvent *event) override;

public slots:
    // Shows the window's document, canvas and settings anew, as for a new window or document.
    // Changes of the canvas update only what shows them.
    void updateGUI();

    // Also triggered by the quick menu.
    void undo();
    void redo();
    void copy();
    void cut();
    void paste();
    void deleteSlot();
    void letGoSelection();
    void quickmenuClose();
    void fullscreen();
    void snapToGrid();

    // Save the window's document, as its session does.
    bool saveFile(SaveWait wait = SaveWait::No);
    bool saveFileAs(SaveWait wait = SaveWait::No);
    bool saveAs(const QString &fileName, SaveWait wait = SaveWait::No);
    void waitForSaves();
    // Export it, likewise.
    QString exportFileName() const;
    bool exportPdfTo(const QString &fileName);
    bool exportXournalppTo(const QString &fileName);

    // What else its actions do (WindowActions).
    void newWindow();
    void cloneWindow();
    void newFile();
    void openFile();
    void exit();
    void rotate();
    void saveToSidePanel();
    // Zooms to the paper's real size on the window's screen.
    void zoomRealSize();
    // Opens the dialog that calibrates real size for the window's screen.
    void calibrateRealSize();
    void pageSettings();
    void font();
    void maximize();
    void help();
    void about();

private slots:
    // Shows the zoom by the real size of the screen the window is now on, and follows that
    // screen's pixels per inch.
    void followScreen(QScreen *screen);
    // Works out the real size again (m_realSizeZoom) and shows the zoom by it.
    void updateRealSize();

    void modified();
    void quickmenu(QPointF pos);

    // Page Settings for that page.
    void pageSettingsOf(size_t pageNum);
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

    void updatePageActions();

    void saveMyState();
    void loadMyState();

    void saveMyGeometry();
    void loadMyGeometry();

    void verticalScrolling();
    void updatePageStatus();
    void updateToolActions();
    void updatePenActions();
    void updateEditActions();

private:
    // widgets
    Widget *m_mainWidget;
    QPointer<QDialog> m_helpDialog; // the manual, while it is open
    QAbstractScrollArea *m_scrollArea;
    SidePanel *m_sidePanel;
    PageList *m_pageList;
    SnippetStore &m_store;
    SavedList *m_savedList;
    QScrollArea *m_savedArea; // the Saved tab
    DragPicture *m_dragPicture;
    bool m_selectionDragged = false;
    QTimer m_tabSwitchTimer; // runs while a dragged selection rests on the Saved tab
    QPoint m_restPos; // where it rests, on the screen

    DocumentSession *m_session = nullptr;
    WindowActions *m_actions = nullptr;
    bool m_askedToQuit = false; // asked already whether it may close, which it may

    // Connects the canvas's signals to what shows it in the window. The session, the list of pages
    // and the undo and redo actions follow the canvas they are made for by themselves.
    void connectCanvas();

    void showPictureUnreadable(const QString &name);
    void showPictureMadeSmaller(QSize from, QSize to);

    // The status bar, left to right: the canvas's hint; the tool, its colour and what changes how
    // it draws; the page in view, its paper and the zoom; and whether the document is saved, before
    // which a sign shows while its recovery copy fails.
    QLabel m_statusStatus;
    StatusLabel m_toolStatus;
    QLabel m_colorStatus;
    QColor m_colorShown; // in m_colorStatus: made again only when it changes
    StatusLabel m_toolDetailStatus;
    StatusLabel m_pageStatus{StatusLabel::Width::Widest};
    QLabel m_copyStatus;
    StatusLabel m_savedStatus;
    void updateToolStatus();
    // In the status bar and by the title's mark.
    void updateSavedStatus();

    // The window's screen telling of new pixels per inch (a new resolution or scale).
    QMetaObject::Connection m_screenDensity;
    // The zoom of real size on the window's screen, worked out again only when the screen, its
    // pixels per inch or its calibration change: not from the settings file at each scroll step.
    qreal m_realSizeZoom = 1.0;
    // Whether the window has been shown: only a new window fits the page's width.
    bool m_shownBefore = false;
};

#endif // MAINWINDOW_H
