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
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <memory>

#include "app/appsettings.h"
#include "app/canvas/realsize.h"
#include "app/canvas/widget.h"
#include "app/input/tabletapplication.h"
#include "app/panels/sidepanel.h"
#include "app/ui/autosave.h"
#include "app/ui/documentsession.h"
#include "app/ui/documenttabs.h"
#include "app/ui/helpbrowser.h"
#include "app/ui/mainwindow.h"
#include "app/ui/panelcontroller.h"
#include "app/ui/plaintext.h"
#include "app/ui/quickmenu.h"
#include "app/ui/realsizedialog.h"
#include "app/ui/recoverydialog.h"
#include "app/ui/tabmover.h"
#include "app/ui/windowactions.h"
#include "core/formats/pdfreader.h"
#include "core/formats/recovery.h"
#include "core/logging.h"
#include "version.h"

MainWindow::MainWindow(SnippetStore &store, QWidget *parent)
    : QMainWindow(parent)
{
    m_realSizeZoom = RealSize::zoomFor(screen());
    m_tabs = new DocumentTabs(*this);
    connect(m_tabs, &DocumentTabs::canvasMade, this, [this, &store](Widget *canvas) {
        canvas->setMaxZoom(std::max(Widget::MaxZoom, m_realSizeZoom));
        if (!m_panel) {
            m_panel = new PanelController(*canvas, store, *this);
        }
        connectCanvas(*canvas);
    });
    connect(m_tabs, &DocumentTabs::sessionMade, this, [this](DocumentSession *session) {
        connectSession(*session);
    });
    connect(m_tabs, &DocumentTabs::canvasLeft, this, [this](Widget *canvas) {
        disconnectCanvas(*canvas);
    });
    connect(m_tabs, &DocumentTabs::sessionLeft, this, [this](DocumentSession *session) {
        disconnect(session, nullptr, this, nullptr);
    });
    m_tabs->start();
    m_tabs->setShownElsewhere([this](const QString &fileName) {
        MainWindow *other = windowShowing(fileName);
        if (!other || other == this) {
            return false;
        }
        other->showFile(fileName);
        return true;
    });

    // Touch is the viewport's, around the canvas (Widget's constructor): it zooms and moves the view.

    loadMyGeometry();
    setCentralWidget(m_tabs);

    m_status.addTo(*statusBar());

    // What another QInk copies can be pasted here too.
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::updateEditActions);

    m_actions = new WindowActions(*this, m_panel->sidePanel());
    connect(m_actions, &WindowActions::toolDetailsChanged, this, &MainWindow::updateToolStatus);
    m_actions->applyPenCursor(static_cast<Widget::Cursor>(AppSettings().value(QStringLiteral("cursorIcon")).toInt()));
    loadMyState(); // where the user left the toolbars
    m_actions->toolBarsRestored();
    // Each can also be hidden alone, by the toolbars' own menu.
    for (QToolBar *toolBar : m_actions->toolBars()) {
        connect(toolBar, &QToolBar::visibilityChanged, m_actions, &WindowActions::updateToolbarAction);
    }

    connect(m_tabs, &DocumentTabs::countChanged, m_actions, &WindowActions::updateTabActions);
    m_actions->updateTabActions(m_tabs->count());
    auto *mover = new TabMover(*m_tabs, *this);
    m_actions->addTabMoves(mover->newWindowAction(), mover->windowsMenu()->menuAction());
    connect(m_tabs, &DocumentTabs::shownChanged, this, &MainWindow::showDocument);
    updateGUI();
}

void MainWindow::showDocument()
{
    m_panel->setCanvas(canvas());
    m_actions->canvasShown();
    m_status.setCopyFailure(session().copyFailure());
    updateGUI();
}

