// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDialog>
#include <QMainWindow>
#include <QPointer>

#include "app/canvas/widget.h"
#include "app/panels/snippetstore.h"
#include "app/ui/documentsession.h"
#include "app/ui/panelcontroller.h"
#include "app/ui/statusdisplay.h"
#include "app/ui/windowactions.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"

class Autosave;
class DocumentTabs;
class TabMover;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    using SaveWait = DocumentSession::SaveWait;
    // How long a dragged selection rests on the Saved tab before it shows, in milliseconds.
    static constexpr int TabSwitchMilliseconds = PanelController::TabSwitchMilliseconds;

    // Shows the drawings kept in store in its side panel.
    explicit MainWindow(SnippetStore &store = SnippetStore::shared(), QWidget *parent = nullptr);
    ~MainWindow() override;

    // QInk's windows, shown or not.
    static QList<MainWindow *> all();

    // Of the document shown, one of those open in the window's tabs (DocumentTabs).
    Widget &canvas() const;
    DocumentSession &session() const;
    WindowActions &windowActions();
    DocumentTabs &tabs() const;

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
    // The window with the document of this file in one of its tabs, if one of this QInk's has it.
    static MainWindow *windowShowing(const QString &fileName);
    // Comes to the front with that tab.
    void showFile(const QString &fileName);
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
    MainWindow *newWindow();
    void cloneWindow();
    void newFile();
    void openFile();
    void importXournal();
    void closeTab();
    void nextTab();
    void previousTab();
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
    void updateHint();
    void updateRulerAction();
    void updateCopyFailure();
    // Another document is the one shown: the window follows it.
    void showDocument();

private:
    // widgets
    DocumentTabs *m_tabs = nullptr;
    QPointer<QDialog> m_helpDialog; // the manual, while it is open
    PanelController *m_panel = nullptr;
    WindowActions *m_actions = nullptr;
    bool m_askedToQuit = false; // asked already whether it may close, which it may

    // Connect a document's signals to what shows it in the window, which changes only while that
    // document is the one shown.
    void connectCanvas(Widget &canvas);
    void connectSession(DocumentSession &session);
    // As it goes to another window.
    void disconnectCanvas(Widget &canvas);

    void showPictureUnreadable(const QString &name);
    void showPictureMadeSmaller(QSize from, QSize to);

    StatusDisplay m_status;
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
