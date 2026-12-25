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

#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "app/canvas/widget.h"
#include "app/panels/dragpicture.h"
#include "app/panels/pagelist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/backgroundopen.h"
#include "app/ui/passwordprompt.h"
#include "app/ui/statuslabel.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"

class Autosave;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // Whether a save returns once the file is written, or at once, the file written on the
    // window's writer thread (ADR 0033).
    enum class SaveWait {
        No,
        Yes
    };
    // How long a dragged selection rests on the Saved tab before it shows, in milliseconds.
    static constexpr int TabSwitchMilliseconds = 500;
    // How long a message such as a failure to keep a drawing shows in the status bar.
    static constexpr int StatusMessageMilliseconds = 5000;

    // Shows the drawings kept in store in its side panel.
    explicit MainWindow(SnippetStore &store = SnippetStore::shared(), QWidget *parent = nullptr);
    ~MainWindow() override;

    // What keeps a copy of the window's unsaved work.
    Autosave &autosave();

    void setTitle();
    // Opens a QInk document (.qink, or .moj from before the rename), or imports a Xournal (.xoj) or
    // Xournal++ (.xopp) document, chosen by the file's extension. False if the file could not be
    // read or has another extension.
    // A PDF (.pdf) opens as a new document of its pages, never saved. A file with a copy of unsaved
    // changes to it (a leftover) offers the copy first; declined, the copy goes to discarded/.
    bool loadFile(const QString &fileName);
    // Opens a file the system asks QInk to open (macOS), in a window of its own, and says so if it
    // cannot; while a window reads a file, it waits for that to end.
    static void openFromSystem(const QString &fileName);
    // Opens the files QInk is started with: one in first, while it shows a new, empty document, the
    // others in windows of their own. Those that cannot be opened are told, each by its name.
    static void openFiles(MainWindow *first, const QStringList &fileNames);
    // The window showing the document of this file, if one of this QInk's does.
    static MainWindow *windowShowing(const QString &fileName);
    void bringToFront();
    // Inserts every page of a PDF after the current page, in one undo step, and shows the first.
    // False if it could not be read, or its password was not given.
    bool insertPdf(const QString &fileName);
    // True when the last loadFile or insertPdf ended because a password was not given: nothing to
    // tell.
    bool wasCancelled() const;
    // What asks for PDF passwords; a dialog unless tests set another.
    void setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt);

    // Shows a leftover copy of unsaved work, unsaved: with its file if that is as it was when the
    // copy was made, otherwise without one, so that Save asks where. The leftover is removed once
    // the window has a copy of its own. False if it cannot be read.
    bool restore(const QInkDoc::Recovery::Leftover &leftover);
    // Offers the leftovers at the start of QInk, after deleting what was discarded a week ago: the
    // first restored goes into first if it shows a new, empty document, the others into windows of
    // their own.
    static void offerRecovery(MainWindow *first);

    // Tells what a Xournal++ import or export changed or left out, a line for each kind; empty if
    // nothing.
    static QString xoppLossMessage(const QInkDoc::XoppLosses &losses);

    Widget::Tool currentTool();
    QColor currentColor();
    // Also used by the quick menu.
    void setTool(Widget::Tool tool);
    void setPenColor(const QColor &color);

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
    void showRuler();

    // Saves the document in the file it was opened from or saved as; asks first if that changed
    // since. Asks for a file name if it has none yet, or none ending in .qink: an opened .moj is
    // left as it is. False: not saved (with SaveWait::No, not started).
    bool saveFile(SaveWait wait = SaveWait::No);
    // Asks for a file name, and saves the document as it.
    bool saveFileAs(SaveWait wait = SaveWait::No);
    // Saves the document as fileName, which it is named after from then on (given back if the
    // save fails).
    bool saveAs(const QString &fileName, SaveWait wait = SaveWait::No);
    // Returns once the saves under way are written, their outcome shown.
    void waitForSaves();
    // Where Export PDF offers to write: beside the document, under its name; for one never saved
    // that shows a PDF, "<PDF name> annotated.pdf" beside that PDF; else the home folder.
    QString exportFileName() const;
    // Exports to fileName; a failure is told in a message box. False if it failed.
    bool exportPdfTo(const QString &fileName);
    // Exports as an .xopp to fileName, warning first if this machine could not import it.
    bool exportXournalppTo(const QString &fileName);