void MainWindow::connectCanvas(Widget &canvas)
{
    // Each change of the canvas updates what shows it, while it is the one shown.
    const auto whileShown = [this, &canvas](auto slot) {
        return [this, &canvas, slot] {
            if (m_actions && &canvas == &this->canvas()) {
                (this->*slot)();
            }
        };
    };
    connect(&canvas, &Widget::toolChanged, this, whileShown(&MainWindow::updateToolActions));
    connect(&canvas, &Widget::penChanged, this, whileShown(&MainWindow::updatePenActions));
    connect(&canvas, &Widget::stateChanged, this, whileShown(&MainWindow::updateEditActions));
    connect(&canvas, &Widget::clipboardChanged, this, whileShown(&MainWindow::updateEditActions));
    connect(&canvas, &Widget::statusTextChanged, this, whileShown(&MainWindow::updateHint));
    // Said once the drop is over: until then the program dragged from waits.
    connect(&canvas, &Widget::pictureUnreadable, this, &MainWindow::showPictureUnreadable, Qt::QueuedConnection);
    connect(&canvas, &Widget::pictureMadeSmaller, this, &MainWindow::showPictureMadeSmaller, Qt::QueuedConnection);
    // Page adds and removals, and their undo and redo, all go through the undo stack.
    connect(&canvas.editor().undoStack(), &QUndoStack::indexChanged, this, whileShown(&MainWindow::updatePageActions));

    connect(&canvas.editor(), &QInkDoc::Editor::modifiedChanged, this, whileShown(&MainWindow::modified));

    connect(&canvas, &Widget::quickmenu, this, &MainWindow::quickmenu);
    // The ruler is put away with a document, as well as by its action.
    connect(&canvas, &Widget::rulerShownChanged, this, whileShown(&MainWindow::updateRulerAction));

    m_panel->connectCanvas(canvas);

    connect(&canvas, &Widget::zoomChanged, this, whileShown(&MainWindow::updatePageStatus));
    connect(&canvas, &Widget::unsavedTextChanged, this, whileShown(&MainWindow::updateSavedStatus));
    // The view's resizes: another page can come to its middle without a scroll.
    connect(&canvas, &Widget::viewResized, this, whileShown(&MainWindow::updatePageStatus));
    connect(canvas.scrollArea()->verticalScrollBar(), &QAbstractSlider::valueChanged, this, whileShown(&MainWindow::verticalScrolling));
}

void MainWindow::disconnectCanvas(Widget &canvas)
{
    for (QObject *sender :
         std::initializer_list<QObject *>{&canvas, &canvas.editor(), &canvas.editor().undoStack(), canvas.scrollArea()->verticalScrollBar()}) {
        disconnect(sender, nullptr, this, nullptr);
    }
    m_panel->disconnectCanvas(canvas);
}

void MainWindow::connectSession(DocumentSession &session)
{
    const auto whileShown = [this, &session](auto slot) {
        return [this, &session, slot] {
            if (m_actions && &session == &this->session()) {
                (this->*slot)();
            }
        };
    };
    connect(&session, &DocumentSession::nameChanged, this, whileShown(&MainWindow::setTitle));
    connect(&session, &DocumentSession::modified, this, whileShown(&MainWindow::modified));
    connect(&session, &DocumentSession::documentReplaced, this, whileShown(&MainWindow::updateGUI));
    // A failed copy is told by a sign in the status bar for as long as copies fail.
    connect(&session, &DocumentSession::copyFailed, this, whileShown(&MainWindow::updateCopyFailure));
    connect(&session, &DocumentSession::copyWritten, this, whileShown(&MainWindow::updateSavedStatus));
}

MainWindow::~MainWindow()
{
    // Hidden as they go, the canvases would end a gesture and tell a window that is half gone.
    m_tabs->finishEditing();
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
    return m_tabs->canvas();
}

DocumentSession &MainWindow::session() const
{
    return m_tabs->session();
}

DocumentTabs &MainWindow::tabs() const
{
    return *m_tabs;
}

WindowActions &MainWindow::windowActions()
{
    return *m_actions;
}

Autosave &MainWindow::autosave()
{
    return session().autosave();
}

