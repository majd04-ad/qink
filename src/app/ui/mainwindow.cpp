// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDialog>
#include <QInputDialog>
#include <QLineF>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <tuple>

#include "app/appsettings.h"
#include "app/canvas/realsize.h"
#include "app/canvas/tools/shapetool.h"
#include "app/canvas/widget.h"
#include "app/input/tabletapplication.h"
#include "app/panels/listgesture.h"
#include "app/penpresets.h"
#include "app/ui/autosave.h"
#include "app/ui/dropdownbutton.h"
#include "app/ui/helpbrowser.h"
#include "app/ui/icons.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "app/ui/plaintext.h"
#include "app/ui/quickmenu.h"
#include "app/ui/realsizedialog.h"
#include "app/ui/recoverydialog.h"
#include "app/ui/statustext.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/pdfexport.h"
#include "core/formats/pdfreader.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/recovery.h"
#include "core/formats/sizelimit.h"
#include "core/logging.h"
#include "version.h"

namespace
{

const QString QInkSuffix = QStringLiteral(".qink");

// The only file Save writes.
bool isQInkFile(const QString &fileName)
{
    return fileName.endsWith(QInkSuffix, Qt::CaseInsensitive);
}

// A document from before the rename: opened, never written.
bool isMrWriterFile(const QString &fileName)
{
    return fileName.endsWith(QStringLiteral(".moj"), Qt::CaseInsensitive);
}

// The shapes of the Shapes button and the Tools › Shapes menu, in their order.
constexpr std::array ShapeTools{Widget::Tool::LINE,
                                Widget::Tool::ARROW,
                                Widget::Tool::DOUBLE_ARROW,
                                Widget::Tool::RECT,
                                Widget::Tool::SQUARE,
                                Widget::Tool::ELLIPSE,
                                Widget::Tool::CIRCLE,
                                Widget::Tool::TRIANGLE,
                                Widget::Tool::RIGHT_TRIANGLE,
                                Widget::Tool::POLYGON,
                                Widget::Tool::AXES};

bool isShape(Widget::Tool tool)
{
    return shapeOf(tool).has_value();
}

// Adds a tool's action to a menu, a shape's to the menu's Shapes submenu, which is made where the
// first shape comes.
void addToolAction(QMenu *menu, QMenu *&shapes, Widget::Tool tool, QAction *action)
{
    if (!isShape(tool)) {
        menu->addAction(action);
        return;
    }
    if (!shapes) {
        shapes = menu->addMenu(QCoreApplication::translate("MainWindow", "Shapes"));
    }
    shapes->addAction(action);
}

// The action of this value, or nullptr if none chooses it.
template<typename T>
QAction *actionOf(const std::vector<std::pair<T, QAction *>> &choices, const T &value)
{
    for (const auto &[choice, action] : choices) {
        if (choice == value) {
            return action;
        }
    }
    return nullptr;
}

// The pen buttons as Tools › Pen Buttons names them, in the order of PenButtons::Button.
const struct {
    PenButtons::Button button;
    const char *name;
} penButtons[] = {
    {PenButtons::Button::EraserEnd, QT_TRANSLATE_NOOP("MainWindow", "Eraser End")},
    {PenButtons::Button::First, QT_TRANSLATE_NOOP("MainWindow", "First Side Button")},
    {PenButtons::Button::Second, QT_TRANSLATE_NOOP("MainWindow", "Second Side Button")},
    {PenButtons::Button::PressAndHold, QT_TRANSLATE_NOOP("MainWindow", "Press and Hold")},
};

// Checks the action of the current value, and no other.
template<typename T>
void checkCurrent(const std::vector<std::pair<T, QAction *>> &choices, const T &current)
{
    for (const auto &[choice, action] : choices) {
        action->setChecked(choice == current);
    }
}

// A choice made in one window is every window's.
template<typename Change>
void forEachWindow(const Change &change)
{
    const QWidgetList widgets = QApplication::topLevelWidgets();
    for (QWidget *widget : widgets) {
        if (auto *window = qobject_cast<MainWindow *>(widget)) {
            change(*window);
        }
    }
}

}

namespace
{

}

namespace
{

// The view of the canvas. A window never shown before opens as large as this asks for: as its page,
// up to the size QScrollArea asks for at most.
class CanvasArea : public QAbstractScrollArea
{
public:
    using QAbstractScrollArea::QAbstractScrollArea;

    QSize sizeHint() const override
    {
        const int letter = fontMetrics().height();
        const int frame = 2 * frameWidth();
        const auto *canvas = viewport()->findChild<Widget *>(Qt::FindDirectChildrenOnly);
        const QSize page = canvas ? canvas->canvasRect().size() : QSize();
        return (page + QSize(frame, frame)).boundedTo(QSize(36 * letter, 24 * letter));
    }

protected:
    // Left goes left. In a window that reads from the right, Qt turns the keys around with the
    // scroll bar, but the canvas's goes from left to right in every window.
    void keyPressEvent(QKeyEvent *event) override
    {
        if (isRightToLeft() && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)) {
            horizontalScrollBar()->triggerAction(event->key() == Qt::Key_Left ? QAbstractSlider::SliderSingleStepSub : QAbstractSlider::SliderSingleStepAdd);
            return;
        }
        QAbstractScrollArea::keyPressEvent(event);
    }
};

}

MainWindow::MainWindow(SnippetStore &store, QWidget *parent)
    : QMainWindow(parent)
    , m_store(store)
{
    m_scrollArea = new CanvasArea(this);
    m_mainWidget = new Widget(m_scrollArea);
    // A PDF pasted from another document asks for its password as the window does.
    m_mainWidget->setPasswordPrompt([this](const QString &pdfName, bool retry) {
        return m_passwordPrompt ? m_passwordPrompt(pdfName, retry) : std::nullopt;
    });
    m_scrollArea->viewport()->installEventFilter(this);
    m_realSizeZoom = RealSize::zoomFor(screen());
    m_mainWidget->setMaxZoom(std::max(MAX_ZOOM, m_realSizeZoom));

    // Each change of the canvas updates what shows it.
    connect(m_mainWidget, &Widget::toolChanged, this, &MainWindow::updateToolActions);
    connect(m_mainWidget, &Widget::penChanged, this, &MainWindow::updatePenActions);
    connect(m_mainWidget, &Widget::stateChanged, this, &MainWindow::updateEditActions);
    connect(m_mainWidget, &Widget::clipboardChanged, this, &MainWindow::updateEditActions);
    // What another QInk copies can be pasted here too.
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::updateEditActions);
    connect(m_mainWidget, &Widget::statusTextChanged, &m_statusStatus, &QLabel::setText);
    // Said once the drop is over: until then the program dragged from waits.
    connect(m_mainWidget, &Widget::pictureUnreadable, this, &MainWindow::showPictureUnreadable, Qt::QueuedConnection);
    connect(m_mainWidget, &Widget::pictureMadeSmaller, this, &MainWindow::showPictureMadeSmaller, Qt::QueuedConnection);
    // Page adds and removals, and their undo and redo, all go through the undo stack.
    connect(&m_mainWidget->editor().undoStack(), &QUndoStack::indexChanged, this, &MainWindow::updatePageActions);

    connect(&m_mainWidget->editor(), &QInkDoc::Editor::modifiedChanged, this, &MainWindow::modified);

    connect(m_mainWidget, &Widget::quickmenu, this, &MainWindow::quickmenu);
    // The ruler is put away with a document, as well as by its action.
    connect(m_mainWidget, &Widget::rulerShownChanged, this, [this](bool shown) {
        m_rulerAct->setChecked(shown);
    });

    // The side panel: hidden until opened, on the left unless the user moved it.
    m_sidePanel = new SidePanel(this);
    m_pageList = new PageList(m_mainWidget->editor());
    m_sidePanel->addTab(m_pageList, tr("Pages"));
    connect(m_pageList, &PageList::pageClicked, m_mainWidget, &Widget::scrollDocumentToPageNum);
    connect(m_pageList, &PageList::pageMoveRequested, m_mainWidget, &Widget::movePage);
    connect(m_pageList, &PageList::pageMenuRequested, this, &MainWindow::showPageMenu);
    m_savedList = new SavedList(m_store);
    m_savedArea = m_sidePanel->addTab(m_savedList, tr("Saved"));
    connect(m_savedList, &SavedList::itemMenuRequested, this, &MainWindow::showSavedMenu);
    // Both lists draw thumbnails only while the canvas is not busy.
    for (PanelList *list : std::initializer_list<PanelList *>{m_pageList, m_savedList}) {
        list->setCanvasBusy([this] {
            return m_mainWidget->busy();
        });
        for (auto signal : {&Widget::settled, &Widget::stateChanged, &Widget::zoomSettled}) {
            connect(m_mainWidget, signal, list, &PanelList::canvasSettled);
        }
    }
    m_dragPicture = new DragPicture(this);
    m_mainWidget->setDropArea(m_savedArea->viewport());
    connect(m_savedList, &SavedList::itemDragStarted, this, &MainWindow::savedDragStarted);
    connect(m_savedList, &SavedList::itemDragMoved, this, [this](QPoint globalPos) {
        m_dragPicture->moveTo(mapFromGlobal(globalPos));
    });
    connect(m_savedList, &SavedList::itemDropped, this, &MainWindow::savedDropped);
    connect(m_savedList, &SavedList::itemDragCancelled, m_dragPicture, &QWidget::hide);
    connect(m_mainWidget, &Widget::selectionDragMoved, this, &MainWindow::selectionDragMoved);
    connect(m_mainWidget, &Widget::selectionDragEnded, this, &MainWindow::selectionDragEnded);
    connect(m_mainWidget, &Widget::selectionDragCancelled, this, &MainWindow::endSelectionDrag);
    m_tabSwitchTimer.setSingleShot(true);
    m_tabSwitchTimer.setInterval(TabSwitchMilliseconds);
    connect(&m_tabSwitchTimer, &QTimer::timeout, this, [this] {
        m_sidePanel->tabs()->setCurrentWidget(m_savedArea);
    });
    addDockWidget(Qt::LeftDockWidgetArea, m_sidePanel);

    // Touch is the viewport's, around the canvas (Widget's constructor): it zooms and moves the view.

    loadMyGeometry();
    setCentralWidget(m_scrollArea);

    m_statusStatus.setObjectName(QStringLiteral("hintStatus"));
    m_toolStatus.setObjectName(QStringLiteral("toolStatus"));
    m_colorStatus.setObjectName(QStringLiteral("colorStatus"));
    m_toolDetailStatus.setObjectName(QStringLiteral("toolDetailStatus"));
    m_pageStatus.setObjectName(QStringLiteral("pageStatus"));
    m_savedStatus.setObjectName(QStringLiteral("savedStatus"));
    m_savedStatus.reserveFor({tr("Saved"), tr("Unsaved"), tr("New")});
    const auto gap = [] {
        auto space = new QWidget();
        space->setFixedWidth(10);
        return space;
    };
    statusBar()->addPermanentWidget(&m_statusStatus);
    statusBar()->addPermanentWidget(gap());
    statusBar()->addPermanentWidget(&m_toolStatus);
    statusBar()->addPermanentWidget(&m_colorStatus);
    statusBar()->addPermanentWidget(&m_toolDetailStatus);
    statusBar()->addPermanentWidget(gap());
    statusBar()->addPermanentWidget(&m_pageStatus);
    statusBar()->addPermanentWidget(gap());
    m_copyStatus.setObjectName(QStringLiteral("copyStatus"));
    m_copyStatus.setText(tr("No recovery copy"));
    m_copyStatus.hide();
    statusBar()->addPermanentWidget(&m_copyStatus);
    statusBar()->addPermanentWidget(&m_savedStatus);
    connect(m_mainWidget, &Widget::zoomChanged, this, &MainWindow::updatePageStatus);
    connect(m_mainWidget, &Widget::unsavedTextChanged, this, &MainWindow::updateSavedStatus);

    createActions();
    createMenus();
    createToolBars();
    applyPenCursor(static_cast<Widget::Cursor>(AppSettings().value(QStringLiteral("cursorIcon")).toInt()));
    loadMyState(); // where the user left the toolbars
    // Each can also be hidden alone, by the toolbars' own menu.
    for (QToolBar *toolBar : toolBars()) {
        connect(toolBar, &QToolBar::visibilityChanged, this, &MainWindow::updateToolbarAction);
    }

    m_autosave = new Autosave(*m_mainWidget, QInkDoc::Recovery::defaultFolder(), this);
    // A failed copy is told in a message box the first time, and by a sign in the status bar for as
    // long as copies fail.
    connect(m_autosave, &Autosave::failed, this, [this](const QString &message) {
        m_copiesFail = true;
        m_copyStatus.setToolTip(message);
        updateSavedStatus();
        if (!m_copyFailureShown) {
            m_copyWarning = message;
            showCopyWarning();
        }
    });
    connect(m_autosave, &Autosave::written, this, [this](quint64 stamp) {
        m_copiesFail = false;
        m_copyWarning.clear();
        updateSavedStatus();
        // The window's own copy holds the restored leftover now.
        if (m_restored && stamp >= m_restoredStamp) {
            forgetRestored();
        }
    });
    connect(m_autosave, &Autosave::saveFinished, this, &MainWindow::saveFinished);
    m_autosave->setTooLargeQuestion([this](const QString &fileName, const QInkDoc::SizeLimit::Size &size) {
        const QLocale locale;
        MessageBox box(
            QMessageBox::Warning,
            tr("Save Very Large Document"),
            tr("%1 will need at least %2 of memory to open; this computer has %3, so QInk will not be able to open it here. Save it anyway?")
                .arg(QFileInfo(fileName).fileName(), locale.formattedDataSize(size.needed()), locale.formattedDataSize(QInkDoc::SizeLimit::machineMemory())),
            QMessageBox::Save | QMessageBox::Cancel,
            this);
        box.setDefaultButton(QMessageBox::Save);
        box.setObjectName(QStringLiteral("saveVeryLargeDocument"));
        return box.exec() == QMessageBox::Save;
    });
    connect(m_mainWidget, &Widget::gestureFinished, this, &MainWindow::showSaveWarnings);
    connect(m_mainWidget, &Widget::stateChanged, this, &MainWindow::showSaveWarnings);
    connect(m_mainWidget, &Widget::gestureFinished, this, &MainWindow::showCopyWarning);
    connect(m_mainWidget, &Widget::stateChanged, this, &MainWindow::showCopyWarning);
    m_autosave->documentShown();

    updateGUI();
}

MainWindow::~MainWindow()
{
    // Hidden as it goes, the canvas would end a gesture and tell a window that is half gone.
    m_mainWidget->finishEditing();
}

Autosave &MainWindow::autosave()
{
    return *m_autosave;
}

