// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFontDialog>
#include <QInputDialog>
#include <QLineF>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <memory>

#include "app/appsettings.h"
#include "app/canvas/realsize.h"
#include "app/canvas/widget.h"
#include "app/input/tabletapplication.h"
#include "app/panels/listgesture.h"
#include "app/ui/autosave.h"
#include "app/ui/documentsession.h"
#include "app/ui/helpbrowser.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "app/ui/plaintext.h"
#include "app/ui/quickmenu.h"
#include "app/ui/realsizedialog.h"
#include "app/ui/recoverydialog.h"
#include "app/ui/statustext.h"
#include "app/ui/windowactions.h"
#include "core/editing/commands.h"
#include "core/formats/pdfreader.h"
#include "core/formats/recovery.h"
#include "core/logging.h"
#include "version.h"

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
    m_scrollArea->viewport()->installEventFilter(this);
    m_realSizeZoom = RealSize::zoomFor(screen());
    m_mainWidget->setMaxZoom(std::max(MAX_ZOOM, m_realSizeZoom));

    // The side panel: hidden until opened, on the left unless the user moved it.
    m_sidePanel = new SidePanel(this);
    m_pageList = new PageList(m_mainWidget->editor());
    m_sidePanel->addTab(m_pageList, tr("Pages"));
    connect(m_pageList, &PageList::pageMenuRequested, this, &MainWindow::showPageMenu);
    m_savedList = new SavedList(m_store);
    m_savedArea = m_sidePanel->addTab(m_savedList, tr("Saved"));
    connect(m_savedList, &SavedList::itemMenuRequested, this, &MainWindow::showSavedMenu);
    // Both lists draw thumbnails only while the canvas is not busy.
    for (PanelList *list : std::initializer_list<PanelList *>{m_pageList, m_savedList}) {
        list->setCanvasBusy([this] {
            return m_mainWidget->busy();
        });
    }
    m_dragPicture = new DragPicture(this);
    m_mainWidget->setDropArea(m_savedArea->viewport());
    connect(m_savedList, &SavedList::itemDragStarted, this, &MainWindow::savedDragStarted);
    connect(m_savedList, &SavedList::itemDragMoved, this, [this](QPoint globalPos) {
        m_dragPicture->moveTo(mapFromGlobal(globalPos));
    });
    connect(m_savedList, &SavedList::itemDropped, this, &MainWindow::savedDropped);
    connect(m_savedList, &SavedList::itemDragCancelled, m_dragPicture, &QWidget::hide);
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

    connectCanvas();
    // What another QInk copies can be pasted here too.
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::updateEditActions);

    m_actions = new WindowActions(*this, *m_sidePanel);
    connect(m_actions, &WindowActions::toolDetailsChanged, this, &MainWindow::updateToolStatus);
    m_actions->applyPenCursor(static_cast<Widget::Cursor>(AppSettings().value(QStringLiteral("cursorIcon")).toInt()));
    loadMyState(); // where the user left the toolbars
    // Each can also be hidden alone, by the toolbars' own menu.
    for (QToolBar *toolBar : m_actions->toolBars()) {
        connect(toolBar, &QToolBar::visibilityChanged, m_actions, &WindowActions::updateToolbarAction);
    }

    // Made after the connections above, so that on a change of the canvas the window shows it first.
    // Until then nothing may ask for the saved status, which is the session's.
    m_session = new DocumentSession(*m_mainWidget, *this);
    connect(m_session, &DocumentSession::nameChanged, this, &MainWindow::setTitle);
    connect(m_session, &DocumentSession::modified, this, &MainWindow::modified);
    connect(m_session, &DocumentSession::documentReplaced, this, &MainWindow::updateGUI);
    m_session->setShownElsewhere([this](const QString &fileName) {
        MainWindow *other = windowShowing(fileName);
        if (!other || other == this) {
            return false;
        }
        other->bringToFront();
        return true;
    });
    // A failed copy is told by a sign in the status bar for as long as copies fail.
    connect(m_session, &DocumentSession::copyFailed, this, [this](const QString &message) {
        m_copyStatus.setToolTip(message);
        updateSavedStatus();
    });
    connect(m_session, &DocumentSession::copyWritten, this, &MainWindow::updateSavedStatus);
    m_session->documentShown();

    updateGUI();
}