void MainWindow::changeEvent(QEvent *event)
{
    // Away from the window: whatever was changed is kept now.
    if (m_tabs && event->type() == QEvent::ActivationChange && !isActiveWindow()) {
        m_tabs->windowLeft();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::setTitle()
{
    QString docName;
    if (canvas().editor().document().docName().isEmpty()) {
        docName = tr("untitled");
    } else {
        docName = canvas().editor().document().docName();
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
    m_tabs->newFile();
}

void MainWindow::openFile()
{
    m_tabs->openFile();
}

void MainWindow::importXournal()
{
    m_tabs->importXournal();
}

void MainWindow::closeTab()
{
    m_tabs->closeTab(m_tabs->currentIndex());
}

void MainWindow::nextTab()
{
    m_tabs->stepTab(1);
}

void MainWindow::previousTab()
{
    m_tabs->stepTab(-1);
}

bool MainWindow::loadFile(const QString &fileName)
{
    return session().loadFile(fileName);
}

bool MainWindow::insertPdf(const QString &fileName)
{
    return session().insertPdf(fileName);
}

bool MainWindow::restore(const QInkDoc::Recovery::Leftover &leftover)
{
    return session().restore(leftover);
}

bool MainWindow::wasCancelled() const
{
    return session().wasCancelled();
}

void MainWindow::setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt)
{
    session().setPasswordPrompt(std::move(prompt));
}

QString MainWindow::xoppLossMessage(const QInkDoc::XoppLosses &losses)
{
    return DocumentSession::xoppLossMessage(losses);
}

QString MainWindow::exportFileName() const
{
    return session().exportFileName();
}

bool MainWindow::exportPdfTo(const QString &fileName)
{
    return session().exportPdfTo(fileName);
}

bool MainWindow::exportXournalppTo(const QString &fileName)
{
    return session().exportXournalppTo(fileName);
}

bool MainWindow::saveAs(const QString &fileName, SaveWait wait)
{
    return session().saveAs(fileName, wait);
}

void MainWindow::waitForSaves()
{
    session().waitForSaves();
}

bool MainWindow::saveFileAs(SaveWait wait)
{
    return session().saveFileAs(wait);
}

bool MainWindow::saveFile(SaveWait wait)
{
    return session().saveFile(wait);
}

MainWindow *MainWindow::windowShowing(const QString &fileName)
{
    for (MainWindow *window : all()) {
        if (window->isVisible() && window->m_tabs->hasFile(fileName)) {
            return window;
        }
    }
    return nullptr;
}

void MainWindow::showFile(const QString &fileName)
{
    m_tabs->showFile(fileName);
    bringToFront();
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
        shown->showFile(fileName);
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
        window->session().tellOpenFailed(fileName);
    }
}

void MainWindow::openFiles(MainWindow *first, const QStringList &fileNames)
{
    const auto *app = dynamic_cast<TabletApplication *>(qApp);
    for (const QString &fileName : fileNames) {
        if (app && app->windows().empty()) {
            return; // closed while a file was read: QInk ends
        }
        if (!first->isVisible() || !first->session().isFresh()) {
            openFromSystem(fileName);
        } else if (first->loadFile(fileName)) {
            first->updateGUI();
        } else if (!first->wasCancelled()) {
            first->session().tellOpenFailed(fileName);
        }
    }
}

void MainWindow::zoomRealSize()
{
    canvas().zoomTo(m_realSizeZoom);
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
    for (Widget *canvas : m_tabs->canvases()) {
        canvas->setMaxZoom(std::max(Widget::MaxZoom, m_realSizeZoom));
    }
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
    canvas().undo();
}

void MainWindow::redo()
{
    canvas().redo();
}

void MainWindow::copy()
{
    canvas().copy();
}

void MainWindow::cut()
{
    canvas().cut();
}

void MainWindow::paste()
{
    canvas().paste();
}

void MainWindow::deleteSlot()
{
    canvas().deleteSlot();
}

void MainWindow::letGoSelection()
{
    canvas().letGoSelection();
}

void MainWindow::setTool(Widget::Tool tool)
{
    canvas().setCurrentTool(tool);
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
    const QPointer<Widget> shown = &canvas();
    QFont font = QFontDialog::getFont(&ok, canvas().penStyle().font, this);
    if (ok && shown == &canvas()) {
        canvas().setPenFont(font);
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
    canvas().disableInput();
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
    const QPoint pen = canvas().toGlobal(pos.toPoint()).toPoint();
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
    canvas().enableInput();
}

void MainWindow::setPenColor(const QColor &color)
{
    canvas().setPenColor(color);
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
    canvas().updateAllPageBuffers();
}

void MainWindow::updatePageStatus()
{
    size_t pageNum = canvas().currentPage();

    m_actions->updatePageDownAction();

    size_t Npages = canvas().editor().document().pages.size();

    const QInkDoc::Page &page = canvas().editor().document().pages.at(pageNum);
    m_panel->showCurrentPage(pageNum);
    m_status.showPage(pageNum, Npages, page, canvas().zoom() / m_realSizeZoom);
}

void MainWindow::showEvent(QShowEvent *event)
{
    qCDebug(lcUi) << "Main window shown";
    QMainWindow::showEvent(event);
    // A new window fits the page's width; shown again, as after being minimized, it keeps its zoom.
    if (!m_shownBefore) {
        m_shownBefore = true;
        canvas().zoomFitWidth();
    }
    // On another screen the page keeps its size there; the zoom shown is of that screen's real size.
    connect(windowHandle(), &QWindow::screenChanged, this, &MainWindow::followScreen, Qt::UniqueConnection);
    followScreen(windowHandle()->screen());
    m_actions->updateToolbarAction(); // as the toolbars were restored
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (DocumentSession *reading = m_tabs->reading()) {
        // Closed once the file is no longer being read: the reading cannot be left behind.
        reading->closeOnceRead();
        event->ignore();
        return;
    }
    m_tabs->finishEditing();
    if (std::exchange(m_askedToQuit, false) || m_tabs->maybeSaveAll()) {
        m_tabs->letGoAll();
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
    if (m_tabs->reading()) {
        return close(); // which stops the opening, and closes the window once it has
    }
    m_tabs->finishEditing();
    if (m_tabs->isModified()) {
        bringToFront(); // it is this one that asks
    }
    m_askedToQuit = m_tabs->maybeSaveAll();
    return m_askedToQuit;
}

void MainWindow::stayOpen()
{
    m_askedToQuit = false;
    m_tabs->forgetDiscards();
}

void MainWindow::updateGUI()
{
    updatePageActions();
    updatePenActions();
    updateToolActions();
    updateEditActions();

    m_actions->updateViewActions();
    updateHint();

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

void MainWindow::updateHint()
{
    m_status.showHint(canvas().statusText());
}

void MainWindow::updateRulerAction()
{
    m_actions->showRulerShown(canvas().rulerShown());
}

void MainWindow::updateCopyFailure()
{
    m_status.setCopyFailure(session().copyFailure());
    updateSavedStatus();
}

void MainWindow::updateToolStatus()
{
    const Widget::Tool tool = canvas().chosenTool();
    const QAction *action = toolAction(tool);
    m_status.showTool(action ? action->text() : QString(), tool, canvas().penStyle(), canvas().pressureEnabled());
}

void MainWindow::updateSavedStatus()
{
    const bool unsaved = session().hasUnsavedWork();
    setWindowModified(unsaved);
    // Saved where it has a file; an untitled document with nothing to keep is new.
    StatusDisplay::Saved saved = StatusDisplay::Saved::Saved;
    if (session().isSaving()) {
        saved = StatusDisplay::Saved::Saving;
    } else if (unsaved) {
        saved = StatusDisplay::Saved::Unsaved;
    } else if (canvas().editor().document().docName().isEmpty()) {
        saved = StatusDisplay::Saved::New;
    }
    m_status.showSaved(saved, session().copiesFail() && unsaved);
}

void MainWindow::rotate()
{
    if (canvas().currentState() != Widget::State::SELECTED) {
        return;
    }
    bool ok = false;
    const QPointer<Widget> shown = &canvas();
    const qreal angle = QInputDialog::getDouble(this, tr("Rotate"), tr("Degrees:"), 0, -2147483647, 2147483647, 10, &ok);
    if (ok && shown == &canvas()) {
        canvas().rotateSelection(angle);
    }
}

MainWindow *MainWindow::newWindow()
{
    MainWindow *window = new MainWindow();
    if (auto app = dynamic_cast<TabletApplication *>(qApp)) {
        app->addWindow(window);
    }
    window->show();
    return window;
}

void MainWindow::cloneWindow()
{
    MainWindow *window = new MainWindow();
    window->canvas().cloneFrom(canvas());

    window->show();

    window->canvas().zoomTo(canvas().zoom()); // a window shown first fits the page's width
    window->canvas().scrollArea()->verticalScrollBar()->setValue(canvas().scrollArea()->verticalScrollBar()->value());
    window->canvas().scrollArea()->horizontalScrollBar()->setValue(canvas().scrollArea()->horizontalScrollBar()->value());

    window->canvas().update();
    window->updateGUI();
    window->modified(); // a copy with content is unsaved
    window->session().documentShown();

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
    bool firstFree = first->session().isFresh();
    QStringList unreadable;
    for (const QInkDoc::Recovery::Leftover &leftover : dialog.toRestore()) {
        if (!QFile::exists(leftover.copyPath)) {
            continue; // an older QInk, which claims nothing, restored it meanwhile
        }
        if (firstFree) {
            first->session().forgetCancel();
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
    return canvas().currentTool();
}

QColor MainWindow::currentColor()
{
    return canvas().penStyle().color;
}

bool MainWindow::snappingToGrid()
{
    return canvas().snappingToGrid();
}

void MainWindow::pageSettings()
{
    m_panel->pageSettingsOf(canvas().currentPage());
}

void MainWindow::saveToSidePanel()
{
    m_panel->saveToSidePanel();
}

void MainWindow::saveMyState()
{
    AppSettings settings;
    settings.beginGroup("MainWindow");
    settings.setValue("windowState", saveState());
    settings.setValue("sidePanelTab", m_panel->sidePanel().tabs()->currentIndex());
    settings.endGroup();
}

void MainWindow::loadMyState()
{
    AppSettings settings;
    restoreState(settings.value("MainWindow/windowState").toByteArray());
    m_panel->sidePanel().tabs()->setCurrentIndex(settings.value("MainWindow/sidePanelTab", 0).toInt());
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