void MainWindow::changeEvent(QEvent *event)
{
    // Away from the window: whatever was changed is kept now.
    if (m_autosave && event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        m_autosave->windowLeft();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::addFillActions(QMenu *shapes)
{
    if (shapes) {
        shapes->addSeparator();
        shapes->addActions(m_fillActions);
    }
}

void MainWindow::setTitle()
{
    QString docName;
    if (m_mainWidget->editor().document().docName().isEmpty()) {
        docName = tr("untitled");
    } else {
        docName = m_mainWidget->editor().document().docName();
    }
    QString title = PRODUCT_NAME;
    title.append(" - ");
    title.append(docName.replace(QLatin1String("[*]"), QLatin1String("[*][*]"))); // Qt's way to show one
    title.append("[*]");
    setWindowTitle(title);
    updateSavedStatus();
}

void MainWindow::createActions()
{
    m_newWindowAct = new QAction(tr("New &Window"), this);
    m_newWindowAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Modifier::SHIFT | Qt::Key_N));
    m_newWindowAct->setStatusTip(tr("New Window"));
    connect(m_newWindowAct, &QAction::triggered, this, &MainWindow::newWindow);
    this->addAction(m_newWindowAct);

    m_cloneWindowAct = new QAction(tr("Clone Window"), this);
    m_cloneWindowAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Modifier::SHIFT | Qt::Key_C));
    m_cloneWindowAct->setStatusTip(tr("Clone Window"));
    connect(m_cloneWindowAct, &QAction::triggered, this, &MainWindow::cloneWindow);
    this->addAction(m_cloneWindowAct);

    m_closeWindowAct = new QAction(tr("Close Window"), this);
    m_closeWindowAct->setShortcuts(QKeySequence::Close);
    m_closeWindowAct->setStatusTip(tr("Close Window"));
    connect(m_closeWindowAct, &QAction::triggered, this, &MainWindow::close);
    this->addAction(m_closeWindowAct);

    m_newFileAct = new QAction(Icons::themed("document-new"), tr("&New File"), this);
    m_newFileAct->setShortcuts(QKeySequence::New);
    m_newFileAct->setStatusTip(tr("New File"));
    connect(m_newFileAct, &QAction::triggered, this, &MainWindow::newFile);
    this->addAction(m_newFileAct); // add to make shortcut work if menubar is hidden

    m_openFileAct = new QAction(Icons::themed("document-open"), tr("&Open File…"), this);
    m_openFileAct->setShortcuts(QKeySequence::Open);
    m_openFileAct->setStatusTip(tr("Open File"));
    connect(m_openFileAct, &QAction::triggered, this, &MainWindow::openFile);
    this->addAction(m_openFileAct);

    m_saveFileAct = new QAction(Icons::themed("document-save"), tr("&Save File"), this);
    m_saveFileAct->setShortcuts(QKeySequence::Save);
    m_saveFileAct->setStatusTip(tr("Save File"));
    connect(m_saveFileAct, &QAction::triggered, this, [this]() {
        saveFile();
    });
    this->addAction(m_saveFileAct);

    m_saveFileAsAct = new QAction(tr("Save File &As…"), this);
    m_saveFileAsAct->setShortcuts(QKeySequence::SaveAs);
    m_saveFileAsAct->setStatusTip(tr("Save File as"));
    connect(m_saveFileAsAct, &QAction::triggered, this, [this]() {
        saveFileAs();
    });
    this->addAction(m_saveFileAsAct);

    m_exportPDFAct = new QAction(Icons::themed("document-export"), tr("Export PDF…"), this);
    m_exportPDFAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Key_E));
    m_exportPDFAct->setStatusTip(tr("Export PDF"));
    connect(m_exportPDFAct, &QAction::triggered, this, &MainWindow::exportPDF);
    this->addAction(m_exportPDFAct); // add to make shortcut work if menubar is hidden

    m_importXournalAct = new QAction(tr("Import Xournal++ or Xournal File…"), this);
    m_importXournalAct->setStatusTip(tr("Import a Xournal++ (.xopp) or Xournal (.xoj) file"));
    connect(m_importXournalAct, &QAction::triggered, this, &MainWindow::importXournal);

    m_insertPdfAct = new QAction(tr("Insert PDF…"), this);
    m_insertPdfAct->setStatusTip(tr("Insert the pages of a PDF after the current page"));
    connect(m_insertPdfAct, &QAction::triggered, this, &MainWindow::insertPdfFile);

    m_exportXournalppAct = new QAction(tr("Export Xournal++ File…"), this);
    m_exportXournalppAct->setStatusTip(tr("Export a Xournal++ (.xopp) file"));
    connect(m_exportXournalppAct, &QAction::triggered, this, &MainWindow::exportXournalpp);

    m_exitAct = new QAction(tr("E&xit"), this);
    m_exitAct->setShortcuts(QKeySequence::Quit);
    m_exitAct->setStatusTip(tr("Exit QInk"));
    connect(m_exitAct, &QAction::triggered, this, &MainWindow::exit);
    this->addAction(m_exitAct); // add to make shortcut work if menubar is hidden

    m_undoAct = m_mainWidget->editor().undoStack().createUndoAction(this);
    m_undoAct->setIcon(Icons::themed("edit-undo"));
    m_undoAct->setShortcut(QKeySequence::Undo);
    m_undoAct->setStatusTip(tr("Undo"));
    disconnect(m_undoAct, &QAction::triggered, nullptr, nullptr);
    connect(m_undoAct, &QAction::triggered, m_mainWidget, &Widget::undo);
    this->addAction(m_undoAct); // add to make shortcut work if menubar is hidden

    m_redoAct = m_mainWidget->editor().undoStack().createRedoAction(this);
    m_redoAct->setIcon(Icons::themed("edit-redo"));
    m_redoAct->setShortcut(QKeySequence::Redo);
    m_redoAct->setStatusTip(tr("Redo"));
    disconnect(m_redoAct, &QAction::triggered, nullptr, nullptr);
    connect(m_redoAct, &QAction::triggered, m_mainWidget, &Widget::redo);
    this->addAction(m_redoAct); // add to make shortcut work if menubar is hidden

    m_saveToPanelAct = new QAction(tr("Save to Si&de Panel"), this);
    m_saveToPanelAct->setObjectName(QStringLiteral("saveToSidePanelAction"));
    m_saveToPanelAct->setStatusTip(tr("Keep the selection in the Side Panel's Saved tab"));
    connect(m_saveToPanelAct, &QAction::triggered, this, &MainWindow::saveToSidePanel);

    m_selectAllAct = new QAction(tr("Select &All"), this);
    m_selectAllAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Key_A));
    m_selectAllAct->setToolTip(tr("Select All"));
    connect(m_selectAllAct, &QAction::triggered, m_mainWidget, &Widget::selectAll);
    this->addAction(m_selectAllAct);

    m_copyAct = new QAction(Icons::themed("edit-copy"), tr("&Copy"), this);
    m_copyAct->setShortcuts(QKeySequence::Copy);
    m_copyAct->setStatusTip(tr("Copy"));
    connect(m_copyAct, &QAction::triggered, m_mainWidget, &Widget::copy);
    this->addAction(m_copyAct); // add to make shortcut work if menubar is hidden

    m_pasteAct = new QAction(Icons::themed("edit-paste"), tr("&Paste"), this);
    m_pasteAct->setShortcuts(QKeySequence::Paste);
    m_pasteAct->setStatusTip(tr("Paste"));
    connect(m_pasteAct, &QAction::triggered, m_mainWidget, &Widget::paste);
    this->addAction(m_pasteAct); // add to make shortcut work if menubar is hidden

    m_pasteImageAct = new QAction(tr("Paste &Image"), this);
    m_pasteImageAct->setStatusTip(tr("Paste"));
    connect(m_pasteImageAct, &QAction::triggered, m_mainWidget, &Widget::pasteImage);

    m_pasteTextAct = new QAction(tr("Paste &Text"), this);
    m_pasteTextAct->setStatusTip(tr("Paste"));
    connect(m_pasteTextAct, &QAction::triggered, m_mainWidget, &Widget::pasteText);

    m_cutAct = new QAction(Icons::themed("edit-cut"), tr("Cut"), this);
    m_cutAct->setShortcuts(QKeySequence::Cut);
    m_cutAct->setStatusTip(tr("Cut"));
    connect(m_cutAct, &QAction::triggered, m_mainWidget, &Widget::cut);
    this->addAction(m_cutAct); // add to make shortcut work if menubar is hidden

    m_deleteAct = new QAction(Icons::themed("edit-delete"), tr("Delete"), this);
    m_deleteAct->setShortcut(QKeySequence::Delete);
    m_deleteAct->setStatusTip(tr("Delete"));
    connect(m_deleteAct, &QAction::triggered, m_mainWidget, &Widget::deleteSlot);
    this->addAction(m_deleteAct); // add to make shortcut work if menubar is hidden

    m_toTheBackAct = new QAction(tr("To the Back"), this);
    m_toTheBackAct->setStatusTip(tr("To the back"));
    connect(m_toTheBackAct, &QAction::triggered, m_mainWidget, &Widget::toTheBack);

    m_zoomInAct = new QAction(Icons::themed("zoom-in"), tr("Zoom &In"), this);
    m_zoomInAct->setShortcut(QKeySequence::ZoomIn);
    m_zoomInAct->setStatusTip(tr("Zoom In"));
    connect(m_zoomInAct, &QAction::triggered, this, &MainWindow::zoomIn);
    this->addAction(m_zoomInAct); // add to make shortcut work if menubar is hidden

    m_zoomOutAct = new QAction(Icons::themed("zoom-out"), tr("Zoom &Out"), this);
    m_zoomOutAct->setShortcut(QKeySequence::ZoomOut);
    m_zoomOutAct->setStatusTip(tr("Zoom Out"));
    connect(m_zoomOutAct, &QAction::triggered, this, &MainWindow::zoomOut);
    this->addAction(m_zoomOutAct); // add to make shortcut work if menubar is hidden

    m_zoomFitWidthAct = new QAction(Icons::themed("zoom-fit-width"), tr("Zoom to Fit Width"), this);
    m_zoomFitWidthAct->setStatusTip(tr("Zoom to fit width"));
    m_zoomFitWidthAct->setShortcut(QKeySequence(Qt::Key_Z));
    connect(m_zoomFitWidthAct, &QAction::triggered, this, &MainWindow::zoomFitWidth);
    this->addAction(m_zoomFitWidthAct); // add to make shortcut work if menubar is hidden

    m_zoomFitHeightAct = new QAction(Icons::themed("zoom-fit-height"), tr("Zoom to Fit Height"), this);
    m_zoomFitHeightAct->setStatusTip(tr("Zoom to fit Height"));
    m_zoomFitHeightAct->setShortcut(QKeySequence(Qt::Key_X));
    connect(m_zoomFitHeightAct, &QAction::triggered, this, &MainWindow::zoomFitHeight);
    this->addAction(m_zoomFitHeightAct); // add to make shortcut work if menubar is hidden

    m_realSizeAct = new QAction(tr("&Real Size"), this);
    m_realSizeAct->setStatusTip(tr("Zoom to the Paper's Real Size"));
    m_realSizeAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(m_realSizeAct, &QAction::triggered, this, &MainWindow::zoomRealSize);
    this->addAction(m_realSizeAct); // add to make shortcut work if menubar is hidden

    m_calibrateRealSizeAct = new QAction(tr("Calibrate Real &Size…"), this);
    m_calibrateRealSizeAct->setStatusTip(tr("Correct Real Size with a Ruler"));
    connect(m_calibrateRealSizeAct, &QAction::triggered, this, &MainWindow::calibrateRealSize);

    m_pageFirstAct = new QAction(Icons::themed("go-top"), tr("First Page"), this);
    m_pageFirstAct->setStatusTip(tr("First Page"));
    connect(m_pageFirstAct, &QAction::triggered, m_mainWidget, &Widget::pageFirst);

    m_pageLastAct = new QAction(Icons::themed("go-bottom"), tr("Last Page"), this);
    m_pageLastAct->setStatusTip(tr("Last Page"));
    connect(m_pageLastAct, &QAction::triggered, m_mainWidget, &Widget::pageLast);

    m_pageUpAct = new QAction(Icons::themed("go-up"), tr("Page &Up"), this);
    m_pageUpAct->setStatusTip(tr("Page Up"));
    m_pageUpAct->setShortcut(QKeySequence(Qt::Key_Up));
    connect(m_pageUpAct, &QAction::triggered, m_mainWidget, &Widget::pageUp);
    this->addAction(m_pageUpAct);

    m_pageDownAct = new QAction(Icons::themed("go-down"), tr("Page &Down"), this);
    m_pageDownAct->setStatusTip(tr("Page Down"));
    m_pageDownAct->setShortcut(QKeySequence(Qt::Key_Down));
    connect(m_pageDownAct, &QAction::triggered, m_mainWidget, &Widget::pageDown);
    this->addAction(m_pageDownAct);

    m_pageAddBeforeAct = new QAction(tr("New Page &Before"), this);
    m_pageAddBeforeAct->setStatusTip(tr("New Page before current Page"));
    connect(m_pageAddBeforeAct, &QAction::triggered, m_mainWidget, &Widget::pageAddBefore);

    m_pageAddAfterAct = new QAction(tr("New Page &After"), this);
    m_pageAddAfterAct->setStatusTip(tr("New Page after current Page"));
    connect(m_pageAddAfterAct, &QAction::triggered, m_mainWidget, &Widget::pageAddAfter);

    m_pageAddEndAct = new QAction(tr("New Page at &End"), this);
    m_pageAddEndAct->setStatusTip(tr("New Page after last Page"));
    connect(m_pageAddEndAct, &QAction::triggered, m_mainWidget, &Widget::pageAddEnd);

    m_pageAddBeginningAct = new QAction(tr("New Page at Beginning"), this);
    m_pageAddBeginningAct->setStatusTip(tr("New Page before first Page"));
    connect(m_pageAddBeginningAct, &QAction::triggered, m_mainWidget, &Widget::pageAddBeginning);

    m_pageAddAct = new QAction(Icons::themed("list-add"), tr("Add Page"), this);
    m_pageAddAct->setToolTip(tr("Add a page after the current page (the arrow offers other places)"));
    m_pageAddAct->setStatusTip(tr("New Page after current Page"));
    connect(m_pageAddAct, &QAction::triggered, m_mainWidget, &Widget::pageAddAfter);

    m_pageRemoveAct = new QAction(Icons::themed("list-remove"), tr("Remove Current Page"), this);
    m_pageRemoveAct->setStatusTip(tr("Remove Current Page"));
    connect(m_pageRemoveAct, &QAction::triggered, m_mainWidget, &Widget::pageRemove);

    m_pageSettingsAct = new QAction(tr("Page Settings…"), this);
    m_pageSettingsAct->setStatusTip(tr("Page Settings"));
    connect(m_pageSettingsAct, &QAction::triggered, this, &MainWindow::pageSettings);

    // In the order of the Tools menu.
    const struct {
        Widget::Tool tool;
        const char *icon;
        const char *name;
        const char *statusTip;
        QKeySequence shortcut;
    } tools[] = {
        {Widget::Tool::PEN, "draw-freehand", QT_TR_NOOP("Pen"), QT_TR_NOOP("Pen Tool"), QKeySequence(Qt::Key_1)},
        {Widget::Tool::HIGHLIGHTER, "draw-highlight", QT_TR_NOOP("Highlighter"), QT_TR_NOOP("Highlighter Tool"), QKeySequence(Qt::Key_8)},
        {Widget::Tool::LINE, "draw-line", QT_TR_NOOP("Line"), QT_TR_NOOP("Line Tool"), {}},
        {Widget::Tool::ARROW, "draw-arrow", QT_TR_NOOP("Arrow"), QT_TR_NOOP("Arrow Tool"), {}},
        {Widget::Tool::DOUBLE_ARROW, "draw-arrow-double", QT_TR_NOOP("Double Arrow"), QT_TR_NOOP("Double Arrow Tool"), {}},
        {Widget::Tool::RECT, "draw-rectangle", QT_TR_NOOP("Rectangle"), QT_TR_NOOP("Rectangle Tool"), QKeySequence(Qt::Key_4)},
        {Widget::Tool::SQUARE, "draw-square", QT_TR_NOOP("Square"), QT_TR_NOOP("Square Tool"), {}},
        {Widget::Tool::ELLIPSE, "draw-ellipse", QT_TR_NOOP("Ellipse"), QT_TR_NOOP("Ellipse Tool"), {}},
        {Widget::Tool::CIRCLE, "draw-circle", QT_TR_NOOP("Circle"), QT_TR_NOOP("Circle Tool"), QKeySequence(Qt::Key_3)},
        {Widget::Tool::TRIANGLE, "draw-triangle3", QT_TR_NOOP("Triangle"), QT_TR_NOOP("Triangle Tool"), {}},
        {Widget::Tool::RIGHT_TRIANGLE, "draw-triangle", QT_TR_NOOP("Right Triangle"), QT_TR_NOOP("Right Triangle Tool"), {}},
        {Widget::Tool::POLYGON, "draw-polygon", QT_TR_NOOP("Polygon"), QT_TR_NOOP("Polygon Tool"), {}},
        {Widget::Tool::AXES, "labplot-xy-plot-two-axes", QT_TR_NOOP("Axes"), QT_TR_NOOP("Axes Tool"), {}},
        {Widget::Tool::TEXT, "draw-text", QT_TR_NOOP("Text"), QT_TR_NOOP("Text Tool"), {}},
        {Widget::Tool::ERASER, "draw-eraser", QT_TR_NOOP("Eraser"), QT_TR_NOOP("Eraser Tool"), QKeySequence(Qt::Key_5)},
        {Widget::Tool::STROKE_ERASER,
         "draw-eraser-delete-objects",
         QT_TR_NOOP("Stroke Eraser"),
         QT_TR_NOOP("Stroke Eraser Tool"),
         QKeySequence(Qt::SHIFT | Qt::Key_5)},
        {Widget::Tool::SELECT, "edit-select-lasso", QT_TR_NOOP("Select"), QT_TR_NOOP("Select Tool"), QKeySequence(Qt::Key_6)},
        {Widget::Tool::RECT_SELECT,
         "select-rectangular",
         QT_TR_NOOP("Rectangular Select"),
         QT_TR_NOOP("Rectangular Select Tool"),
         QKeySequence(Qt::SHIFT | Qt::Key_6)},
        {Widget::Tool::HAND, "transform-browse", QT_TR_NOOP("Hand"), QT_TR_NOOP("Hand Tool"), QKeySequence(Qt::Key_7)},
    };
    for (const auto &preset : tools) {
        auto action = new QAction(Icons::themed(preset.icon), tr(preset.name), this);
        action->setStatusTip(tr(preset.statusTip));
        action->setShortcut(preset.shortcut);
        action->setCheckable(true);
        const Widget::Tool tool = preset.tool;
        connect(action, &QAction::triggered, this, [this, tool] {
            setTool(tool);
        });
        this->addAction(action); // so that its shortcut works while the menu bar and toolbars are hidden
        m_toolActions.emplace_back(tool, action);
    }

    m_lastShapeAct = new QAction(tr("Last Shape"), this);
    m_lastShapeAct->setStatusTip(tr("The Shape Chosen Last"));
    m_lastShapeAct->setShortcut(QKeySequence(Qt::Key_2));
    connect(m_lastShapeAct, &QAction::triggered, this, [this] {
        setTool(m_chosenShape);
    });
    this->addAction(m_lastShapeAct); // so that its shortcut works while the menu bar and toolbars are hidden

    m_fontAct = new QAction(tr("Select Font…"), this);
    m_fontAct->setStatusTip(tr("Select Font"));
    connect(m_fontAct, &QAction::triggered, this, &MainWindow::font);

    for (const PenPresets::Pattern &preset : PenPresets::patterns()) {
        auto action = new QAction(Icons::linePattern(preset.pattern), tr(preset.name), this);
        action->setStatusTip(tr(preset.name));
        action->setCheckable(true);
        const QVector<qreal> pattern = preset.pattern;
        connect(action, &QAction::triggered, m_mainWidget, [this, pattern] {
            m_mainWidget->setPenPattern(pattern);
        });
        m_patternActions.emplace_back(pattern, action);
    }

    // How the shapes with an inside are filled: one choice for every window, kept as pressure is.
    // The Shapes menus share these three actions.
    auto fillGroup = new QActionGroup(this);
    for (const auto &[fill, name, tip] : {std::tuple{-1, QT_TR_NOOP("No Fill"), QT_TR_NOOP("Shapes Without Fill")},
                                          std::tuple{128, QT_TR_NOOP("Light Fill"), QT_TR_NOOP("Shapes Filled Lightly in the Pen's Color")},
                                          std::tuple{255, QT_TR_NOOP("Solid Fill"), QT_TR_NOOP("Shapes Filled in the Pen's Color")}}) {
        auto action = new QAction(Icons::shapeFill(fill), tr(name), fillGroup);
        action->setStatusTip(tr(tip));
        action->setCheckable(true);
        action->setData(fill);
        const int value = fill;
        connect(action, &QAction::triggered, m_mainWidget, [value] {
            AppSettings().setValue(QStringLiteral("shapeFill"), value);
            forEachWindow([value](MainWindow &window) {
                window.applyShapeFill(value);
            });
        });
        m_fillActions.push_back(action);
    }
    applyShapeFill(AppSettings().value(QStringLiteral("shapeFill"), -1).toInt());

    for (const PenPresets::Width &preset : PenPresets::widths()) {
        auto action = new QAction(Icons::penWidth(preset.width), tr(preset.name), this);
        action->setStatusTip(tr(preset.statusTip));
        action->setShortcut(preset.shortcut);
        action->setCheckable(true);
        const qreal width = preset.width;
        connect(action, &QAction::triggered, m_mainWidget, [this, width] {
            m_mainWidget->setPenWidth(width);
        });
        this->addAction(action); // so that its shortcut works while the menu bar and toolbars are hidden
        m_widthActions.emplace_back(width, action);
    }

    // What each pen button does: lend a tool, or open the quick menu, undo, or nothing. One choice
    // for every window, kept as soon as it is made, as pressure is.
    for (const auto &entry : penButtons) {
        const PenButtons::Button button = entry.button;
        Choices<PenButtons::Action> &choices = m_penButtonActions.at(static_cast<size_t>(button));
        for (const auto &[tool, toolAction] : m_toolActions) {
            if (!PenButtons::canLend(tool)) {
                continue;
            }
            choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::LendTool, tool}, new QAction(toolAction->icon(), toolAction->text(), this));
        }
        choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::QuickMenu}, new QAction(tr("Quick Menu"), this));
        choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::Undo}, new QAction(tr("Undo"), this));
        choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::Nothing}, new QAction(tr("Nothing"), this));
        for (const auto &[choice, action] : choices) {
            action->setCheckable(true);
            connect(action, &QAction::triggered, m_mainWidget, [button, choice] {
                AppSettings settings;
                PenButtons::save(settings, button, choice);
                forEachWindow([button, choice](MainWindow &window) {
                    window.applyButtonAction(button, choice);
                });
            });
        }
        applyButtonAction(button, PenButtons::load(AppSettings(), button));
    }

    // Pen pressure on or off: one choice for every window, kept as soon as it is made, so that
    // another window closing later does not undo it. A window takes it when it is made.
    m_pressureAct = new QAction(Icons::themed("draw-brush"), tr("Pressure"), this);
    m_pressureAct->setObjectName(QStringLiteral("pressureAction"));
    m_pressureAct->setStatusTip(tr("Pen Pressure"));
    m_pressureAct->setCheckable(true);
    applyPressure(AppSettings().value("pressure", true).toBool());
    connect(m_pressureAct, &QAction::triggered, m_mainWidget, [](bool checked) {
        AppSettings().setValue("pressure", checked);
        forEachWindow([checked](MainWindow &window) {
            window.applyPressure(checked);
        });
    });

    const struct {
        Widget::Cursor cursor;
        const char *icon;
        const char *name;
    } cursors[] = {{Widget::Cursor::PENCIL, "draw-calligraphic", QT_TR_NOOP("Pencil Cursor")},
                   {Widget::Cursor::DOT, "highlight-pointer-spot", QT_TR_NOOP("Dot Cursor")}};
    for (const auto &preset : cursors) {
        auto action = new QAction(Icons::themed(preset.icon), tr(preset.name), this);
        action->setStatusTip(tr(preset.name));
        action->setCheckable(true);
        const Widget::Cursor cursor = preset.cursor;
        connect(action, &QAction::triggered, m_mainWidget, [cursor] {
            AppSettings().setValue(QStringLiteral("cursorIcon"), static_cast<int>(cursor));
            forEachWindow([cursor](MainWindow &window) {
                window.applyPenCursor(cursor);
            });
        });
        m_cursorActions.emplace_back(cursor, action);
    }

    m_toolbarAct = new QAction(tr("&Toolbar"), this);
    m_toolbarAct->setShortcut(QKeySequence(Qt::Key_T));
    m_toolbarAct->setCheckable(true);
    m_toolbarAct->setChecked(true);
    connect(m_toolbarAct, &QAction::triggered, this, &MainWindow::toolbar);
    this->addAction(m_toolbarAct); // add to make shortcut work if menubar is hidden

    m_statusbarAct = new QAction(tr("&Status Bar"), this);
    m_statusbarAct->setShortcut(QKeySequence(Qt::Key_S));
    m_statusbarAct->setCheckable(true);
    m_statusbarAct->setChecked(true);
    connect(m_statusbarAct, &QAction::triggered, this, &MainWindow::statusbar);
    this->addAction(m_statusbarAct); // add to make shortcut work if menubar is hidden

    m_fullscreenAct = new QAction(Icons::themed("view-fullscreen"), tr("&Full Screen"), this);
    m_fullscreenAct->setShortcut(QKeySequence(Qt::Key_F));
    m_fullscreenAct->setCheckable(true);
    m_fullscreenAct->setChecked(false);
    connect(m_fullscreenAct, &QAction::triggered, this, &MainWindow::fullscreen);
    this->addAction(m_fullscreenAct); // add to make shortcut work if menubar is hidden

    m_maximizeAct = new QAction(tr("Maximize"), this);
    m_maximizeAct->setShortcut(QKeySequence(Qt::Key_M));
    connect(m_maximizeAct, &QAction::triggered, this, &MainWindow::maximize);
    this->addAction(m_maximizeAct);

    m_rulerAct = new QAction(Icons::themed("tool-measure"), tr("&Ruler"), this);
    m_rulerAct->setStatusTip(tr("Show the Ruler"));
    m_rulerAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_R));
    m_rulerAct->setCheckable(true);
    connect(m_rulerAct, &QAction::triggered, this, &MainWindow::showRuler);
    this->addAction(m_rulerAct); // add to make shortcut work if menubar is hidden

    // The dock's own toggle, so that it follows the dock however it is closed.
    m_sidePanelAct = m_sidePanel->toggleViewAction();
    m_sidePanelAct->setObjectName(QStringLiteral("sidePanelAction"));
    m_sidePanelAct->setIcon(Icons::themed("sidebar-expand-left"));
    m_sidePanelAct->setText(tr("Side &Panel"));
    m_sidePanelAct->setStatusTip(tr("Show or hide the Side Panel"));
    m_sidePanelAct->setShortcut(QKeySequence(Qt::Key_F9));
    this->addAction(m_sidePanelAct);

    m_snapToGridAct = new QAction(Icons::themed("snap-grid-guide-intersections"), tr("Snap to &Grid"), this);
    m_snapToGridAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_G));
    m_snapToGridAct->setCheckable(true);
    m_snapToGridAct->setChecked(false);
    connect(m_snapToGridAct, &QAction::triggered, this, &MainWindow::snapToGrid);
    this->addAction(m_snapToGridAct); // add to make shortcut work if menubar is hidden

    for (const PenPresets::Color &preset : PenPresets::colors()) {
        auto action = new QAction(Icons::colorSwatch(preset.color), tr(preset.name), this);
        action->setShortcut(preset.shortcut);
        action->setStatusTip(tr(preset.name));
        action->setCheckable(true);
        const QColor color = preset.color;
        connect(action, &QAction::triggered, this, [this, color] {
            setPenColor(color);
        });
        this->addAction(action); // so that its shortcut works while the menu bar and toolbars are hidden
        m_colorActions.emplace_back(color, action);
    }

    m_rotateAct = new QAction(tr("Rotate…"), this);
    m_rotateAct->setStatusTip("Rotate Selection");
    m_rotateAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Key_R));
    connect(m_rotateAct, &QAction::triggered, this, &MainWindow::rotate);
    this->addAction(m_rotateAct); // add to make shortcut work if menubar is hidden

    m_helpAct = new QAction(tr("&Help"), this);
    m_helpAct->setShortcut(QKeySequence(Qt::Key_F1));
    connect(m_helpAct, &QAction::triggered, this, &MainWindow::help);
    this->addAction(m_helpAct); // add to make shortcut work if menubar is hidden

    m_aboutAct = new QAction(tr("&About"), this);
    connect(m_aboutAct, &QAction::triggered, this, &MainWindow::about);

    m_aboutQtAct = new QAction(tr("About &Qt"), this);
    connect(m_aboutQtAct, &QAction::triggered, qApp, &QApplication::aboutQt);

    QObject::connect(m_scrollArea->verticalScrollBar(), &QAbstractSlider::valueChanged, this, &MainWindow::verticalScrolling);
}