void MainWindow::connectCanvas()
{
    // Each change of the canvas updates what shows it.
    connect(m_mainWidget, &Widget::toolChanged, this, &MainWindow::updateToolActions);
    connect(m_mainWidget, &Widget::penChanged, this, &MainWindow::updatePenActions);
    connect(m_mainWidget, &Widget::stateChanged, this, &MainWindow::updateEditActions);
    connect(m_mainWidget, &Widget::clipboardChanged, this, &MainWindow::updateEditActions);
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
        m_actions->showRulerShown(shown);
    });

    connect(m_pageList, &PageList::pageClicked, m_mainWidget, &Widget::scrollDocumentToPageNum);
    connect(m_pageList, &PageList::pageMoveRequested, m_mainWidget, &Widget::movePage);
    // The lists of the side panel draw what waited for the canvas.
    for (PanelList *list : std::initializer_list<PanelList *>{m_pageList, m_savedList}) {
        for (auto signal : {&Widget::settled, &Widget::stateChanged, &Widget::zoomSettled}) {
            connect(m_mainWidget, signal, list, &PanelList::canvasSettled);
        }
    }
    connect(m_mainWidget, &Widget::selectionDragMoved, this, &MainWindow::selectionDragMoved);
    connect(m_mainWidget, &Widget::selectionDragEnded, this, &MainWindow::selectionDragEnded);
    connect(m_mainWidget, &Widget::selectionDragCancelled, this, &MainWindow::endSelectionDrag);

    connect(m_mainWidget, &Widget::zoomChanged, this, &MainWindow::updatePageStatus);
    connect(m_mainWidget, &Widget::unsavedTextChanged, this, &MainWindow::updateSavedStatus);
    connect(m_scrollArea->verticalScrollBar(), &QAbstractSlider::valueChanged, this, &MainWindow::verticalScrolling);
}

MainWindow::~MainWindow()
{
    // Hidden as it goes, the canvas would end a gesture and tell a window that is half gone.
    m_mainWidget->finishEditing();
}

QList<MainWindow *> MainWindow::all()
{
    QList<MainWindow *> windows;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto *window = qobject_cast<MainWindow *>(widget)) {
            windows.append(window);
        }
    }
    return windows;
}

Widget &MainWindow::canvas() const
{
    return *m_mainWidget;
}

DocumentSession &MainWindow::session()
{
    return *m_session;
}

WindowActions &MainWindow::windowActions()
{
    return *m_actions;
}

Autosave &MainWindow::autosave()
{
    return m_session->autosave();
}

void MainWindow::changeEvent(QEvent *event)
{
    // Away from the window: whatever was changed is kept now.
    if (m_session && event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        m_session->autosave().windowLeft();
    }
    QMainWindow::changeEvent(event);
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

// slots

void MainWindow::newFile()
{
    m_session->newFile();
}

void MainWindow::openFile()
{
    m_session->openFile();
}

bool MainWindow::loadFile(const QString &fileName)
{
    return m_session->loadFile(fileName);
}

bool MainWindow::insertPdf(const QString &fileName)
{
    return m_session->insertPdf(fileName);
}

bool MainWindow::restore(const QInkDoc::Recovery::Leftover &leftover)
{
    return m_session->restore(leftover);
}

bool MainWindow::wasCancelled() const
{
    return m_session->wasCancelled();
}

void MainWindow::setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt)
{
    m_session->setPasswordPrompt(std::move(prompt));
}

QString MainWindow::xoppLossMessage(const QInkDoc::XoppLosses &losses)
{
    return DocumentSession::xoppLossMessage(losses);
}

QString MainWindow::exportFileName() const
{
    return m_session->exportFileName();
}

bool MainWindow::exportPdfTo(const QString &fileName)
{
    return m_session->exportPdfTo(fileName);
}

bool MainWindow::exportXournalppTo(const QString &fileName)
{
    return m_session->exportXournalppTo(fileName);
}

bool MainWindow::saveAs(const QString &fileName, SaveWait wait)
{
    return m_session->saveAs(fileName, wait);
}

void MainWindow::waitForSaves()
{
    m_session->waitForSaves();
}

bool MainWindow::saveFileAs(SaveWait wait)
{
    return m_session->saveFileAs(wait);
}

bool MainWindow::saveFile(SaveWait wait)
{
    return m_session->saveFile(wait);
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
    if (DocumentSession::anyReading()) {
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
        window->m_session->tellOpenFailed(fileName);
    }
}