private slots:
    void newWindow();
    void cloneWindow();
    void newFile();
    void openFile();

    void exportPDF();

    void importXournal();
    // Asks for a PDF and inserts it (insertPdf).
    void insertPdfFile();
    bool exportXournalpp();

    void exit();

    void zoomIn();
    void zoomOut();
    void zoomFitWidth();
    void zoomFitHeight();
    // Zooms to the paper's real size on the window's screen.
    void zoomRealSize();
    // Opens the dialog that calibrates real size for the window's screen.
    void calibrateRealSize();
    // Shows the zoom by the real size of the screen the window is now on, and follows that
    // screen's pixels per inch.
    void followScreen(QScreen *screen);
    // Works out the real size again (m_realSizeZoom) and shows the zoom by it.
    void updateRealSize();

    void font();

    void modified();
    void quickmenu(QPointF pos);

    void toolbar();
    void statusbar();
    void maximize();

    void pageSettings();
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
    void saveToSidePanel();

    void rotate();

    void updatePageActions();
    void help();
    void about();

    void saveMyState();
    void loadMyState();

    void saveMyGeometry();
    void loadMyGeometry();

    void verticalScrolling();
    void updatePageStatus();
    void updateToolActions();
    void updatePenActions();
    void updateEditActions();

    bool maybeSave();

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
    QAction *m_saveToPanelAct;

    // The copy of unsaved work.
    Autosave *m_autosave = nullptr;
    bool m_copiesFail = false; // the last copy failed: the status bar says so while work is unsaved
    bool m_copyFailureShown = false; // told in a message box, once a window
    QString m_copyWarning; // to be told once the pen is up and nothing else is asked
    QLabel m_copyStatus;
    bool m_askedToQuit = false; // asked already whether it may close, which it may
    bool m_discardAsked = false; // Discard was chosen for the document about to go
    std::optional<QInkDoc::Recovery::Leftover> m_restored; // the leftover shown, until removed
    quint64 m_restoredStamp = 0; // the copy holding it
    // The file the document was last opened from or saved as: given back when the saves since
    // all fail. Taken when a save starts with none under way.
    QString m_goodFile;
    // The document's file as it was when last read or written here; a save finding it otherwise
    // asks first.
    std::optional<QInkDoc::Recovery::FileState> m_fileState;
    bool m_lastSaveOk = false;
    QStringList m_saveWarnings; // shown once the pen is up
    QInkDoc::Pdf::PasswordPrompt m_passwordPrompt = askPdfPassword(this);
    bool m_cancelled = false; // the last loadFile or insertPdf ended at a password not given, or a Cancel
    // While a file is read: closing the window cancels it, and closes the window after.
    BackgroundOpen *m_opening = nullptr;
    bool m_closeWhenRead = false;
    // Files being read, in any window: one at a time.
    static int s_reading;
    static bool reading();
    // Runs read on a thread of its own while the window stays painted, showing name if it takes a
    // while; a Cancel there counts as one at a password (wasCancelled()). Exports run so too.
    bool readInBackground(const QString &name, const BackgroundOpen::Read &read, BackgroundOpen::Purpose purpose = BackgroundOpen::Purpose::Open);
    // m_passwordPrompt, noting a password not given in m_cancelled.
    QInkDoc::Pdf::PasswordPrompt passwordPrompt();

    // Shows a document just opened or imported in place of the window's own, and tells what of the
    // file it does not show.
    // file: the file it was read from, if any; state: what that was before it was read.
    void showDocument(QInkDoc::Document document,
                      const QInkDoc::XoppLosses &losses,
                      const QString &file = QString(),
                      const std::optional<QInkDoc::Recovery::FileState> &state = std::nullopt);
    // Moves the copy to discarded/ if the user chose Discard for the document going now.
    void discardIfAsked();
    // Removes the leftover this window restored, once it holds nothing the window lacks.
    void forgetRestored();
    void saveFinished(const QString &fileName, bool ok, bool shown, bool cancelled, const std::optional<QInkDoc::Recovery::FileState> &state, bool outOfMemory);
    void showSaveWarnings();
    void showCopyWarning();
    void tellXoppLosses(const QString &title, const QString &intro, const QInkDoc::XoppLosses &losses);
    // Shows the pressure choice in this window and uses it for its pen.
    void applyPenCursor(Widget::Cursor cursor);
    void applyPressure(bool enabled);
    // Those View > show Toolbar shows and hides, all at once; it is checked while any shows.
    std::array<QToolBar *, 4> toolBars() const;
    void updateToolbarAction();
    void applyShapeFill(int fill);
    // Shows a pen button's choice in this window and uses it for its canvas.
    void applyButtonAction(PenButtons::Button button, const PenButtons::Action &action);

    void createActions();
    void createToolBars();
    void createMenus();

    // Asks where to save, proposing the document's own name if it has one. What is given always
    // ends in .qink: Save writes no other file.
    QString askForFileName();
    // Whether the document's file is no longer as this window read or wrote it: another window,
    // program or computer changed it.
    bool fileChangedOnDisk();
    void warnAboutNewerVersion();
    // Said when a document opens of which something had to be put right or left out.
    void warnAboutRepairs();
    // Whether a PDF has a page larger than a document's may be. Says so: no other message is to follow.
    bool isPdfTooLarge(const QInkDoc::Pdf::OpenedFile &opened, const QString &fileName);
    // Said when a document opens with placeholders for pictures on these pages.
    void warnAboutUnreadablePictures(const std::vector<size_t> &pages, bool damaged);
    void showPictureUnreadable(const QString &name);
    void showPictureMadeSmaller(QSize from, QSize to);

    // The status bar, left to right: the canvas's hint; the tool, its colour and what changes how
    // it draws; the page in view, its paper and the zoom; and whether the document is saved.
    QLabel m_statusStatus;
    StatusLabel m_toolStatus;
    QLabel m_colorStatus;
    QColor m_colorShown; // in m_colorStatus: made again only when it changes
    StatusLabel m_toolDetailStatus;
    StatusLabel m_pageStatus{StatusLabel::Width::Widest};
    StatusLabel m_savedStatus;
    void updateToolStatus();
    // Changes since the last save, text being typed among them.
    bool hasUnsavedWork() const;
    // Whether it shows a new document without anything in it.
    bool isFresh() const;
    // In the status bar and by the title's mark.
    void updateSavedStatus();
    // Says which file could not be opened, and why as far as can be told.
    void tellOpenFailed(const QString &fileName);

    // actions
    QAction *m_newWindowAct;
    QAction *m_cloneWindowAct;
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

    QAction *m_undoAct;
    QAction *m_redoAct;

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
    // The window's screen telling of new pixels per inch (a new resolution or scale).
    QMetaObject::Connection m_screenDensity;
    // The zoom of real size on the window's screen, worked out again only when the screen, its
    // pixels per inch or its calibration change: not from the settings file at each scroll step.
    qreal m_realSizeZoom = 1.0;
    // Whether the window has been shown: only a new window fits the page's width.
    bool m_shownBefore = false;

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
    // Adds the fills to a Shapes menu, after a separator.
    void addFillActions(QMenu *shapes);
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

#endif // MAINWINDOW_H