void MainWindow::createMenus()
{
    m_fileMenu = menuBar()->addMenu(tr("&File"));
    m_fileMenu->addAction(m_newWindowAct);
    m_fileMenu->addAction(m_cloneWindowAct);
    m_fileMenu->addAction(m_closeWindowAct);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_newFileAct);
    m_fileMenu->addAction(m_openFileAct);
    m_fileMenu->addAction(m_saveFileAct);
    m_fileMenu->addAction(m_saveFileAsAct);
    m_fileMenu->addAction(m_exportPDFAct);
    m_fileMenu->addAction(m_importXournalAct);
    m_fileMenu->addAction(m_insertPdfAct);
    m_fileMenu->addAction(m_exportXournalppAct);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_exitAct);

    m_editMenu = menuBar()->addMenu(tr("&Edit"));
    m_editMenu->addAction(m_undoAct);
    m_editMenu->addAction(m_redoAct);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_deleteAct);
    m_editMenu->addAction(m_cutAct);
    m_editMenu->addAction(m_copyAct);
    m_editMenu->addAction(m_pasteAct);
    m_editMenu->addAction(m_pasteImageAct);
    m_editMenu->addAction(m_pasteTextAct);
    m_editMenu->addAction(m_saveToPanelAct);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_selectAllAct);
    m_editMenu->addAction(m_toTheBackAct);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_rotateAct);

    m_pageMenu = menuBar()->addMenu(tr("&Page"));
    m_pageMenu->addAction(m_pageAddBeforeAct);
    m_pageMenu->addAction(m_pageAddAfterAct);
    m_pageMenu->addAction(m_pageAddBeginningAct);
    m_pageMenu->addAction(m_pageAddEndAct);
    m_pageMenu->addSeparator();
    m_pageMenu->addAction(m_pageRemoveAct);
    m_pageMenu->addSeparator();
    m_pageMenu->addAction(m_pageSettingsAct);

    m_toolsMenu = menuBar()->addMenu(tr("&Tools"));
    QMenu *shapes = nullptr;
    for (const auto &[tool, action] : m_toolActions) {
        addToolAction(m_toolsMenu, shapes, tool, action);
    }
    addFillActions(shapes);
    m_toolsMenu->addSeparator();

    m_penWidthMenu = m_toolsMenu->addMenu(tr("Pen Width"));
    for (const auto &[width, action] : m_widthActions) {
        m_penWidthMenu->addAction(action);
    }
    m_penWidthMenu->addSeparator();
    m_penWidthMenu->addAction(m_pressureAct);

    m_patternMenu = m_toolsMenu->addMenu(tr("Line Pattern"));
    for (const auto &[pattern, action] : m_patternActions) {
        m_patternMenu->addAction(action);
    }

    m_toolsMenu->addSeparator();
    m_penIconMenu = m_toolsMenu->addMenu(tr("Pen Cursor"));
    for (const auto &[cursor, action] : m_cursorActions) {
        m_penIconMenu->addAction(action);
    }

    m_penButtonsMenu = m_toolsMenu->addMenu(tr("Pen Buttons"));
    m_penButtonsMenu->setObjectName(QStringLiteral("penButtonsMenu"));
    for (const auto &entry : penButtons) {
        QMenu *menu = m_penButtonsMenu->addMenu(tr(entry.name));
        QMenu *lentShapes = nullptr;
        for (const auto &[choice, action] : m_penButtonActions.at(static_cast<size_t>(entry.button))) {
            if (choice.kind == PenButtons::Action::Kind::QuickMenu) {
                menu->addSeparator(); // after the tools
            }
            if (choice.kind == PenButtons::Action::Kind::LendTool) {
                addToolAction(menu, lentShapes, choice.tool, action);
            } else {
                menu->addAction(action);
            }
        }
    }

    m_toolsMenu->addAction(m_fontAct);

    m_viewMenu = menuBar()->addMenu(tr("&View"));
    m_viewMenu->addAction(m_zoomInAct);
    m_viewMenu->addAction(m_zoomOutAct);
    m_viewMenu->addAction(m_zoomFitWidthAct);
    m_viewMenu->addAction(m_zoomFitHeightAct);
    m_viewMenu->addAction(m_realSizeAct);
    m_viewMenu->addAction(m_calibrateRealSizeAct);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_toolbarAct);
    m_viewMenu->addAction(m_statusbarAct);
    m_viewMenu->addAction(m_fullscreenAct);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_snapToGridAct);
    m_viewMenu->addAction(m_rulerAct);
    m_viewMenu->addAction(m_sidePanelAct);

    m_helpMenu = menuBar()->addMenu(tr("&Help"));
    m_helpMenu->addAction(m_helpAct);
    m_helpMenu->addAction(m_aboutAct);
    m_helpMenu->addAction(m_aboutQtAct);
}