void MainWindow::openFiles(MainWindow *first, const QStringList &fileNames)
{
    const auto *app = dynamic_cast<TabletApplication *>(qApp);
    for (const QString &fileName : fileNames) {
        if (app && app->windows().empty()) {
            return; // closed while a file was read: QInk ends
        }
        if (!first->isVisible() || !first->m_session->isFresh()) {
            openFromSystem(fileName);
        } else if (first->loadFile(fileName)) {
            first->updateGUI();
        } else if (!first->wasCancelled()) {
            first->m_session->tellOpenFailed(fileName);
        }
    }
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
        for (MainWindow *window : all()) {
            window->updateRealSize();
        }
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
    m_actions->toolChosen(tool);
    updateToolActions(); // the eraser button, also where the canvas did not change its tool
}

QAction *MainWindow::toolAction(Widget::Tool tool) const
{
    return m_actions->toolAction(tool);
}

MainWindow::QuickMenuActions MainWindow::quickMenuActions() const
{
    return m_actions->quickMenuActions();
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
    m_actions->updatePageRemoveAction();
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

void MainWindow::fullscreen()
{
    if (!isFullScreen()) {
        showFullScreen();
        menuBar()->hide();
        m_actions->showFullscreen(true);
    } else {
        showNormal();
        menuBar()->show();
        m_actions->showFullscreen(false);
    }
}

void MainWindow::snapToGrid()
{
    m_actions->snapToGrid();
}

void MainWindow::verticalScrolling()
{
    updatePageStatus();
    m_mainWidget->updateAllPageBuffers();
}

void MainWindow::updatePageStatus()
{
    size_t pageNum = m_mainWidget->currentPage();

    m_actions->updatePageDownAction();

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
    m_actions->updateToolbarAction(); // as the toolbars were restored
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_session->isReading()) {
        // Closed once the file is no longer being read: the reading cannot be left behind.
        m_session->closeOnceRead();
        event->ignore();
        return;
    }
    m_mainWidget->finishEditing();
    if (std::exchange(m_askedToQuit, false) || m_session->maybeSave()) {
        m_session->discardIfAsked();
        m_session->autosave().stop();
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

bool MainWindow::askToQuit()
{
    m_askedToQuit = false;
    if (m_session->isReading()) {
        return close(); // which stops the opening, and closes the window once it has
    }
    m_mainWidget->finishEditing();
    if (m_mainWidget->editor().isModified()) {
        bringToFront(); // it is this one that asks
    }
    m_askedToQuit = m_session->maybeSave();
    return m_askedToQuit;
}

void MainWindow::stayOpen()
{
    m_askedToQuit = false;
    m_session->forgetDiscard();
}

void MainWindow::updateGUI()
{
    updatePageActions();
    updatePenActions();
    updateToolActions();
    updateEditActions();

    m_actions->updateViewActions();
    m_statusStatus.setText(m_mainWidget->statusText());

    verticalScrolling();
    setTitle();
}

void MainWindow::updateToolActions()
{
    m_actions->updateToolActions();
    updateToolStatus();
}

void MainWindow::updatePenActions()
{
    m_actions->updatePenActions();
    updateToolStatus();
}

void MainWindow::updateEditActions()
{
    m_actions->updateEditActions();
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

void MainWindow::updateSavedStatus()
{
    const bool unsaved = m_session->hasUnsavedWork();
    setWindowModified(unsaved);
    m_copyStatus.setVisible(m_session->copiesFail() && unsaved);
    // Saved where it has a file; an untitled document with nothing to keep is new.
    if (m_session->isSaving()) {
        m_savedStatus.setText(tr("Saving…"));
    } else if (unsaved) {
        m_savedStatus.setText(tr("Unsaved"));
    } else if (m_mainWidget->editor().document().docName().isEmpty()) {
        m_savedStatus.setText(tr("New"));
    } else {
        m_savedStatus.setText(tr("Saved"));
    }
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
    window->m_session->documentShown();

    if (auto app = dynamic_cast<TabletApplication *>(qApp)) {
        app->addWindow(window);
    }
}

void MainWindow::maximize()
{
    showMaximized();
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
    bool firstFree = first->m_session->isFresh();
    QStringList unreadable;
    for (const QInkDoc::Recovery::Leftover &leftover : dialog.toRestore()) {
        if (!QFile::exists(leftover.copyPath)) {
            continue; // an older QInk, which claims nothing, restored it meanwhile
        }
        if (firstFree) {
            first->m_session->forgetCancel();
            if (first->restore(leftover)) {
                firstFree = false;
                first->updateGUI();
                continue;
            }
            if (first->wasCancelled()) {
                continue; // kept for later: a password not given, or a Cancel
            }
        }
        auto window = std::make_unique<MainWindow>();
        window->show();
        if (!window->restore(leftover)) {
            if (!window->wasCancelled()) {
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