void MainWindow::createToolBars()
{
    const QSize iconSize(24, 24);

    m_fileToolBar = addToolBar(tr("File"));
    m_fileToolBar->setObjectName("fileToolBar");
    m_fileToolBar->addAction(m_sidePanelAct);
    m_fileToolBar->addAction(m_newFileAct);
    m_fileToolBar->addAction(m_openFileAct);
    m_fileToolBar->addAction(m_saveFileAct);
    m_fileToolBar->addAction(m_exportPDFAct);
    m_fileToolBar->setIconSize(iconSize);

    m_editToolBar = addToolBar(tr("Edit"));
    m_editToolBar->setObjectName("editToolBar");
    m_editToolBar->addAction(m_deleteAct);
    m_editToolBar->addAction(m_cutAct);
    m_editToolBar->addAction(m_copyAct);
    m_editToolBar->addAction(m_pasteAct);
    m_editToolBar->addSeparator();
    m_editToolBar->addAction(m_undoAct);
    m_editToolBar->addAction(m_redoAct);
    m_editToolBar->setIconSize(iconSize);

    m_viewToolBar = addToolBar(tr("View"));
    m_viewToolBar->setObjectName("viewToolBar");
    m_viewToolBar->addAction(m_pageFirstAct);
    m_viewToolBar->addAction(m_pageUpAct);
    m_viewToolBar->addAction(m_pageDownAct);
    m_viewToolBar->addAction(m_pageLastAct);
    m_viewToolBar->addSeparator();
    m_viewToolBar->addAction(m_zoomOutAct);
    m_viewToolBar->addAction(m_zoomFitWidthAct);
    m_viewToolBar->addAction(m_zoomFitHeightAct);
    m_viewToolBar->addAction(m_zoomInAct);
    m_viewToolBar->addSeparator();
    m_viewToolBar->addAction(m_snapToGridAct);
    m_viewToolBar->addAction(m_rulerAct);
    m_viewToolBar->addSeparator();
    // A click adds a page after the current one; the arrow opens the menu with the other places.
    m_pageAddMenu = new QMenu(this);
    m_pageAddMenu->addAction(m_pageAddBeforeAct);
    m_pageAddMenu->addAction(m_pageAddAfterAct);
    m_pageAddMenu->addAction(m_pageAddBeginningAct);
    m_pageAddMenu->addAction(m_pageAddEndAct);
    m_pageAddToolButton = new DropDownButton();
    m_pageAddToolButton->setObjectName(QStringLiteral("pageAddToolButton"));
    m_pageAddToolButton->setDefaultAction(m_pageAddAct);
    m_pageAddToolButton->setMenu(m_pageAddMenu);
    m_viewToolBar->addWidget(m_pageAddToolButton);
    m_viewToolBar->addAction(m_pageRemoveAct);
    m_viewToolBar->addSeparator();
    m_viewToolBar->addAction(m_fullscreenAct);
    m_viewToolBar->setIconSize(iconSize);

    addToolBarBreak();

    m_toolsToolBar = addToolBar(tr("Tools"));
    m_toolsToolBar->setObjectName("toolsToolBar");
    m_toolsToolBar->addAction(toolAction(Widget::Tool::PEN));
    m_toolsToolBar->addAction(toolAction(Widget::Tool::HIGHLIGHTER));
    m_shapeToolButton = new DropDownButton();
    m_shapeToolButton->setObjectName(QStringLiteral("shapeToolButton"));
    for (const Widget::Tool tool : ShapeTools) {
        m_shapeToolButton->addAction(toolAction(tool));
    }
    auto fillSeparator = new QAction(m_shapeToolButton);
    fillSeparator->setSeparator(true);
    m_shapeToolButton->addAction(fillSeparator);
    m_shapeToolButton->addActions(m_fillActions);
    m_shapeToolButton->setDefaultAction(toolAction(m_chosenShape));
    m_toolsToolBar->addWidget(m_shapeToolButton);
    m_toolsToolBar->addAction(toolAction(Widget::Tool::TEXT));

    m_eraserToolButton = new DropDownButton();
    m_eraserToolButton->setObjectName(QStringLiteral("eraserToolButton"));
    m_eraserToolButton->addAction(toolAction(Widget::Tool::ERASER));
    m_eraserToolButton->addAction(toolAction(Widget::Tool::STROKE_ERASER));
    m_eraserToolButton->setDefaultAction(toolAction(Widget::Tool::ERASER));
    m_chosenEraserAct = toolAction(Widget::Tool::ERASER);
    m_toolsToolBar->addWidget(m_eraserToolButton);
    m_selectToolButton = new DropDownButton();
    m_selectToolButton->setObjectName(QStringLiteral("selectToolButton"));
    m_selectToolButton->addAction(toolAction(Widget::Tool::SELECT));
    m_selectToolButton->addAction(toolAction(Widget::Tool::RECT_SELECT));
    m_selectToolButton->setDefaultAction(toolAction(Widget::Tool::SELECT));
    m_toolsToolBar->addWidget(m_selectToolButton);
    m_toolsToolBar->addAction(toolAction(Widget::Tool::HAND));

    m_toolsToolBar->addSeparator();

    for (const PenPresets::Width &preset : PenPresets::widths()) {
        if (preset.onToolBar) {
            m_toolsToolBar->addAction(actionOf(m_widthActions, preset.width));
        }
    }
    m_toolsToolBar->addAction(m_pressureAct);

    m_toolsToolBar->addSeparator();

    // Like the eraser and select buttons: the icon chooses the line pattern chosen last, the arrow
    // opens the list. Its actions are not its default action, which would show it checked always.
    m_patternToolButton = new DropDownButton();
    m_patternToolButton->setObjectName(QStringLiteral("patternToolButton"));
    m_patternToolButton->setMenu(m_patternMenu);
    connect(m_patternToolButton, &QToolButton::clicked, this, [this] {
        if (m_chosenPatternAct) {
            m_chosenPatternAct->trigger();
        }
    });
    m_toolsToolBar->addWidget(m_patternToolButton);

    m_toolsToolBar->addSeparator();

    for (const auto &[color, action] : m_colorActions) {
        m_toolsToolBar->addAction(action);
    }
    m_toolsToolBar->setIconSize(iconSize);
}

// slots
void MainWindow::newFile()
{
    m_mainWidget->finishEditing(); // so that maybeSave() knows of the text being written
    const auto noDiscardLeft = qScopeGuard([this]() {
        m_discardAsked = false;
    });
    if (maybeSave()) {
        discardIfAsked();
        m_mainWidget->newFile();
        m_fileState.reset();
        m_autosave->documentShown();
        updateGUI();
    } else {
        // ignore
    }
}

void MainWindow::openFile()
{
    m_mainWidget->finishEditing();
    // A Discard is done only once another document takes this one's place.
    const auto noDiscardLeft = qScopeGuard([this]() {
        m_discardAsked = false;
    });
    if (!maybeSave()) {
        return;
    }

    QString dir;

    if (m_mainWidget->editor().document().path().isEmpty()) {
        dir = QDir::homePath();
    } else {
        dir = m_mainWidget->editor().document().path();
    }

    QString fileName =
        QFileDialog::getOpenFileName(this, tr("Open"), dir, tr("QInk Files and PDFs (*.qink *.moj *.pdf);;QInk Files (*.qink *.moj);;PDF Files (*.pdf)"));

    if (fileName.isNull()) {
        return;
    }

    if (MainWindow *other = windowShowing(fileName); other && other != this) {
        other->bringToFront();
        return;
    }

    if (!loadFile(fileName) && !wasCancelled()) {
        tellOpenFailed(fileName);
    }
}

QString MainWindow::askForFileName()
{
    const QInkDoc::Document &document = m_mainWidget->editor().document();
    QFileInfo proposed(
        document.fileName().isEmpty()
            ? QDir::home().filePath(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd'-Note-'HH-mm")) + QInkSuffix)
            : QDir(document.path()).filePath((document.wouldLoseBySaving() ? tr("%1 copy").arg(document.docName()) : document.docName()) + QInkSuffix));
    while (true) {
        QFileDialog dialog(this, tr("Save"), proposed.absolutePath(), tr("QInk Files (*.qink)"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setFileMode(QFileDialog::AnyFile);
        dialog.setDefaultSuffix(QStringLiteral("qink"));
        dialog.selectFile(proposed.fileName());
        if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) {
            return {};
        }
        const QString chosen = dialog.selectedFiles().constFirst();
        if (isQInkFile(chosen)) {
            return chosen;
        }
        // Not every dialog adds the suffix, and none to a name that has a dot, as "Math 1.1". The
        // dialog asked about the name without it, if about any.
        proposed.setFile(chosen + QInkSuffix);
        if (!proposed.exists()) {
            return proposed.filePath();
        }
        const auto answer = MessageBox::warning(this,
                                                tr("Save"),
                                                tr("%1 already exists.\nDo you want to replace it?").arg(proposed.fileName()),
                                                QMessageBox::Yes | QMessageBox::No,
                                                QMessageBox::No);
        if (answer == QMessageBox::Yes) {
            return proposed.filePath();
        }
    }
}

bool MainWindow::saveAs(const QString &fileName, SaveWait wait)
{
    m_mainWidget->finishEditing(); // the text being written and the selection go into the file
    QInkDoc::Document &document = m_mainWidget->editor().document();
    if (!m_autosave->isSaving()) {
        m_goodFile = document.fileName();
    }
    // Named after the file at once, as Save will write there again; given back if it fails.
    document.setFileName(fileName);
    m_autosave->save(fileName);
    setTitle();
    if (wait == SaveWait::No) {
        return true;
    }
    waitForSaves();
    return m_lastSaveOk;
}

void MainWindow::waitForSaves()
{
    m_autosave->finishSaves();
}

void MainWindow::saveFinished(const QString &fileName,
                              bool ok,
                              bool shown,
                              bool cancelled,
                              const std::optional<QInkDoc::Recovery::FileState> &state,
                              bool outOfMemory)
{
    m_lastSaveOk = ok;
    if (shown && ok) {
        m_goodFile = fileName;
        m_fileState = state;
        m_mainWidget->editor().document().savedAsOwn(); // the file holds what the window does
        forgetRestored();
    } else if (shown && !m_autosave->isSaving()) {
        // A later save that worked named it; the last one failed or was cancelled: the name before
        // them all.
        m_mainWidget->editor().document().setFileName(m_goodFile);
    }
    if (!ok && !cancelled) {
        m_saveWarnings << (outOfMemory ? tr("There is not enough memory to save %1. Close other documents or programs, then save again.")
                                       : tr("Couldn't save %1."))
                              .arg(QDir::toNativeSeparators(fileName));
        showSaveWarnings();
    }
    setTitle();
    modified();
}

void MainWindow::showSaveWarnings()
{
    // Not while the pen is down: the box would take the rest of the stroke.
    if (m_saveWarnings.isEmpty() || m_mainWidget->gestureUnderWay()) {
        return;
    }
    // Open, not run: the window goes on while it shows.
    auto box = new MessageBox(QMessageBox::Warning, tr("Save"), m_saveWarnings.join(QLatin1Char('\n')), QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    m_saveWarnings.clear();
    box->open();
}

void MainWindow::showCopyWarning()
{
    // Not while the pen is down, and not over a question being answered: at the next chance then.
    if (m_copyWarning.isEmpty() || m_mainWidget->gestureUnderWay() || QApplication::activeModalWidget()) {
        return;
    }
    m_copyFailureShown = true;
    auto box = new MessageBox(QMessageBox::Warning,
                              tr("Unsaved Work"),
                              tr("%1.\n\nIf QInk closes unexpectedly, changes you have not saved are lost. Save often until the status bar "
                                 "no longer says \"No recovery copy\".")
                                  .arg(m_copyWarning),
                              QMessageBox::Ok,
                              this);
    box->setObjectName(QStringLiteral("noRecoveryCopy"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    m_copyWarning.clear();
    box->open();
}

bool MainWindow::saveFileAs(SaveWait wait)
{
    const QString fileName = askForFileName();
    return !fileName.isEmpty() && saveAs(fileName, wait);
}

bool MainWindow::saveFile(SaveWait wait)
{
    const QString fileName = m_mainWidget->editor().document().fileName();
    // A .moj file is only read: Save asks for a .qink, as there may be another of its name.
    if (!isQInkFile(fileName)) {
        return saveFileAs(wait);
    }
    // Nor is a file saved over that holds more than the window: what this version does not know, or
    // what is left of a damaged picture, would be gone. Once a save of its own is under way, Save goes
    // there.
    if (m_mainWidget->editor().document().wouldLoseBySaving() && !m_autosave->isSaving()) {
        return saveFileAs(wait);
    }
    if (fileChangedOnDisk()) {
        MessageBox box(QMessageBox::Warning,
                       tr("File Changed"),
                       tr("%1 has changed since it was opened or saved in this window: another window, program or computer saved it.\n"
                          "Overwriting it loses those changes.")
                           .arg(QDir::toNativeSeparators(fileName)),
                       QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
                       this);
        box.button(QMessageBox::Yes)->setText(tr("Overwrite"));
        box.button(QMessageBox::No)->setText(tr("Save As…"));
        box.setDefaultButton(QMessageBox::No);
        box.setEscapeButton(QMessageBox::Cancel);
        const int answer = box.exec();
        if (answer == QMessageBox::No) {
            return saveFileAs(wait);
        }
        if (answer != QMessageBox::Yes) {
            return false;
        }
    }
    return saveAs(fileName, wait);
}

bool MainWindow::fileChangedOnDisk()
{
    // A save under way checked before it started, and its file is new.
    if (m_autosave->isSaving()) {
        return false;
    }
    const std::optional<QInkDoc::Recovery::FileState> now = QInkDoc::Recovery::fileState(m_mainWidget->editor().document().fileName());
    if (!now || now == m_fileState) {
        return false; // gone, there is nothing to lose
    }
    // Only its time is new, as after a sync tool or a copy put it back: what it holds decides.
    if (m_fileState && now->size == m_fileState->size && m_autosave->fileHoldsWhatItDid(*m_fileState)) {
        return false;
    }
    return true;
}

void MainWindow::exportPDF()
{
    m_mainWidget->finishEditing();
    const QString fileName = QFileDialog::getSaveFileName(this, tr("Export PDF"), exportFileName(), tr("Adobe PDF files (*.pdf)"));
    if (fileName.isNull()) {
        return;
    }
    exportPdfTo(fileName);
}

QString MainWindow::exportFileName() const
{
    const QInkDoc::Document &document = m_mainWidget->editor().document();
    if (!document.docName().isEmpty()) {
        const QString fileName = document.path() + QLatin1Char('/') + document.docName() + QStringLiteral(".pdf");
        // Saved under the name of a PDF it shows, beside it: never over that PDF.
        // The file is read once, and only if it is as large as a PDF the document shows.
        const QFileInfo existing(fileName);
        std::optional<QString> existingEntry;
        for (const QInkDoc::Page &page : document.pages) {
            if (!page.hasPdf() || !existing.isFile() || existing.size() != page.pdf()->data.size()) {
                continue;
            }
            if (!existingEntry) {
                QFile file(fileName);
                existingEntry = file.open(QIODevice::ReadOnly) ? QInkDoc::pdfEntryName(file.readAll()) : QString();
            }
            if (*existingEntry == page.pdf()->entryName) {
                return document.path() + QLatin1Char('/') + tr("%1 annotated").arg(document.docName()) + QStringLiteral(".pdf");
            }
        }
        return fileName;
    }
    // Never saved: beside the PDF it shows, but never over it (the user may choose that).
    for (const QInkDoc::Page &page : document.pages) {
        if (page.hasPdf() && !page.pdf()->originalName.isEmpty()) {
            const QFileInfo pdf(page.pdf()->originalName);
            return pdf.absolutePath() + QLatin1Char('/') + tr("%1 annotated").arg(pdf.completeBaseName()) + QStringLiteral(".pdf");
        }
    }
    return QDir::homePath();
}

bool MainWindow::exportPdfTo(const QString &fileName)
{
    m_cancelled = false;
    m_mainWidget->finishEditing();
    // Written on a thread from a copy, which shares the window's pages (ADR 0040).
    const QInkDoc::Document document = m_mainWidget->snapshot();
    QString error;
    const bool written = readInBackground(
        QFileInfo(fileName).fileName(),
        [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
            return QInkDoc::PdfExport::write(document, fileName, &error, &progress);
        },
        BackgroundOpen::Purpose::Export);
    if (!written) {
        // Cancelled, or refused while another file is read: nothing more to say.
        if (!m_cancelled) {
            MessageBox::warning(this, tr("Export PDF"), tr("Could not export %1.\n%2").arg(QDir::toNativeSeparators(fileName), error));
        }
        return false;
    }
    return true;
}

void MainWindow::importXournal()
{
    m_mainWidget->finishEditing();
    const auto noDiscardLeft = qScopeGuard([this]() {
        m_discardAsked = false;
    });
    if (!maybeSave()) {
        return;
    }

    const QString dir = m_mainWidget->editor().document().path().isEmpty() ? QDir::homePath() : m_mainWidget->editor().document().path();
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Import Xournal++ or Xournal File"), dir, tr("Xournal++ and Xournal Files (*.xopp *.xoj)"));
    if (fileName.isNull()) {
        return;
    }

    QInkDoc::Document openDocument;
    QInkDoc::XoppLosses losses;
    const bool xopp = QFileInfo(fileName).suffix().compare(u"xopp", Qt::CaseInsensitive) == 0;
    m_cancelled = false;
    const bool loaded = readInBackground(QFileInfo(fileName).fileName(), [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
        return xopp ? QInkDoc::loadXopp(openDocument, fileName, losses, prompt, &progress) : openDocument.loadXOJ(fileName, &progress);
    });
    if (loaded) {
        showDocument(std::move(openDocument), losses);
    } else if (!wasCancelled()) {
        tellOpenFailed(fileName);
    }
}

void MainWindow::insertPdfFile()
{
    m_mainWidget->finishEditing();
    const QString dir = m_mainWidget->editor().document().path().isEmpty() ? QDir::homePath() : m_mainWidget->editor().document().path();
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Insert PDF"), dir, tr("PDF Files (*.pdf)"));
    if (fileName.isNull()) {
        return;
    }
    if (!insertPdf(fileName) && !wasCancelled()) {
        MessageBox::warning(this, tr("Insert PDF"), tr("%1 could not be read.").arg(QDir::toNativeSeparators(fileName)));
    }
}

namespace
{

// Pages showing each page of a PDF just opened, at its size.
std::vector<QInkDoc::Page> pagesOf(const QInkDoc::Pdf::OpenedFile &opened)
{
    std::vector<QInkDoc::Page> pages;
    for (size_t i = 0; i < opened.pageSizes.size(); ++i) {
        QInkDoc::Page page;
        page.setWidth(std::clamp(opened.pageSizes[i].width(), QInkDoc::Page::MinSide, QInkDoc::Page::MaxSide));
        page.setHeight(std::clamp(opened.pageSizes[i].height(), QInkDoc::Page::MinSide, QInkDoc::Page::MaxSide));
        page.setPdf(opened.source, static_cast<int>(i));
        page.clearDirtyRect();
        pages.push_back(std::move(page));
    }
    return pages;
}

}

bool MainWindow::isPdfTooLarge(const QInkDoc::Pdf::OpenedFile &opened, const QString &fileName)
{
    constexpr qreal Rounding = 0.5; // of a size given in another unit
    const bool tooLarge = std::any_of(opened.pageSizes.begin(), opened.pageSizes.end(), [](QSizeF size) {
        return std::max(size.width(), size.height()) > QInkDoc::Page::MaxSide + Rounding;
    });
    if (tooLarge) {
        MessageBox::warning(this,
                            tr("Page Too Large"),
                            tr("%1 has a page longer or wider than 5 m (200 inches), which is more than a page may be.").arg(QFileInfo(fileName).fileName()));
        m_cancelled = true;
    }
    return tooLarge;
}

bool MainWindow::insertPdf(const QString &fileName)
{
    m_cancelled = false;
    m_mainWidget->finishEditing();
    QInkDoc::Pdf::OpenedFile opened;
    if (!readInBackground(QFileInfo(fileName).fileName(),
                          [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
                              if (!QInkDoc::SizeLimit::Gate(&progress).allow({0, QFileInfo(fileName).size()})) {
                                  return false;
                              }
                              opened = QInkDoc::Pdf::openFile(fileName, prompt, &progress);
                              return opened.source != nullptr;
                          })
        || isPdfTooLarge(opened, fileName)) {
        return false;
    }
    QInkDoc::Editor &editor = m_mainWidget->editor();
    const size_t first = std::min(m_mainWidget->currentPage() + 1, editor.document().pages.size());
    std::vector<QInkDoc::Page> pages = pagesOf(opened);
    editor.undoStack().beginMacro(tr("Insert PDF"));
    for (size_t i = 0; i < pages.size(); ++i) {
        editor.undoStack().push(new InsertPageCommand(&editor, first + i, pages[i]));
    }
    editor.undoStack().endMacro();
    m_mainWidget->scrollDocumentToPageNum(first);
    return true;
}

MainWindow *MainWindow::windowShowing(const QString &fileName)
{
    const QFileInfo file(fileName);
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        auto *window = qobject_cast<MainWindow *>(widget);
        if (!window || !window->isVisible()) {
            continue;
        }
        const QString shown = window->m_mainWidget->editor().document().fileName();
        if (!shown.isEmpty() && QFileInfo(shown) == file) { // the same file, also through a link
            return window;
        }
    }
    return nullptr;
}

void MainWindow::bringToFront()
{
    setWindowState(windowState() & ~Qt::WindowMinimized);
    raise();
    activateWindow();
}

void MainWindow::openFromSystem(const QString &fileName)
{
    if (reading()) {
        QTimer::singleShot(100, qApp, [fileName] {
            openFromSystem(fileName);
        });
        return;
    }
    if (MainWindow *shown = windowShowing(fileName)) {
        shown->bringToFront();
        return;
    }
    auto window = std::make_unique<MainWindow>();
    // Shown first, so that what opening the file asks has a window to belong to.
    window->show();
    if (window->loadFile(fileName)) {
        window->updateGUI();
        if (auto app = dynamic_cast<TabletApplication *>(qApp)) {
            app->addWindow(window.get());
        }
        window.release(); // deleted once closed
    } else if (!window->wasCancelled()) {
        window->tellOpenFailed(fileName);
    }
}

void MainWindow::openFiles(MainWindow *first, const QStringList &fileNames)
{
    const auto *app = dynamic_cast<TabletApplication *>(qApp);
    for (const QString &fileName : fileNames) {
        if (app && app->windows().empty()) {
            return; // closed while a file was read: QInk ends
        }
        if (!first->isVisible() || !first->isFresh()) {
            openFromSystem(fileName);
        } else if (first->loadFile(fileName)) {
            first->updateGUI();
        } else if (!first->wasCancelled()) {
            first->tellOpenFailed(fileName);
        }
    }
}

void MainWindow::tellOpenFailed(const QString &fileName)
{
    const QFileInfo file(fileName);
    const QStringList known = {QStringLiteral("qink"), QStringLiteral("moj"), QStringLiteral("pdf"), QStringLiteral("xopp"), QStringLiteral("xoj")};
    QString why;
    if (!file.exists()) {
        why = tr("There is no such file.");
    } else if (file.isDir()) {
        why = tr("It is a folder.");
    } else if (!known.contains(file.suffix(), Qt::CaseInsensitive)) {
        why = tr("QInk opens .qink, .moj and .pdf files, and imports .xopp and .xoj files.");
    } else if (QFile content(fileName); !content.open(QIODevice::ReadOnly)) {
        why = content.errorString();
    } else {
        why = tr("It is damaged, or not the kind of file its name says.");
    }
    MessageBox::warning(this, tr("Open File"), tr("%1 could not be opened.\n%2").arg(QDir::toNativeSeparators(fileName), why));
}

bool MainWindow::wasCancelled() const
{
    return m_cancelled;
}

namespace
{

// While a file is read, QInk's windows take no input: what is done in them meanwhile could be lost
// to the file, or start reading another. The progress dialog, the prompts and their popups are
// windows of their own, and take theirs.
class InputWhileReading : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Shortcut:
            // Sent to the action, whose parents lead to its window.
            for (QObject *object = watched; object; object = object->parent()) {
                if (qobject_cast<MainWindow *>(object)) {
                    return true;
                }
            }
            return false;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::ShortcutOverride:
        case QEvent::TabletPress:
        case QEvent::TabletMove:
        case QEvent::TabletRelease:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::ContextMenu:
        case QEvent::DragEnter:
        case QEvent::DragMove:
        case QEvent::Drop:
        case QEvent::NativeGesture: {
            auto *widget = qobject_cast<QWidget *>(watched);
            return widget && qobject_cast<MainWindow *>(widget->window());
        }
        default:
            return false;
        }
    }
};

}

int MainWindow::s_reading = 0;

bool MainWindow::reading()
{
    return s_reading > 0;
}

bool MainWindow::readInBackground(const QString &name, const BackgroundOpen::Read &read, BackgroundOpen::Purpose purpose)
{
    if (reading()) {
        // One file at a time: read inside another's reading, it would end before it.
        m_cancelled = true;
        return false;
    }
    InputWhileReading noInput;
    qApp->installEventFilter(&noInput);
    BackgroundOpen opening(this, name, purpose);
    m_opening = &opening;
    ++s_reading;
    const bool done = opening.run(passwordPrompt(), read);
    --s_reading;
    m_opening = nullptr;
    qApp->removeEventFilter(&noInput);
    if (m_closeWhenRead) {
        m_closeWhenRead = false;
        QTimer::singleShot(0, this, &QWidget::close);
    }
    if (purpose == BackgroundOpen::Purpose::Open && opening.progress().stoppedForSize && opening.progress().measured) {
        // Not opened, and said why here: no other message follows.
        const QLocale locale;
        MessageBox box(
            QMessageBox::Warning,
            tr("Document Too Large"),
            tr("%1 needs about %2 of memory; this computer has %3. It was not opened, and the file is unchanged.")
                .arg(name, locale.formattedDataSize(opening.progress().measured->needed()), locale.formattedDataSize(QInkDoc::SizeLimit::machineMemory())),
            QMessageBox::Ok,
            this);
        // Named, as macOS shows no title.
        box.setObjectName(QStringLiteral("documentTooLarge"));
        box.exec();
        m_cancelled = true;
        return false;
    }
    if (opening.cancelled()) {
        m_cancelled = true;
        return false;
    }
    if (opening.outOfMemory()) {
        // Said here as well.
        MessageBox box(QMessageBox::Warning,
                       tr("Not Enough Memory"),
                       (purpose == BackgroundOpen::Purpose::Open
                            ? tr("There is not enough memory to open %1. The file is unchanged. Close other documents or programs, then try again.")
                            : tr("There is not enough memory to export %1. It was not written. Close other documents or programs, then try again."))
                           .arg(name),
                       QMessageBox::Ok,
                       this);
        box.setObjectName(QStringLiteral("notEnoughMemory")); // macOS shows no title
        box.exec();
        m_cancelled = true;
        return false;
    }
    return done;
}

void MainWindow::setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt)
{
    m_passwordPrompt = std::move(prompt);
}

QInkDoc::Pdf::PasswordPrompt MainWindow::passwordPrompt()
{
    return [this](const QString &pdfName, bool retry) -> std::optional<QByteArray> {
        std::optional<QByteArray> password = m_passwordPrompt ? m_passwordPrompt(pdfName, retry) : std::nullopt;
        if (!password) {
            m_cancelled = true;
        }
        return password;
    };
}

bool MainWindow::exportXournalpp()
{
    QString fileName = QDir::homePath();
    if (!m_mainWidget->editor().document().docName().isEmpty()) {
        fileName = m_mainWidget->editor().document().path() + QLatin1Char('/') + m_mainWidget->editor().document().docName() + QStringLiteral(".xopp");
    }
    fileName = QFileDialog::getSaveFileName(this, tr("Export Xournal++ File"), fileName, tr("Xournal++ Files (*.xopp)"));
    if (fileName.isNull()) {
        return false;
    }
    if (QFileInfo(fileName).suffix().isEmpty()) {
        fileName.append(QStringLiteral(".xopp"));
    }

    return exportXournalppTo(fileName);
}

bool MainWindow::exportXournalppTo(const QString &fileName)
{
    m_cancelled = false;
    m_mainWidget->finishEditing();
    // Written on a thread from a copy, which shares the window's pages (ADR 0040).
    QInkDoc::Document document = m_mainWidget->snapshot();
    const QString name = QFileInfo(fileName).fileName();
    QInkDoc::XoppLosses losses;
    std::optional<QInkDoc::SizeLimit::Size> tooLarge;
    bool written = readInBackground(
        name,
        [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
            progress.stopIfTooLargeToOpen = true;
            const bool saved = QInkDoc::saveXopp(document, fileName, losses, &progress);
            if (!saved && progress.stoppedForSize && progress.measured) {
                tooLarge = progress.measured;
            }
            return saved;
        },
        BackgroundOpen::Purpose::Export);
    // Asked here, on the main thread, once the thread has ended.
    if (!written && tooLarge) {
        const QLocale locale;
        MessageBox box(QMessageBox::Warning,
                       tr("Export Very Large Document"),
                       tr("%1 will need at least %2 of memory to open; this computer has %3, so QInk will not be able to open it here. Save it anyway?")
                           .arg(name, locale.formattedDataSize(tooLarge->needed()), locale.formattedDataSize(QInkDoc::SizeLimit::machineMemory())),
                       QMessageBox::Save | QMessageBox::Cancel,
                       this);
        box.setDefaultButton(QMessageBox::Save);
        box.setObjectName(QStringLiteral("exportVeryLargeDocument"));
        if (box.exec() != QMessageBox::Save) {
            return false;
        }
        losses.clear();
        written = readInBackground(
            name,
            [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
                return QInkDoc::saveXopp(document, fileName, losses, &progress);
            },
            BackgroundOpen::Purpose::Export);
    }
    if (!written && m_cancelled) {
        return false; // cancelled, or refused while another file is read: nothing more to say
    }
    if (!written) {
        MessageBox::warning(this, tr("Export Xournal++ File"), tr("Couldn't write %1.").arg(QDir::toNativeSeparators(fileName)));
        return false;
    }
    tellXoppLosses(tr("Exported with changes"), tr("Xournal++ cannot show some of this document as it is:"), losses);
    return true;
}

QString MainWindow::xoppLossMessage(const QInkDoc::XoppLosses &losses)
{
    using QInkDoc::XoppLoss;
    QStringList lines;
    for (XoppLoss loss : losses) {
        switch (loss) {
        case XoppLoss::PdfBackground:
            lines.append(tr("PDF backgrounds: the PDF was not found where the file names it nor beside it, so those pages are blank."));
            break;
        case XoppLoss::ImageBackground:
            lines.append(tr("Picture backgrounds: those pages are blank."));
            break;
        case XoppLoss::MergedLayers:
            lines.append(tr("Layers: merged into one on each page."));
            break;
        case XoppLoss::Audio:
            lines.append(tr("Audio recordings: left out."));
            break;
        case XoppLoss::LatexPicture:
            lines.append(tr("LaTeX formulas: imported as pictures, without their LaTeX."));
            break;
        case XoppLoss::LatexLeftOut:
            lines.append(tr("LaTeX formulas stored as PDF: left out."));
            break;
        case XoppLoss::ImageLeftOut:
            lines.append(tr("Images QInk cannot read or draw: left out."));
            break;
        case XoppLoss::UprightText:
            lines.append(tr("Rotated or stretched text: saved upright."));
            break;
        case XoppLoss::TextStyle:
            lines.append(tr("Underlined, struck out or stretched text, and unusual weights: saved without them."));
            break;
        case XoppLoss::SeeThroughColor:
            lines.append(tr("See-through colors: strokes saved as see-through as Xournal++'s highlighter, texts and pages opaque."));
            break;
        case XoppLoss::PdfAsPicture:
            lines.append(tr("Pages of a second PDF: saved as pictures, as Xournal++ shows one PDF a document."));
            break;
        case XoppLoss::ControlCharacters:
            lines.append(tr("Control characters in texts: left out, or made line breaks."));
            break;
        case XoppLoss::PdfUnreadable:
            lines.append(tr("PDF backgrounds: the PDF could not be read, or lacks those pages, so those pages are blank."));
            break;
        case XoppLoss::PdfNotTaken:
            lines.append(tr("PDF backgrounds: the PDF in another folder was not used, so those pages are blank."));
            break;
        case XoppLoss::Repaired:
            lines.append(tr("Damaged parts: numbers that make no sense, or pages longer than 5 m, were put right or left out."));
            break;
        case XoppLoss::ImageMadeSmaller:
            lines.append(tr("Very large images: made smaller."));
            break;
        }
    }
    return lines.join(QLatin1Char('\n'));
}

void MainWindow::tellXoppLosses(const QString &title, const QString &intro, const QInkDoc::XoppLosses &losses)
{
    const QString message = xoppLossMessage(losses);
    if (!message.isEmpty()) {
        MessageBox::information(this, title, intro + QStringLiteral("\n\n") + message);
    }
}

void MainWindow::zoomIn()
{
    m_mainWidget->zoomIn();
}

void MainWindow::zoomOut()
{
    m_mainWidget->zoomOut();
}

void MainWindow::zoomFitWidth()
{
    m_mainWidget->zoomFitWidth();
}

void MainWindow::zoomFitHeight()
{
    m_mainWidget->zoomFitHeight();
}

void MainWindow::zoomRealSize()
{
    m_mainWidget->zoomTo(m_realSizeZoom);
}

void MainWindow::followScreen(QScreen *screen)
{
    disconnect(m_screenDensity);
    if (screen) {
        m_screenDensity = connect(screen, &QScreen::physicalDotsPerInchChanged, this, &MainWindow::updateRealSize);
    }
    updateRealSize();
}

void MainWindow::updateRealSize()
{
    m_realSizeZoom = RealSize::zoomFor(screen());
    // Real size can always be reached, even above the usual largest zoom.
    m_mainWidget->setMaxZoom(std::max(MAX_ZOOM, m_realSizeZoom));
    updatePageStatus();
}

void MainWindow::calibrateRealSize()
{
    auto dialog = new RealSizeDialog(screen(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // Every window on the screen shows its zoom by the new calibration; pages keep their size.
    connect(dialog, &QDialog::accepted, this, [] {
        forEachWindow([](MainWindow &window) {
            window.updateRealSize();
        });
    });
    dialog->open();
}

void MainWindow::undo()
{
    m_mainWidget->undo();
}

void MainWindow::redo()
{
    m_mainWidget->redo();
}

void MainWindow::copy()
{
    m_mainWidget->copy();
}

void MainWindow::cut()
{
    m_mainWidget->cut();
}

void MainWindow::paste()
{
    m_mainWidget->paste();
}

void MainWindow::deleteSlot()
{
    m_mainWidget->deleteSlot();
}

void MainWindow::letGoSelection()
{
    m_mainWidget->letGoSelection();
}

void MainWindow::setTool(Widget::Tool tool)
{
    m_mainWidget->setCurrentTool(tool);
    // The eraser and select buttons show the eraser and the select tool chosen last.
    if (tool == Widget::Tool::ERASER || tool == Widget::Tool::STROKE_ERASER) {
        m_chosenEraserAct = toolAction(tool);
    }
    if (tool == Widget::Tool::SELECT || tool == Widget::Tool::RECT_SELECT) {
        m_selectToolButton->setDefaultAction(toolAction(tool));
    }
    if (isShape(tool)) {
        m_chosenShape = tool;
        m_shapeToolButton->setDefaultAction(toolAction(tool));
    }
    updateToolActions(); // the eraser button, also where the canvas did not change its tool
}

QAction *MainWindow::toolAction(Widget::Tool tool) const
{
    return actionOf(m_toolActions, tool);
}

MainWindow::QuickMenuActions MainWindow::quickMenuActions() const
{
    return {m_undoAct, m_redoAct, m_cutAct, m_copyAct, m_pasteAct, m_deleteAct, m_snapToGridAct, m_fullscreenAct, m_pressureAct};
}

void MainWindow::font()
{
    bool ok;
    QFont font = QFontDialog::getFont(&ok, m_mainWidget->penStyle().font, this);
    if (ok) {
        m_mainWidget->setPenFont(font);
    }
}

void MainWindow::modified()
{
    updateSavedStatus();
    updatePageActions();
}

void MainWindow::updatePageActions()
{
    // Widget::pageRemove() keeps the last page, so the button would do nothing.
    m_pageRemoveAct->setEnabled(m_mainWidget->editor().document().pages.size() > 1);
    updatePageStatus();
}

void MainWindow::quickmenu(QPointF pos)
{
    m_mainWidget->disableInput();
    // A popup of this window (an xdg_popup on Wayland), with its Pen button under the pen. Its
    // position is given relative to the canvas, which Wayland compositors can place exactly,
    // unlike the global cursor position.
    auto quickMenu = new QuickMenu(this);
    quickMenu->setupSignalsAndSlots(this);
    quickMenu->setAttribute(Qt::WA_DeleteOnClose);
    // Lay it out now, as showing it would, so that it is placed at its final size: the style can
    // make it larger than designed (on Windows it is).
    quickMenu->ensurePolished();
    quickMenu->layout()->activate();
    // Its contents, not its frame (popups have none, but a platform could add one).
    const QPoint pen = m_mainWidget->toGlobal(pos.toPoint()).toPoint();
    QRect menu(pen - quickMenu->anchor(), quickMenu->size());
    // Whole on the screen: a Wayland compositor sees to that itself, and only it knows where the
    // window is; elsewhere a popup shows where it is put.
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        const QScreen *under = QGuiApplication::screenAt(pen);
        const QRect area = (under ? under : screen())->availableGeometry();
        menu.moveLeft(std::max(area.left(), std::min(menu.left(), area.right() + 1 - menu.width())));
        menu.moveTop(std::max(area.top(), std::min(menu.top(), area.bottom() + 1 - menu.height())));
    }
    quickMenu->setGeometry(menu);
    quickMenu->show();
}

void MainWindow::quickmenuClose()
{
    m_mainWidget->enableInput();
}

void MainWindow::setPenColor(const QColor &color)
{
    m_mainWidget->setPenColor(color);
}

void MainWindow::help()
{
    // Shows the manual bundled in the resources (docs/QInkDoc.html), so it matches this
    // version and works offline. One window, kept open next to the document while drawing.
    if (!m_helpDialog) {
        m_helpDialog = new QDialog(this);
        m_helpDialog->setWindowTitle(tr("QInk %1 Help").arg(QStringLiteral(DISPLAY_VERSION)));
        m_helpDialog->setAttribute(Qt::WA_DeleteOnClose);
        auto browser = new HelpBrowser(m_helpDialog);
        browser->setOpenExternalLinks(true);
        browser->setSource(QUrl("qrc:/documentation/QInkDoc.html"));
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Close, m_helpDialog);
        connect(buttons, &QDialogButtonBox::rejected, m_helpDialog, &QDialog::close);
        auto layout = new QVBoxLayout(m_helpDialog);
        layout->addWidget(browser);
        layout->addWidget(buttons);
        m_helpDialog->resize(760, 700);
    }
    m_helpDialog->show();
    m_helpDialog->raise();
    m_helpDialog->activateWindow();
}

void MainWindow::about()
{
    QMessageBox msgBox(this);
    msgBox.setWindowTitle(tr("About QInk"));
    msgBox.setTextFormat(Qt::RichText); // this is what makes the links clickable
    const auto link = [](const QString &url) {
        return QStringLiteral("<a href='%1'>%1</a>").arg(url);
    };
    const auto line = [](const QString &name, const QString &licence) {
        return QStringLiteral("<br/>%1 (%2)").arg(name, licence);
    };
    // Whose work QInk is made of, as their licences ask (NOTICE.txt). poppler and Qt by the version
    // in use, which is the system's where QInk came from a distribution.
    const QString aboutText = QStringLiteral("<center><b>QInk %1</b><br/>").arg(QStringLiteral(DISPLAY_VERSION)) + link(QStringLiteral(PRODUCT_URL))
        + QStringLiteral("<br/><br/>") + tr("Copyright © 2026 Majd Abu Diab") + QStringLiteral("<br/>")
        + tr("Based on MrWriter, copyright © 2015–2021 Thomas Leitz and contributors") + QStringLiteral("<br/><br/>")
        + tr("Free software under the GNU General Public License, version 3 or later:") + QStringLiteral("<br/>")
        + link(QStringLiteral("https://www.gnu.org/licenses/gpl-3.0.html")) + QStringLiteral("<br/><br/>") + tr("Made with:")
        + line(QStringLiteral("Qt ") + QString::fromLatin1(qVersion()), QStringLiteral("LGPL 3"))
        + line(QStringLiteral("poppler ") + QInkDoc::Pdf::libraryVersion(), QStringLiteral("GPL 2, GPL 3"))
        + line(QStringLiteral("qpdf"), QStringLiteral("Apache 2.0")) + line(QStringLiteral("libzip"), QStringLiteral("BSD"))
        + line(QStringLiteral("zlib"), QStringLiteral("zlib")) + line(tr("Icons of KDE's Breeze"), QStringLiteral("LGPL 3")) + QStringLiteral("</center>");
    msgBox.setText(aboutText);
    msgBox.setStandardButtons(QMessageBox::Ok);
    msgBox.setIconPixmap(QIcon(":/QInk.png").pixmap(QSize(100, 100)));
    msgBox.exec();
}

void MainWindow::toolbar()
{
    const bool shown = m_toolbarAct->isChecked(); // each toolbar shown or hidden sets it anew
    for (QToolBar *toolBar : toolBars()) {
        toolBar->setVisible(shown);
    }
}

std::array<QToolBar *, 4> MainWindow::toolBars() const
{
    return {m_fileToolBar, m_editToolBar, m_viewToolBar, m_toolsToolBar};
}

void MainWindow::updateToolbarAction()
{
    const std::array<QToolBar *, 4> all = toolBars();
    m_toolbarAct->setChecked(std::any_of(all.begin(), all.end(), [](const QToolBar *toolBar) {
        return !toolBar->isHidden();
    }));
}

void MainWindow::statusbar()
{
    bool vis;
    if (m_statusbarAct->isChecked()) {
        vis = true;
    } else {
        vis = false;
    }
    statusBar()->setVisible(vis);
}

void MainWindow::fullscreen()
{
    if (!isFullScreen()) {
        showFullScreen();
        menuBar()->hide();
        m_fullscreenAct->setChecked(true);
    } else {
        showNormal();
        menuBar()->show();
        m_fullscreenAct->setChecked(false);
    }
}

void MainWindow::showRuler()
{
    m_mainWidget->setRulerShown(m_rulerAct->isChecked());
}

void MainWindow::snapToGrid()
{
    m_mainWidget->toggleSnapToGrid();
    m_snapToGridAct->setChecked(m_mainWidget->snappingToGrid());
}

void MainWindow::verticalScrolling()
{
    updatePageStatus();
    m_mainWidget->updateAllPageBuffers();
}

void MainWindow::updatePageStatus()
{
    size_t pageNum = m_mainWidget->currentPage();

    if (pageNum == m_mainWidget->editor().document().pages.size() - 1) {
        m_pageDownAct->setIcon(Icons::bundled("go-down-add-page"));
        m_pageDownAct->setText(tr("Page Down (Add Page)"));
        m_pageDownAct->setStatusTip(tr("Page Down (add Page)"));
    } else {
        m_pageDownAct->setIcon(Icons::themed("go-down"));
        m_pageDownAct->setText(tr("Page Down"));
        m_pageDownAct->setStatusTip(tr("Page Down"));
    }

    size_t Npages = m_mainWidget->editor().document().pages.size();

    const QInkDoc::Page &page = m_mainWidget->editor().document().pages.at(pageNum);
    m_pageList->setCurrentPage(pageNum);
    m_pageStatus.setText(tr("Page %1 / %2 · %3 · %4%")
                             .arg(pageNum + 1)
                             .arg(Npages)
                             .arg(StatusText::paperName(QSizeF(page.width(), page.height())))
                             .arg(qRound(m_mainWidget->zoom() / m_realSizeZoom * 100)));
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_scrollArea->viewport() && event->type() == QEvent::Resize) {
        updatePageStatus();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showEvent(QShowEvent *event)
{
    qCDebug(lcUi) << "Main window shown";
    QMainWindow::showEvent(event);
    // A new window fits the page's width; shown again, as after being minimized, it keeps its zoom.
    if (!m_shownBefore) {
        m_shownBefore = true;
        m_mainWidget->zoomFitWidth();
    }
    // On another screen the page keeps its size there; the zoom shown is of that screen's real size.
    connect(windowHandle(), &QWindow::screenChanged, this, &MainWindow::followScreen, Qt::UniqueConnection);
    followScreen(windowHandle()->screen());
    updateToolbarAction(); // as the toolbars were restored
}

void MainWindow::applyButtonAction(PenButtons::Button button, const PenButtons::Action &action)
{
    m_mainWidget->setButtonAction(button, action);
    checkCurrent(m_penButtonActions.at(static_cast<size_t>(button)), action);
}

void MainWindow::applyShapeFill(int fill)
{
    // A value no choice has is no fill.
    QAction *chosen = m_fillActions.front();
    for (QAction *action : std::as_const(m_fillActions)) {
        if (action->data().toInt() == fill) {
            chosen = action;
        }
    }
    chosen->setChecked(true);
    m_mainWidget->setShapeFill(chosen->data().toInt());
    updateToolStatus();
}

void MainWindow::applyPenCursor(Widget::Cursor cursor)
{
    m_mainWidget->setPenCursor(cursor);
    checkCurrent(m_cursorActions, m_mainWidget->penCursor());
}

void MainWindow::applyPressure(bool enabled)
{
    m_mainWidget->setPressureEnabled(enabled);
    m_pressureAct->setChecked(enabled);
    updateToolStatus();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_opening) {
        // Closed once the file is no longer being read: the reading cannot be left behind.
        m_opening->cancel();
        m_closeWhenRead = true;
        event->ignore();
        return;
    }
    m_mainWidget->finishEditing();
    if (std::exchange(m_askedToQuit, false) || maybeSave()) {
        discardIfAsked();
        m_autosave->stop();
        event->accept();
        saveMyGeometry();
        saveMyState();
        // QInk's TabletApplication keeps a list of its windows (other applications, such as
        // the tests', don't).
        if (auto myApp = dynamic_cast<TabletApplication *>(qApp)) {
            myApp->windowClosed(this);
        }
    } else {
        event->ignore();
    }
}

bool MainWindow::maybeSave()
{
    m_discardAsked = false;
    // Ctrl+S just before: its outcome decides whether there is anything to ask.
    waitForSaves();
    if (m_mainWidget->editor().isModified()) {
        QMessageBox::StandardButton ret;
        const QString name = m_mainWidget->editor().document().docName();
        ret = MessageBox::warning(this,
                                  tr("Unsaved Changes"),
                                  (name.isEmpty() ? tr("This document is not saved.") : tr("“%1” has changes that are not saved.").arg(name))
                                      + QLatin1Char('\n') + tr("Do you want to save it?"),
                                  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (ret == QMessageBox::Save) {
            return saveFile(SaveWait::Yes);
        } else if (ret != QMessageBox::Discard) {
            return false; // cancelled, or closed without an answer as the system ends QInk
        }
        // Done once the document goes: until then it may stay, as when opening is cancelled.
        m_discardAsked = true;
    }
    return true;
}

bool MainWindow::askToQuit()
{
    m_askedToQuit = false;
    if (m_opening) {
        return close(); // which stops the opening, and closes the window once it has
    }
    m_mainWidget->finishEditing();
    if (m_mainWidget->editor().isModified()) {
        bringToFront(); // it is this one that asks
    }
    m_askedToQuit = maybeSave();
    return m_askedToQuit;
}

void MainWindow::stayOpen()
{
    m_askedToQuit = false;
    m_discardAsked = false;
}

void MainWindow::discardIfAsked()
{
    if (m_discardAsked) {
        m_discardAsked = false;
        m_autosave->discard();
        // No copy of the window's own holds it yet: kept as any discarded copy is.
        if (m_restored) {
            QInkDoc::Recovery::discardLeftover(QInkDoc::Recovery::defaultFolder(), *m_restored);
        }
        forgetRestored();
    }
}

void MainWindow::forgetRestored()
{
    if (m_restored) {
        QInkDoc::Recovery::removeLeftover(*m_restored);
        m_restored.reset();
    }
}

void MainWindow::updateGUI()
{
    updatePageActions();
    updatePenActions();
    updateToolActions();
    updateEditActions();

    m_fullscreenAct->setChecked(isFullScreen());
    m_statusbarAct->setChecked(statusBar()->isVisible());
    m_snapToGridAct->setChecked(m_mainWidget->snappingToGrid());
    m_statusStatus.setText(m_mainWidget->statusText());

    verticalScrolling();
    setTitle();
}

void MainWindow::updateToolActions()
{
    const Widget::Tool currentTool = m_mainWidget->currentTool();
    checkCurrent(m_toolActions, currentTool);
    QAction *shownEraserAct = currentTool == Widget::Tool::ERASER || currentTool == Widget::Tool::STROKE_ERASER ? toolAction(currentTool) : m_chosenEraserAct;
    if (m_eraserToolButton->defaultAction() != shownEraserAct) {
        m_eraserToolButton->setDefaultAction(shownEraserAct);
    }
    updateToolStatus();
}

void MainWindow::updatePenActions()
{
    const PenStyle pen = m_mainWidget->penStyle();
    checkCurrent(m_colorActions, pen.color);
    checkCurrent(m_widthActions, pen.width);
    checkCurrent(m_patternActions, pen.pattern);
    checkCurrent(m_cursorActions, m_mainWidget->penCursor());
    if (QAction *patternAction = actionOf(m_patternActions, pen.pattern)) {
        m_chosenPatternAct = patternAction;
        m_patternToolButton->setIcon(patternAction->icon());
        m_patternToolButton->setToolTip(patternAction->text());
    }

    updateToolStatus();
}

void MainWindow::updateToolStatus()
{
    const Widget::Tool tool = m_mainWidget->chosenTool();
    const PenStyle pen = m_mainWidget->penStyle();
    const QAction *action = toolAction(tool);
    m_toolStatus.setText(action ? action->text() : QString());
    if (pen.color != m_colorShown || m_colorStatus.pixmap().isNull()) {
        QPixmap swatch(16, 16);
        swatch.fill(pen.color);
        m_colorStatus.setPixmap(swatch);
        m_colorShown = pen.color;
    }
    m_colorStatus.setVisible(StatusText::usesColor(tool));
    m_toolDetailStatus.setText(StatusText::toolDetails(tool, pen, m_mainWidget->pressureEnabled()));
}

bool MainWindow::hasUnsavedWork() const
{
    return m_mainWidget->editor().isModified() || m_mainWidget->hasUnsavedText();
}

bool MainWindow::isFresh() const
{
    return m_mainWidget->editor().document().docName().isEmpty() && !hasUnsavedWork();
}

void MainWindow::updateSavedStatus()
{
    const bool unsaved = hasUnsavedWork();
    setWindowModified(unsaved);
    m_copyStatus.setVisible(m_copiesFail && unsaved);
    // Saved where it has a file; an untitled document with nothing to keep is new.
    if (m_autosave && m_autosave->isSaving()) {
        m_savedStatus.setText(tr("Saving…"));
    } else if (unsaved) {
        m_savedStatus.setText(tr("Unsaved"));
    } else if (m_mainWidget->editor().document().docName().isEmpty()) {
        m_savedStatus.setText(tr("New"));
    } else {
        m_savedStatus.setText(tr("Saved"));
    }
}

void MainWindow::updateEditActions()
{
    const bool selected = m_mainWidget->currentState() == Widget::State::SELECTED;
    for (QAction *action : {m_cutAct, m_copyAct, m_deleteAct, m_toTheBackAct, m_rotateAct, m_saveToPanelAct}) {
        action->setEnabled(selected);
    }
    const QMimeData *copied = QGuiApplication::clipboard()->mimeData();
    m_pasteAct->setEnabled(!Widget::clipboard().empty() || (copied && copied->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime))));
}

void MainWindow::rotate()
{
    if (m_mainWidget->currentState() != Widget::State::SELECTED) {
        return;
    }
    bool ok = false;
    const qreal angle = QInputDialog::getDouble(this, tr("Rotate"), tr("Degrees:"), 0, -2147483647, 2147483647, 10, &ok);
    if (ok) {
        m_mainWidget->rotateSelection(angle);
    }
}

void MainWindow::newWindow()
{
    MainWindow *window = new MainWindow();
    if (auto app = dynamic_cast<TabletApplication *>(qApp)) {
        app->addWindow(window);
    }
    window->show();
}

void MainWindow::cloneWindow()
{
    MainWindow *window = new MainWindow();
    window->m_mainWidget->cloneFrom(*m_mainWidget);

    window->show();

    window->m_mainWidget->zoomTo(m_mainWidget->zoom()); // a window shown first fits the page's width
    window->m_scrollArea->verticalScrollBar()->setValue(m_scrollArea->verticalScrollBar()->value());
    window->m_scrollArea->horizontalScrollBar()->setValue(m_scrollArea->horizontalScrollBar()->value());

    window->m_mainWidget->update();
    window->updateGUI();
    window->modified(); // a copy with content is unsaved
    window->m_autosave->documentShown();

    if (auto app = dynamic_cast<TabletApplication *>(qApp)) {
        app->addWindow(window);
    }
}

void MainWindow::maximize()
{
    showMaximized();
}

bool MainWindow::loadFile(const QString &fileName)
{
    m_cancelled = false;
    const QString folder = QInkDoc::Recovery::defaultFolder();
    std::optional<QInkDoc::Recovery::Leftover> leftover = QInkDoc::Recovery::leftoverFor(folder, fileName);
    if (leftover && !(leftover->claim = QInkDoc::Recovery::claimLeftover(*leftover))) {
        leftover.reset(); // taken by another QInk just now
    }
    if (leftover) {
        const QString when = QLocale().toString(leftover->info.written.toLocalTime(), QLocale::ShortFormat);
        MessageBox box(QMessageBox::Question,
                       tr("Unsaved Changes"),
                       tr("QInk has unsaved changes to this file from %1. Open them?").arg(when),
                       QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
                       this);
        box.setDefaultButton(QMessageBox::Yes);
        box.button(QMessageBox::No)->setText(tr("Discard Them"));
        box.button(QMessageBox::Cancel)->setText(tr("Keep for Later"));
        box.setEscapeButton(QMessageBox::Cancel);
        const int answer = box.exec();
        if (answer == QMessageBox::Yes) {
            if (restore(*leftover)) {
                return true;
            }
            if (m_cancelled) {
                return false; // the older saved file is not what was asked for; the copy is kept
            }
            MessageBox::warning(this,
                                tr("Unsaved Changes"),
                                tr("The unsaved changes could not be opened. They are kept in %1.").arg(QDir::toNativeSeparators(folder)));
        } else if (answer == QMessageBox::No) {
            QInkDoc::Recovery::discardLeftover(folder, *leftover);
        }
        leftover.reset(); // let go of: kept for later, or gone
    }
    // Read into a document of its own, so that a file that cannot be read changes nothing.
    QInkDoc::Document document;
    // Before it is read: a change made meanwhile is noticed when saving.
    const std::optional<QInkDoc::Recovery::FileState> state = QInkDoc::Recovery::fileState(fileName);
    QInkDoc::XoppLosses losses;
    const QString suffix = QFileInfo(fileName).suffix();
    const bool pdf = suffix.compare(u"pdf", Qt::CaseInsensitive) == 0;
    QInkDoc::Pdf::OpenedFile opened;
    const bool loaded = readInBackground(QFileInfo(fileName).fileName(), [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
        if (isQInkFile(fileName) || isMrWriterFile(fileName)) {
            return document.loadQInk(fileName, prompt, &progress);
        }
        if (suffix.compare(u"xoj", Qt::CaseInsensitive) == 0) {
            return document.loadXOJ(fileName, &progress);
        }
        if (suffix.compare(u"xopp", Qt::CaseInsensitive) == 0) {
            return QInkDoc::loadXopp(document, fileName, losses, prompt, &progress);
        }
        if (pdf) {
            if (!QInkDoc::SizeLimit::Gate(&progress).allow({0, QFileInfo(fileName).size()})) {
                return false;
            }
            opened = QInkDoc::Pdf::openFile(fileName, prompt, &progress);
            return opened.source != nullptr;
        }
        return false;
    });
    if (!loaded) {
        if (document.needsNewerVersion()) {
            MessageBox::warning(this,
                                tr("Newer Document Version"),
                                tr("%1 was saved by a newer version of QInk and can only be opened with that version or a later one. "
                                   "The file is unchanged.")
                                    .arg(QFileInfo(fileName).fileName()));
            m_cancelled = true; // said why here: no other message follows
        }
        return false;
    }
    if (pdf) {
        if (isPdfTooLarge(opened, fileName)) {
            return false;
        }
        // A new document to write on, never saved: Save asks where.
        document.pages = QInkDoc::PageList(pagesOf(opened));
        document.setDocumentChanged(true);
        showDocument(std::move(document), losses);
        return true;
    }
    if (QInkDoc::Recovery::isInFolder(folder, fileName)) {
        // A copy of unsaved work, kept or discarded: QInk deletes those, so it is no place to save
        // to. As a copy restored whose file is gone: Save asks where.
        document.setFileName(QString());
        document.setDocumentChanged(true);
        showDocument(std::move(document), losses);
        return true;
    }
    showDocument(std::move(document), losses, fileName, state);
    return true;
}

bool MainWindow::restore(const QInkDoc::Recovery::Leftover &leftover)
{
    QInkDoc::Document document;
    const QString name = leftover.info.docName.isEmpty() ? tr("Untitled") : leftover.info.docName;
    if (!readInBackground(name, [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
            return document.loadQInk(leftover.copyPath, prompt, &progress);
        })) {
        return false;
    }
    const QString &original = leftover.info.original;
    const std::optional<QInkDoc::Recovery::Fingerprint> now = QInkDoc::Recovery::fingerprint(original);
    const bool fileAsItWas = now && now == leftover.info.fingerprint;
    // Imported from a Xournal file, it had no name of its own, and has none now.
    const bool itsOwnFile = fileAsItWas && (isQInkFile(original) || isMrWriterFile(original));
    document.setFileName(itsOwnFile ? original : QString());
    document.setDocumentChanged(true);
    document.setFromNewerVersion(document.isFromNewerVersion() || leftover.info.fromNewerVersion);
    discardIfAsked(); // the document before, and the copy it was restored from
    // Removed once the window's own copy holds it, or it is saved or discarded; meanwhile claimed,
    // so that no QInk offers it again.
    m_restored = leftover;
    if (!m_restored->claim) {
        m_restored->claim = QInkDoc::Recovery::claimLeftover(leftover);
    }
    showDocument(std::move(document), {}, fileAsItWas ? original : QString(), itsOwnFile ? std::optional(now->state()) : std::nullopt);
    m_restoredStamp = m_autosave->askedStamp();
    return true;
}

void MainWindow::offerRecovery(MainWindow *first)
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    QInkDoc::Recovery::prune(folder, QDateTime::currentDateTimeUtc());
    std::vector<QInkDoc::Recovery::Leftover> leftovers = QInkDoc::Recovery::leftovers(folder);
    // Claimed until answered: a QInk started meanwhile does not offer them too.
    std::erase_if(leftovers, [](QInkDoc::Recovery::Leftover &leftover) {
        leftover.claim = QInkDoc::Recovery::claimLeftover(leftover);
        return leftover.claim == nullptr;
    });
    if (leftovers.empty()) {
        return;
    }
    RecoveryDialog dialog(folder, std::move(leftovers), first);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    bool firstFree = first->isFresh();
    QStringList unreadable;
    for (const QInkDoc::Recovery::Leftover &leftover : dialog.toRestore()) {
        if (!QFile::exists(leftover.copyPath)) {
            continue; // an older QInk, which claims nothing, restored it meanwhile
        }
        if (firstFree) {
            first->m_cancelled = false;
            if (first->restore(leftover)) {
                firstFree = false;
                first->updateGUI();
                continue;
            }
            if (first->m_cancelled) {
                continue; // kept for later: a password not given, or a Cancel
            }
        }
        auto window = std::make_unique<MainWindow>();
        window->show();
        if (!window->restore(leftover)) {
            if (!window->m_cancelled) {
                unreadable << (leftover.info.docName.isEmpty() ? tr("Untitled") : leftover.info.docName);
            }
            continue; // the window goes
        }
        window->updateGUI();
        if (auto app = dynamic_cast<TabletApplication *>(qApp)) {
            app->addWindow(window.get());
        }
        window.release(); // deleted once closed
    }
    if (!unreadable.isEmpty()) {
        MessageBox::warning(
            first,
            tr("Unsaved Work"),
            tr("These could not be opened. They are kept in %1:\n%2").arg(QDir::toNativeSeparators(folder), unreadable.join(QLatin1Char('\n'))));
    }
}

void MainWindow::showDocument(QInkDoc::Document document,
                              const QInkDoc::XoppLosses &losses,
                              const QString &file,
                              const std::optional<QInkDoc::Recovery::FileState> &state)
{
    discardIfAsked();
    const bool fromNewerVersion = document.isFromNewerVersion();
    const std::vector<size_t> unreadable = document.pagesWithUnreadablePictures();
    const bool damaged = document.hasDamagedPicture();
    const bool repaired = document.wasRepaired();
    m_mainWidget->setDocument(std::move(document));
    m_fileState = state;
    m_autosave->documentShown(file);
    setTitle();
    modified();
    if (fromNewerVersion) {
        warnAboutNewerVersion();
    }
    if (!unreadable.empty()) {
        warnAboutUnreadablePictures(unreadable, damaged);
    }
    if (repaired) {
        warnAboutRepairs();
    }
    tellXoppLosses(tr("Imported with changes"), tr("Some of this Xournal++ document could not be imported as it was:"), losses);
}

void MainWindow::warnAboutNewerVersion()
{
    MessageBox::warning(this,
                        tr("Newer Document Version"),
                        tr("This file was saved by a newer version of QInk, or holds something this version does not know. "
                           "Parts of it may not be shown, and a file saved by this version will not have them. "
                           "So that the file keeps them, Save asks for another name."));
}

void MainWindow::warnAboutRepairs()
{
    MessageBox::warning(this,
                        tr("File Repaired"),
                        tr("Parts of this file could not be used, such as numbers that make no sense or a page longer than 5 m. "
                           "They were put right or left out. So that the file stays as it is, Save asks for another name."));
}

void MainWindow::warnAboutUnreadablePictures(const std::vector<size_t> &pages, bool damaged)
{
    constexpr size_t MostNamed = 10;
    QStringList numbers;
    for (size_t i = 0; i < std::min(pages.size(), MostNamed); ++i) {
        numbers << QString::number(pages[i]);
    }
    QString list = numbers.join(QStringLiteral(", "));
    if (pages.size() > MostNamed) {
        list += QStringLiteral(", …");
    }
    MessageBox::warning(this,
                        tr("Pictures Not Shown"),
                        tr("Pictures on these pages cannot be shown: %1. They are missing, damaged, or of a kind or size QInk does not read. "
                           "Crossed frames are in their places.")
                                .arg(list)
                            + u' '
                            + (damaged ? tr("So that the file keeps what is left of them, Save asks for another name.")
                                       : tr("What the file holds of them stays in it when you save.")));
}

void MainWindow::showPictureUnreadable(const QString &name)
{
    MessageBox::warning(this,
                        tr("Picture Not Added"),
                        name.isEmpty() ? tr("The picture could not be read.") : tr("%1 could not be read as a picture.").arg(name));
}

void MainWindow::showPictureMadeSmaller(QSize from, QSize to)
{
    const QLocale locale;
    MessageBox::information(this,
                            tr("Picture Made Smaller"),
                            tr("The picture is larger than QInk keeps, so it was made smaller: from %1 × %2 to %3 × %4 pixels.")
                                .arg(locale.toString(from.width()), locale.toString(from.height()), locale.toString(to.width()), locale.toString(to.height())));
}

Widget::Tool MainWindow::currentTool()
{
    return m_mainWidget->currentTool();
}

QColor MainWindow::currentColor()
{
    return m_mainWidget->penStyle().color;
}

bool MainWindow::snappingToGrid()
{
    return m_mainWidget->snappingToGrid();
}

void MainWindow::pageSettings()
{
    pageSettingsOf(m_mainWidget->currentPage());
}

void MainWindow::showPageMenu(size_t pageNum, QPoint globalPos)
{
    const size_t pageCount = m_mainWidget->editor().document().pages.size();
    if (pageNum >= pageCount) {
        return;
    }
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("pageMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // Each acts on the page when chosen, unless the page is gone by then.
    const auto add = [this, menu, pageNum](const QString &text, auto act) {
        QAction *action = menu->addAction(text);
        connect(action, &QAction::triggered, this, [this, pageNum, act] {
            if (pageNum < m_mainWidget->editor().document().pages.size()) {
                act(pageNum);
            }
        });
        return action;
    };
    Widget *canvas = m_mainWidget;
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

void MainWindow::showSavedMenu(const QString &id, QPoint globalPos)
{
    if (!m_store.find(id)) {
        return;
    }
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("savedMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // Each acts on the drawing when chosen, unless it is gone by then.
    connect(menu->addAction(tr("Copy")), &QAction::triggered, this, [this, id] {
        if (const Snippet *snippet = m_store.find(id)) {
            m_mainWidget->copyElements(snippet->elements);
        }
    });
    connect(menu->addAction(tr("Delete…")), &QAction::triggered, this, [this, id] {
        if (!m_store.find(id)) {
            return;
        }
        const auto answer = QMessageBox::question(this, tr("Delete Saved Drawing"), tr("Delete this saved drawing? This cannot be undone."));
        if (answer == QMessageBox::Yes) {
            m_store.remove(id);
        }
    });
    menu->popup(globalPos);
}

void MainWindow::savedDragStarted(const QString &id, QPoint globalPos)
{
    const Snippet *snippet = m_store.find(id);
    if (!snippet) {
        return;
    }
    // As large as it lands on the page, but no larger than the window.
    const QRectF box = SavedList::box(snippet->elements);
    qreal zoom = m_mainWidget->zoom();
    if (!box.isEmpty()) {
        zoom = std::min({zoom, width() / box.width(), height() / box.height()});
    }
    m_dragPicture->showAt(SavedList::picture(snippet->elements, zoom, devicePixelRatioF()), mapFromGlobal(globalPos));
}

void MainWindow::savedDropped(const QString &id, QPoint globalPos)
{
    m_dragPicture->hide();
    const Snippet *snippet = m_store.find(id);
    QWidget *view = m_scrollArea->viewport();
    if (snippet && view->rect().contains(view->mapFromGlobal(globalPos))) {
        m_mainWidget->pasteSelectionAt(snippet->elements, m_mainWidget->fromGlobal(QPointF(globalPos)));
    }
}

void MainWindow::selectionDragMoved(QPoint globalPos, QRect seen)
{
    // The picture stays where the selection is seen, its middle where the visible part's is.
    const QRect inWindow = seen & QRect(mapToGlobal(QPoint()), size());
    const QPoint pictureAt = mapFromGlobal(inWindow.isEmpty() ? globalPos : inWindow.center());
    if (!m_selectionDragged) {
        m_selectionDragged = true;
        const QInkDoc::Selection &selection = m_mainWidget->editor().selection();
        const QRectF box = SavedList::box(selection);
        qreal zoom = m_mainWidget->zoom();
        if (!box.isEmpty()) {
            zoom = std::min({zoom, width() / box.width(), height() / box.height()});
        }
        m_dragPicture->showAt(SavedList::picture(selection, zoom, devicePixelRatioF()), pictureAt);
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

void MainWindow::selectionDragEnded(QPoint globalPos, QRect seen)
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

void MainWindow::endSelectionDrag()
{
    m_selectionDragged = false;
    m_tabSwitchTimer.stop();
    m_dragPicture->hide();
}

bool MainWindow::keepSelection()
{
    if (!m_store.add(m_mainWidget->editor().selection())) {
        statusBar()->showMessage(tr("Could not save the drawing"), StatusMessageMilliseconds);
        return false;
    }
    return true;
}

void MainWindow::saveToSidePanel()
{
    if (m_mainWidget->currentState() != Widget::State::SELECTED || !keepSelection()) {
        return;
    }
    m_sidePanel->show();
    m_sidePanel->raise();
    m_sidePanel->tabs()->setCurrentWidget(m_savedArea);
}

void MainWindow::pageSettingsOf(size_t pageNum)
{
    m_mainWidget->finishEditing();
    qreal width = m_mainWidget->editor().document().pages[pageNum].width();
    qreal height = m_mainWidget->editor().document().pages[pageNum].height();
    const QInkDoc::Page &page = m_mainWidget->editor().document().pages[pageNum];
    PageSettingsDialog pageDialog(QSizeF(width, height), page.backgroundColor(), page.background(), this);
    pageDialog.setPdfPage(page.hasPdf());
    pageDialog.setWindowModality(Qt::WindowModal);
    if (pageDialog.exec() == QDialog::Accepted) {
        if (pageDialog.currentPageSize.isValid()) {
            qCDebug(lcUi) << "Page settings accepted: size" << pageDialog.currentPageSize << "background" << pageDialog.backgroundColor << "paper"
                          << pageDialog.background().styleName() << pageDialog.background().configString() << "all pages" << pageDialog.applyToAllPages();
            QInkDoc::Editor &editor = m_mainWidget->editor();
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

void MainWindow::saveMyState()
{
    AppSettings settings;
    settings.beginGroup("MainWindow");
    settings.setValue("windowState", saveState());
    settings.setValue("sidePanelTab", m_sidePanel->tabs()->currentIndex());
    settings.endGroup();
}

void MainWindow::loadMyState()
{
    AppSettings settings;
    restoreState(settings.value("MainWindow/windowState").toByteArray());
    m_sidePanel->tabs()->setCurrentIndex(settings.value("MainWindow/sidePanelTab", 0).toInt());
}

void MainWindow::saveMyGeometry()
{
    AppSettings settings;
    settings.beginGroup("MainWindow");
    settings.setValue("geometry", saveGeometry());
    settings.endGroup();
}

void MainWindow::loadMyGeometry()
{
    AppSettings settings;
    restoreGeometry(settings.value("MainWindow/geometry").toByteArray());
}

void MainWindow::exit()
{
    static_cast<TabletApplication *>(qApp)->exit();
}
