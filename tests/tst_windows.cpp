// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the main window: opening files in the background, what it says of them, its title,
// toolbars and quick menu, and closing it.

#include "answermodals.h"
#include "app/appsettings.h"
#include "app/canvas/widget.h"
#include "app/ui/backgroundopen.h"
#include "app/ui/mainwindow.h"
#include "app/ui/passwordprompt.h"
#include "app/ui/quickmenu.h"
#include "app/ui/windowactions.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/container.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xopp.h"
#include "core/model/selection.h"
#include "core/model/text.h"
#include "filedialogs.h"
#include "pagesummary.h"
#include "pdffiles.h"
#include "pdffixtures.h"
#include "savingwindow.h"
#include "testcanvas.h"
#include "version.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSemaphore>
#include <QSet>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QTranslator>

#include <atomic>
#include <functional>
#include <memory>
#include <new>
#include <optional>

class TestWindows : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void windowShowsUnsavedChanges();
    void statusTipsAreTranslated();
    void dialogItsAnswerLeavesOpenIsClosed();
    void newerFileOpensWithTheWarning_data();
    void newerFileOpensWithTheWarning();
    void unreadablePicturesAreSaid_data();
    void unreadablePicturesAreSaid();
    void aPdfFromElsewhereIsAskedAbout();
    void repairedImportIsSaid();
    void slowStopIsSaid();
    void backgroundOpenReadsOffTheMainThread();
    void backgroundOpenWithoutMemoryGivesUp();
    void backgroundOpenAsksOnTheMainThread();
    void backgroundOpenCancels();
    void backgroundExportFinishedCountsOverCancel();
    void backgroundOpenShowsProgressOnlyWhenSlow();
    void backgroundOpenShowsProgressBeforeAskingAPassword();
    void backgroundOpenShowsProgressLongEnoughToRead();
    void backgroundOpenStaysHiddenAfterCancel();
    void quickMenuIsPopupAtPen_data();
    void quickMenuIsPopupAtPen();
    void quickMenuIsWholeOnTheScreen_data();
    void quickMenuIsWholeOnTheScreen();
    void aboutNamesWhoseWorkItIs();
    void windowClosesWithQuickMenuOpen();
    void clipboardIsSharedBetweenWindows();
    void cloneShowsTheSameDocument();
    void cloneWithContentIsUnsaved();
    void windowCloses();
    void windowClosesWithUndoHistory();
    void windowOpensFilesByExtension_data();
    void windowOpensFilesByExtension();
    void windowShowsTheFileItOpened();
    void windowKeepsItsDocumentWhenOpeningFails();
    void openFailureNamesTheFileAndWhy_data();
    void openFailureNamesTheFileAndWhy();
    void fileThatDoesNotOpenIsToldInTheWindow();
    void filesGivenAtStartEachGetAWindow();
    void namesInDialogsArePlainText();
    void titleShowsAFileNameWithThePlaceholder();
    void titleMarkFollowsTextBeingTyped();
    void anOpenFileRaisesItsWindow();
    void xoppLossMessageListsEveryLoss();
    void toolbarsKeepTheirPlace();
    void toolbarActionFollowsTheToolbars();
    void penCursorChosenIsKept();
    void closingWhileOpeningCancels();
    void quickFileShowsNoProgress();
    void textReadOnTheThreadShowsTheSame();
    void inputIgnoredWhileOpening();
    void inputToOtherWindowsIgnoredWhileOpening();
    void secondOpenWhileOpeningIsRefused();
    void openFromSystemWaitsForAnOpening();
    // Last: it asks the application to quit, which ends every event loop until its own has run.
    void backgroundOpenEndsWhenTheAppQuits();
};

void TestWindows::initTestCase()
{
    prepareAppTests();
}

void TestWindows::backgroundOpenReadsOffTheMainThread()
{
    QWidget window;
    window.show();
    QThread *readOn = nullptr;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(opening.run({}, [&readOn](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        readOn = QThread::currentThread();
        return true;
    }));
    QVERIFY(readOn);
    QVERIFY(readOn != qApp->thread());
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        return false;
    }));
}

// A file there is no memory for is given up, and nothing else: the next one is read.
void TestWindows::backgroundOpenWithoutMemoryGivesUp()
{
    QWidget window;
    window.show();
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) -> bool {
        throw std::bad_alloc();
    }));
    QVERIFY(opening.outOfMemory());
    QVERIFY(!opening.cancelled());
    QVERIFY(opening.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        return true;
    }));
    QVERIFY(!opening.outOfMemory());
}

// The password is asked on the main thread, where windows are, and reaches the reading thread.
void TestWindows::backgroundOpenAsksOnTheMainThread()
{
    QWidget window;
    window.show();
    QThread *askedOn = nullptr;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&askedOn](const QString &, bool) -> std::optional<QByteArray> {
        askedOn = QThread::currentThread();
        return QByteArray("secret");
    };
    std::optional<QByteArray> given;
    BackgroundOpen opening(&window, QStringLiteral("locked.pdf"));
    QVERIFY(opening.run(prompt, [&given](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &ask) {
        given = ask(QStringLiteral("locked.pdf"), false);
        return true;
    }));
    QCOMPARE(askedOn, qApp->thread());
    QCOMPARE(given, std::optional<QByteArray>(QByteArray("secret")));
}

void TestWindows::backgroundOpenCancels()
{
    QWidget window;
    window.show();
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(50, &window, [&opening] {
        opening.cancel();
    });
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return false;
    }));
    QVERIFY(opening.cancelled());
}

// Cancel pressed as an export ends, too late to stop it: the files are written, and the export
// says so, not that it was cancelled.
void TestWindows::backgroundExportFinishedCountsOverCancel()
{
    QWidget window;
    window.show();
    BackgroundOpen exporting(&window, QStringLiteral("out.pdf"), BackgroundOpen::Purpose::Export);
    QTimer::singleShot(50, &window, [&exporting] {
        exporting.cancel();
    });
    QVERIFY(exporting.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return true; // past the last point it could stop at
    }));
    QVERIFY(!exporting.cancelled());

    // Opening a file is different: cancelled, nothing is opened, whatever was read.
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(50, &window, [&opening] {
        opening.cancel();
    });
    opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return true;
    });
    QVERIFY(opening.cancelled());
}

// A password is asked over the progress dialog: shown first, so that the prompt opens above it.
void TestWindows::backgroundOpenShowsProgressBeforeAskingAPassword()
{
    QWidget window;
    window.show();
    bool progressShown = false;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&](const QString &, bool) -> std::optional<QByteArray> {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            progressShown = progressShown || dialog->isVisible();
        }
        return QByteArray("secret");
    };
    BackgroundOpen opening(&window, QStringLiteral("locked.pdf"));
    QVERIFY(opening.run(prompt, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &ask) {
        return ask(QStringLiteral("locked.pdf"), false).has_value();
    }));
    QVERIFY(progressShown);
}

// Once shown, the dialog stays long enough to be read, not a flash.
void TestWindows::backgroundOpenShowsProgressLongEnoughToRead()
{
    QWidget window;
    window.show();
    ProgressWatch watch;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        for (int step = 1; step <= 15; ++step) {
            QThread::msleep(40);
            progress.report(step / 15.0);
        }
        return true;
    }));
    const qint64 shownFor = watch.firstShownFor();
    if (!watch.events.isEmpty()) { // a slow machine may not have shown it at all
        QVERIFY2(shownFor >= 250, qPrintable(QString::number(shownFor)));
    }
}

// After Cancel the dialog does not come back while the reading comes to its stop.
void TestWindows::backgroundOpenStaysHiddenAfterCancel()
{
    QWidget window;
    window.show();
    ProgressWatch watch;
    std::optional<qint64> cancelledAt;
    QTimer::singleShot(800, &window, [&] {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (auto *cancel = dialog->findChild<QPushButton *>(); cancel && dialog->isVisible()) {
                cancelledAt = watch.clock.elapsed();
                cancel->click();
            }
        }
    });
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QVERIFY(!opening.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        // Reports on for a while after Cancel, as a reader does until its next check.
        for (int step = 1; step <= 50; ++step) {
            QThread::msleep(30);
            progress.report(step / 50.0);
        }
        return !progress.cancelled();
    }));
    QVERIFY(cancelledAt);
    for (const auto &[type, at] : watch.events) {
        QVERIFY2(!(type == QEvent::Show && at > *cancelledAt), qPrintable(QString::number(at)));
    }
}

// A file read slowly shows its progress, named, within the window; one read at once never does.
void TestWindows::backgroundOpenShowsProgressOnlyWhenSlow()
{
    QWidget window;
    window.show();
    const auto visibleDialog = [&window]() -> QProgressDialog * {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (dialog->isVisible()) {
                return dialog;
            }
        }
        return nullptr;
    };
    bool seen = false;
    QString label;
    QTimer probe;
    probe.setInterval(10);
    QObject::connect(&probe, &QTimer::timeout, &window, [&] {
        if (QProgressDialog *dialog = visibleDialog()) {
            seen = true;
            label = dialog->labelText();
        }
    });
    probe.start();

    BackgroundOpen quick(&window, QStringLiteral("quick.qink"));
    QVERIFY(quick.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        progress.report(1.0);
        return true;
    }));
    QTest::qWait(BackgroundOpen::ShowAfterMilliseconds + 200); // nothing shows later either
    QVERIFY(!seen);

    BackgroundOpen slow(&window, QStringLiteral("slow.qink"));
    QVERIFY(slow.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        for (int step = 1; step <= 20; ++step) {
            QThread::msleep(40);
            progress.report(step / 20.0);
        }
        return true;
    }));
    QVERIFY(seen);
    QVERIFY2(label.contains(QStringLiteral("slow.qink")), qPrintable(label));
    QVERIFY(!visibleDialog()); // gone once read
}

// The window's title marks unsaved changes as they are made, saved and undone.
void TestWindows::windowShowsUnsavedChanges()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("note.qink"));
    QVERIFY(QFile::copy(dataFile(QStringLiteral("MrWriter.moj")), fileName));

    MainWindow window;
    QVERIFY(window.loadFile(fileName));
    auto widget = window.findChild<Widget *>();
    QVERIFY(!window.isWindowModified());

    QInkDoc::Selection selection;
    selection.setSelectionPolygon(QPolygonF(QRectF(0, 0, 600, 800)));
    widget->editor().undoStack().push(new CreateSelectionCommand(&widget->editor(), 0, selection));
    widget->deleteSlot();
    QVERIFY(window.isWindowModified());

    // The status bar says so too, saved or not.
    const auto saved = [&window] {
        return window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text();
    };
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
    QVERIFY(window.saveFile());
    window.waitForSaves();
    QVERIFY(!window.isWindowModified());
    QCOMPARE(saved(), QStringLiteral("Saved"));
    widget->undo();
    QVERIFY(window.isWindowModified());
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
}

// The quick menu (right click, or the pen's side button) is a popup of its window, with its Pen
// button where the pen is, so that Wayland compositors can place it.
void TestWindows::quickMenuIsPopupAtPen_data()
{
    // The menu's size depends on the style: on Windows its buttons need more room than the menu's
    // designed size, so it grows when shown. A style sheet with wide buttons does that everywhere.
    QTest::addColumn<QString>("styleSheet");
    QTest::newRow("default style") << QString();
    QTest::newRow("buttons wider than designed") << QStringLiteral("QToolButton { padding-left: 20px; padding-right: 20px; }");
}

void TestWindows::quickMenuIsPopupAtPen()
{
    QFETCH(QString, styleSheet);
    qApp->setStyleSheet(styleSheet);
    const auto resetStyle = qScopeGuard([] {
        qApp->setStyleSheet(QString());
    });

    MainWindow window;
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto canvas = window.findChild<Widget *>();
    QVERIFY(canvas);

    const QPoint pen(300, 350); // far enough from the screen's edges for the whole menu
    QTest::mousePress(canvas, Qt::RightButton, {}, onWidget(*canvas, pen).toPoint());
    auto menu = window.findChild<QuickMenu *>();
    QVERIFY(menu);
    QVERIFY(menu->isVisible());
    QCOMPARE(menu->windowType(), Qt::Popup);
    QCOMPARE(menu->parentWidget(), &window);
    // The Pen button under the pen, whatever other buttons the menu has. A button of odd width or
    // height has its center on a half pixel.
    auto penButton = menu->findChild<QToolButton *>(QStringLiteral("penButton"));
    QVERIFY(penButton);
    const QPointF offset = QPointF(penButton->mapToGlobal(QPoint(0, 0))) + QRectF(penButton->rect()).center() - QPointF(canvas->toGlobal(pen).toPoint());
    QVERIFY2(qAbs(offset.x()) <= 0.5 && qAbs(offset.y()) <= 0.5, qPrintable(QStringLiteral("Pen button is %1,%2 off the pen").arg(offset.x()).arg(offset.y())));
    QVERIFY(!canvas->inputEnabled());

    // Closing it (here with Esc) gives the canvas its input back.
    QTest::keyClick(menu, Qt::Key_Escape);
    QTRY_VERIFY(!window.findChild<QuickMenu *>());
    QVERIFY(canvas->inputEnabled());
}

void TestWindows::quickMenuIsWholeOnTheScreen_data()
{
    QTest::addColumn<bool>("right");
    QTest::addColumn<bool>("bottom");
    QTest::newRow("top left") << false << false;
    QTest::newRow("top right") << true << false;
    QTest::newRow("bottom left") << false << true;
    QTest::newRow("bottom right") << true << true;
}

// Opened at a corner of the screen, the menu is moved onto it, as far as it must be.
void TestWindows::quickMenuIsWholeOnTheScreen()
{
    QFETCH(bool, right);
    QFETCH(bool, bottom);
    MainWindow window;
    window.setWindowFlag(Qt::FramelessWindowHint);
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    window.setGeometry(screen);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    // A press there needs no canvas under it: the menu is asked for at the point.
    const QPoint corner(right ? screen.right() - 5 : screen.left() + 5, bottom ? screen.bottom() - 5 : screen.top() + 5);
    emit canvas->quickmenu(canvas->fromGlobal(corner));
    auto *menu = window.findChild<QuickMenu *>();
    QVERIFY(menu && menu->isVisible());
    const QRect shown = menu->frameGeometry();
    QVERIFY2(screen.contains(shown), qPrintable(QStringLiteral("%1,%2 %3x%4").arg(shown.x()).arg(shown.y()).arg(shown.width()).arg(shown.height())));
    // At the edge, but for the frame the offscreen platform keeps on the screen.
    QVERIFY(right ? screen.right() - shown.right() <= 4 : shown.left() - screen.left() <= 4);
    QVERIFY(bottom ? screen.bottom() - shown.bottom() <= 4 : shown.top() - screen.top() <= 4);
    QTest::keyClick(menu, Qt::Key_Escape);
}

void TestWindows::aboutNamesWhoseWorkItIs()
{
    Window w;
    QString text;
    const auto answers = answerModals({[&text](QWidget *modal) {
        auto *box = qobject_cast<QMessageBox *>(modal);
        QVERIFY(box);
        text = box->text();
        box->button(QMessageBox::Ok)->click();
    }});
    actionNamed(w.window, u"&About")->trigger();
    QTextDocument shown;
    shown.setHtml(text);
    text = shown.toPlainText();
    for (const QString &part : {QStringLiteral("QInk " DISPLAY_VERSION),
                                QStringLiteral("Majd Abu Diab"),
                                QStringLiteral("Thomas Leitz"),
                                QStringLiteral("GNU General Public License"),
                                QStringLiteral("Qt ") + QString::fromLatin1(qVersion()) + QStringLiteral(" (LGPL"),
                                QStringLiteral("qpdf"),
                                QStringLiteral("libzip"),
                                QStringLiteral("Breeze")}) {
        QVERIFY2(text.contains(part), qPrintable(part + QStringLiteral(" in ") + text));
    }
    QVERIFY2(text.contains(QRegularExpression(QStringLiteral("poppler \\d+\\.\\d+"))), qPrintable(text));
}

// A window can go away while its quick menu is open.
void TestWindows::windowClosesWithQuickMenuOpen()
{
    auto window = new MainWindow;
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *canvas = window->findChild<Widget *>();
    QTest::mousePress(canvas, Qt::RightButton, {}, onWidget(*canvas, QPoint(200, 150)).toPoint());
    QVERIFY(window->findChild<QuickMenu *>());
    delete window;
}

// Elements copied in one window can be pasted in another.
void TestWindows::clipboardIsSharedBetweenWindows()
{
    Canvas first{QString()};
    first.page().appendElement(strokeAt(10, 10));
    first.select(QRectF(0, 0, 100, 100));
    const QByteArray selected = snapshot(first.widget->editor().selection());
    first.widget->copy();

    Canvas second{QString()};
    QCOMPARE(snapshot(Widget::clipboard()), selected);
}

// A cloned window shows a copy of the document, without its name, at the same zoom and with the
// same selection.
void TestWindows::cloneShowsTheSameDocument()
{
    Canvas first;
    first.document().setFileName(QStringLiteral("notes.qink"));
    first.widget->zoomTo(1.5);
    first.select(QRectF(0, 0, 600, 800));
    QVERIFY(first.widget->editor().isSelectionShown());
    first.widget->setCurrentState(Widget::State::SELECTED);

    Canvas second{QString()};
    second.widget->cloneFrom(*first.widget);

    QCOMPARE(second.document().pages.size(), first.document().pages.size());
    QCOMPARE(second.page().elements().size(), first.page().elements().size());
    QVERIFY(second.document().docName().isEmpty());
    QCOMPARE(first.document().docName(), QStringLiteral("notes"));
    QCOMPARE(second.widget->zoom(), 1.5);
    QCOMPARE(second.widget->pageBuffers().size(), first.widget->pageBuffers().size());
    QCOMPARE(snapshot(second.widget->editor().selection()), snapshot(first.widget->editor().selection()));
    QVERIFY(second.widget->editor().isSelectionShown());
    QCOMPARE(second.widget->currentState(), Widget::State::SELECTED);
}

void TestWindows::cloneWithContentIsUnsaved()
{
    // A clone is an untitled copy, saved nowhere: with anything on its pages, closing it asks first.
    Canvas empty{QString()};
    Canvas emptyClone{QString()};
    emptyClone.widget->cloneFrom(*empty.widget);
    QVERIFY(!emptyClone.widget->editor().isModified());

    Canvas first;
    QVERIFY(!first.page().elements().empty());
    QVERIFY(!first.widget->editor().isModified());
    Canvas second{QString()};
    second.widget->cloneFrom(*first.widget);
    QVERIFY(second.widget->editor().isModified());
    QVERIFY(!first.widget->editor().isModified());
}

// A window closes under any QApplication, not only QInk's TabletApplication.
void TestWindows::windowCloses()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.close());
    QVERIFY(!window.isVisible());
}

// A window with steps to undo goes away cleanly: its undo stack, cleared as it is destroyed, does
// not tell the half-destroyed window that its index changed.
void TestWindows::windowClosesWithUndoHistory()
{
    auto window = new MainWindow;
    window->findChild<Widget *>()->pageAddEnd();
    QCOMPARE(window->findChild<Widget *>()->editor().undoStack().count(), 1);
    delete window;
}

// Toolbars moved by the user are where they were left when the next window opens.
void TestWindows::toolbarsKeepTheirPlace()
{
    const auto moveToolsToolBar = [](Qt::ToolBarArea area) {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.addToolBar(area, window.findChild<QToolBar *>(QStringLiteral("toolsToolBar")));
        QVERIFY(window.close());
    };
    const auto toolsToolBarArea = []() {
        MainWindow window;
        return window.toolBarArea(window.findChild<QToolBar *>(QStringLiteral("toolsToolBar")));
    };

    moveToolsToolBar(Qt::LeftToolBarArea);
    QCOMPARE(toolsToolBarArea(), Qt::LeftToolBarArea);
    moveToolsToolBar(Qt::TopToolBarArea); // leaves the test settings as they were
    QCOMPARE(toolsToolBarArea(), Qt::TopToolBarArea);
}

void TestWindows::toolbarActionFollowsTheToolbars()
{
    // Hidden with T, they are hidden in the next window too, and one T brings them back.
    const QString name = QStringLiteral("&Toolbar");
    {
        Window w;
        QAction *show = actionNamed(w.window, name);
        QVERIFY(show && show->isChecked());
        show->trigger();
        QVERIFY(w.window.close());
    }
    Window w;
    auto *file = w.window.findChild<QToolBar *>(QStringLiteral("fileToolBar"));
    auto *tools = w.window.findChild<QToolBar *>(QStringLiteral("toolsToolBar"));
    QAction *show = actionNamed(w.window, name);
    QVERIFY(!file->isVisible());
    QVERIFY(!show->isChecked());
    show->trigger();
    QVERIFY(file->isVisible() && tools->isVisible());
    QVERIFY(show->isChecked());

    // Hidden one by one, by the toolbars' own menu: checked while any shows.
    const std::array<QToolBar *, 4> all = w.window.windowActions().toolBars();
    for (QToolBar *toolBar : all) {
        QVERIFY(show->isChecked());
        toolBar->toggleViewAction()->trigger();
    }
    QVERIFY(!show->isChecked());
    show->trigger();
    for (QToolBar *toolBar : all) {
        QVERIFY(toolBar->isVisible());
    }
    w.window.showMinimized();
    QVERIFY(show->isChecked());
    w.window.showNormal();
    QVERIFY(w.window.close()); // leaves the test settings as they were
}

void TestWindows::penCursorChosenIsKept()
{
    const QString dot = QStringLiteral("Dot Cursor");
    const auto leave = qScopeGuard([]() {
        AppSettings().remove(QStringLiteral("cursorIcon"));
    });
    Window a;
    Window b;
    actionNamed(a.window, dot)->trigger();
    for (const Window *w : {&a, &b}) { // a choice of every window, as pressure is
        QCOMPARE(w->widget->penCursor(), Widget::Cursor::DOT);
        QVERIFY(actionNamed(w->window, dot)->isChecked());
    }
    // Brought back after it was minimized.
    a.window.showMinimized();
    a.window.showNormal();
    QVERIFY(QTest::qWaitForWindowExposed(&a.window));
    QCOMPARE(a.widget->penCursor(), Widget::Cursor::DOT);
    // And in a window made later, while none has closed yet.
    Window c;
    QCOMPARE(c.widget->penCursor(), Widget::Cursor::DOT);
    QVERIFY(actionNamed(c.window, dot)->isChecked());
}

// Opening a file (from the command line, or the system's file-open request) picks the reader by the
// file's extension: QInk's for .qink and for .moj, which QInk files were called while QInk was
// MrWriter, and the Xournal and Xournal++ readers for .xoj and .xopp.
void TestWindows::windowOpensFilesByExtension_data()
{
    QTest::addColumn<QString>("extension");
    QTest::addColumn<bool>("opens");
    QTest::newRow("qink") << QStringLiteral("qink") << true;
    QTest::newRow("QINK") << QStringLiteral("QINK") << true;
    QTest::newRow("moj") << QStringLiteral("moj") << true;
    QTest::newRow("xoj") << QStringLiteral("xoj") << true;
    QTest::newRow("xopp") << QStringLiteral("xopp") << true;
    QTest::newRow("XOPP") << QStringLiteral("XOPP") << true;
    QTest::newRow("unknown") << QStringLiteral("txt") << false;
}

void TestWindows::windowOpensFilesByExtension()
{
    QFETCH(QString, extension);
    QFETCH(bool, opens);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("note.") + extension);
    if (extension.compare(QStringLiteral("xopp"), Qt::CaseInsensitive) == 0) {
        QInkDoc::Document document;
        QVERIFY(document.loadQInk(dataFile(QStringLiteral("MrWriter.moj"))));
        QInkDoc::XoppLosses losses;
        QVERIFY(QInkDoc::saveXopp(document, fileName, losses));
    } else {
        const bool xournal = extension.compare(QStringLiteral("xoj"), Qt::CaseInsensitive) == 0;
        QVERIFY(QFile::copy(dataFile(xournal ? QStringLiteral("strokes.xoj") : QStringLiteral("MrWriter.moj")), fileName));
    }

    MainWindow window;
    QCOMPARE(window.loadFile(fileName), opens);
    if (opens) {
        QVERIFY(!window.findChild<Widget *>()->editor().document().pages.empty());
    }
}

// A file opened before the window is shown, as from the command line, is shown whole.
void TestWindows::windowShowsTheFileItOpened()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("three.qink"));
    QInkDoc::Document threePages;
    threePages.pages.assign(3, QInkDoc::Page());
    QVERIFY(threePages.saveQInk(fileName));

    MainWindow window;
    QVERIFY(window.loadFile(fileName));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto widget = window.findChild<Widget *>();
    QCOMPARE(widget->editor().document().pages.size(), size_t(3));
    QCOMPARE(widget->pageBuffers().size(), size_t(3));
    QCOMPARE(widget->editor().document().docName(), QStringLiteral("three"));
}

// A file that cannot be opened leaves the window's document as it was, and the window shows it.
void TestWindows::windowKeepsItsDocumentWhenOpeningFails()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("broken.qink"));
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("this is not a QInk document");
    file.close();

    MainWindow window;
    QVERIFY(!window.loadFile(fileName));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(window.findChild<Widget *>()->editor().document().pages.size(), size_t(1));
}

namespace
{

// Presses OK in the next box, keeping what it said.
struct Told {
    QString text;
    Qt::TextFormat format = Qt::AutoText;
    QPointer<QWidget> parent;
    std::function<void(QWidget *)> answer()
    {
        return [this](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY(box);
            text = box->text();
            format = box->textFormat();
            parent = box->parentWidget();
            box->button(QMessageBox::Ok)->click();
        };
    }
};

void writeBytes(const QString &fileName, const QByteArray &bytes)
{
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
}

}

void TestWindows::openFailureNamesTheFileAndWhy_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("why");
    QTest::newRow("damaged") << "broken.qink" << "damaged";
    QTest::newRow("missing") << "missing.qink" << "no such file";
    QTest::newRow("folder") << "folder.qink" << "folder";
    QTest::newRow("another kind") << "notes.txt" << ".pdf";
}

void TestWindows::openFailureNamesTheFileAndWhy()
{
    emptyRecoveryFolder();
    QFETCH(QString, name);
    QFETCH(QString, why);
    QTemporaryDir dir;
    writeBytes(dir.filePath(QStringLiteral("broken.qink")), "this is not a QInk document");
    writeBytes(dir.filePath(QStringLiteral("notes.txt")), "notes");
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("folder.qink")));
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Told told;
    {
        const auto answering = answerModals({told.answer()});
        MainWindow::openFromSystem(dir.filePath(name));
    }
    QVERIFY2(told.text.contains(QDir::toNativeSeparators(dir.filePath(name))), qPrintable(told.text));
    QVERIFY2(told.text.section(u'\n', 1).contains(why), qPrintable(told.text));
    QVERIFY(otherWindows(before).isEmpty()); // the window made for it is gone
}

// File > Open and the import say it alike, in a box of their window.
void TestWindows::fileThatDoesNotOpenIsToldInTheWindow()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    Window w;
    for (const QString &name : {QStringLiteral("broken.qink"), QStringLiteral("broken.xopp")}) {
        const QString fileName = dir.filePath(name);
        writeBytes(fileName, "this is no document");
        Told told;
        const auto answering = answerModals({chooseFile(fileName), told.answer()});
        if (name.endsWith(QStringLiteral(".qink"))) {
            openFile(w.window);
        } else {
            for (QAction *action : w.window.findChildren<QAction *>()) {
                if (action->text() == QStringLiteral("Import Xournal++ or Xournal File…")) {
                    action->trigger();
                }
            }
        }
        QVERIFY2(told.text.contains(name), qPrintable(told.text));
        QCOMPARE(told.parent.data(), &w.window);
    }
}

void TestWindows::filesGivenAtStartEachGetAWindow()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const auto file = [&dir](const QString &name) {
        return dir.filePath(name);
    };
    QVERIFY(documentWith(1).saveQInk(file(QStringLiteral("one.qink"))));
    QVERIFY(documentWith(2).saveQInk(file(QStringLiteral("two.qink"))));
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    Window first;
    Told told;
    {
        const auto answering = answerModals({told.answer()});
        // The first cannot be opened: the window stays free for the next. One given twice is
        // opened once.
        MainWindow::openFiles(
            &first.window,
            {file(QStringLiteral("missing.qink")), file(QStringLiteral("one.qink")), file(QStringLiteral("two.qink")), file(QStringLiteral("one.qink"))});
    }
    QVERIFY2(told.text.contains(QStringLiteral("missing.qink")), qPrintable(told.text));
    QCOMPARE(told.parent.data(), &first.window);
    QCOMPARE(first.widget->editor().document().docName(), QStringLiteral("one"));
    QList<MainWindow *> others = otherWindows(before);
    others.removeAll(&first.window);
    QCOMPARE(others.size(), 1);
    const std::unique_ptr<MainWindow> second(others.first());
    QCOMPARE(second->findChild<Widget *>()->editor().document().docName(), QStringLiteral("two"));
    QVERIFY(second->close());
}

// A name that looks like HTML is shown as it is, and what follows it stays on its own line.
void TestWindows::namesInDialogsArePlainText()
{
    emptyRecoveryFolder();
    Window w;
    const QString name = QStringLiteral("<b>notes <img src=x>.pdf");
    Told told;
    {
        const auto answering = answerModals({told.answer()});
        QVERIFY(!w.window.exportPdfTo(QStringLiteral("/no-such-folder/") + name));
    }
    QVERIFY(told.text.contains(name));
    QCOMPARE(told.format, Qt::PlainText);

    // Questions, the progress and the password too.
    QList<Qt::TextFormat> formats;
    const auto labelFormats = [&formats, &name](const QWidget *dialog) {
        for (const QLabel *label : dialog->findChildren<QLabel *>()) {
            if (label->text().contains(name)) {
                formats << label->textFormat();
            }
        }
    };
    BackgroundOpen opening(&w.window, name);
    const auto answering = answerModals({[&labelFormats, &w](QWidget *modal) {
        labelFormats(modal);
        labelFormats(w.window.findChild<QProgressDialog *>());
        auto *dialog = qobject_cast<QInputDialog *>(modal);
        QVERIFY(dialog);
        QCOMPARE(dialog->textEchoMode(), QLineEdit::Password);
        dialog->setTextValue(QStringLiteral("secret"));
        dialog->accept();
    }});
    std::optional<QByteArray> password;
    QVERIFY(opening.run(askPdfPassword(&w.window), [&](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &ask) {
        password = ask(name, false);
        return true;
    }));
    QCOMPARE(password, std::optional<QByteArray>("secret"));
    QCOMPARE(formats, QList<Qt::TextFormat>({Qt::PlainText, Qt::PlainText}));
}

void TestWindows::titleShowsAFileNameWithThePlaceholder()
{
    // [*] is where Qt puts the modified mark; one in the name is the name's.
    Window w;
    w.widget->editor().document().setFileName(QStringLiteral("/notes/a[*]b.qink"));
    w.window.setTitle();
    QTRY_VERIFY2(w.window.windowHandle()->title().contains(QStringLiteral("a[*]b")), qPrintable(w.window.windowHandle()->title()));
    QVERIFY(!w.window.windowHandle()->title().contains(QStringLiteral("b[*]")));
}

void TestWindows::titleMarkFollowsTextBeingTyped()
{
    emptyRecoveryFolder();
    Window w;
    QVERIFY(!w.window.isWindowModified());
    w.window.setTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.widget, Qt::LeftButton, {}, onWidget(*w.widget, QPoint(120, 120)).toPoint());
    auto *edit = w.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QTest::keyClicks(edit, QStringLiteral("notes"));
    QVERIFY(w.window.isWindowModified());
    // Taken away again, there is nothing to save.
    edit->clear();
    w.widget->finishEditing();
    QVERIFY(!w.window.isWindowModified());
}

// What a Xournal++ import or export could not keep is told in one message, a line for each kind.
void TestWindows::xoppLossMessageListsEveryLoss()
{
    using QInkDoc::XoppLoss;
    QVERIFY(MainWindow::xoppLossMessage({}).isEmpty());

    const QList<XoppLoss> all = {XoppLoss::PdfBackground,
                                 XoppLoss::ImageBackground,
                                 XoppLoss::MergedLayers,
                                 XoppLoss::Audio,
                                 XoppLoss::LatexPicture,
                                 XoppLoss::LatexLeftOut,
                                 XoppLoss::ImageLeftOut,
                                 XoppLoss::UprightText,
                                 XoppLoss::PdfAsPicture,
                                 XoppLoss::ControlCharacters,
                                 XoppLoss::PdfUnreadable,
                                 XoppLoss::PdfNotTaken,
                                 XoppLoss::ImageMadeSmaller,
                                 XoppLoss::TextStyle,
                                 XoppLoss::SeeThroughColor,
                                 XoppLoss::Repaired};
    QSet<QString> lines;
    for (XoppLoss loss : all) {
        const QString message = MainWindow::xoppLossMessage({loss});
        QVERIFY(!message.isEmpty());
        lines.insert(message);
    }
    QCOMPARE(lines.size(), all.size()); // each kind is told apart
    const QString both = MainWindow::xoppLossMessage({XoppLoss::PdfBackground, XoppLoss::Audio});
    QVERIFY(both.contains(MainWindow::xoppLossMessage({XoppLoss::PdfBackground})));
    QVERIFY(both.contains(MainWindow::xoppLossMessage({XoppLoss::Audio})));
}

// Each status tip of the window's actions goes through the translator.
void TestWindows::statusTipsAreTranslated()
{
    class Marking : public QTranslator
    {
    public:
        QString translate(const char *, const char *text, const char *, int) const override
        {
            return QLatin1Char('~') + QString::fromUtf8(text);
        }
        bool isEmpty() const override
        {
            return false;
        }
    } marking;
    QVERIFY(QCoreApplication::installTranslator(&marking));
    MainWindow window;
    QCoreApplication::removeTranslator(&marking);
    QStringList untranslated;
    for (const QAction *action : window.actions()) {
        if (!action->statusTip().isEmpty() && !action->statusTip().startsWith(QLatin1Char('~'))) {
            untranslated.append(action->statusTip());
        }
    }
    QCOMPARE(untranslated, QStringList());
}

// An answer that returns without closing its dialog, as when a check in it fails, still lets the
// dialog's exec() return: the test fails, and those after it run.
void TestWindows::dialogItsAnswerLeavesOpenIsClosed()
{
    const auto answering = answerModals({[](QWidget *) {
        QEXPECT_FAIL("", "said by answerModals", Continue);
    }});
    QMessageBox box(QMessageBox::Question, QString(), QStringLiteral("?"), QMessageBox::Yes | QMessageBox::No);
    box.exec();
    QVERIFY(!box.isVisible());
}

// A file a window shows already is not opened a second time: its window comes to the front.
void TestWindows::anOpenFileRaisesItsWindow()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("open.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window a;
    QVERIFY(a.window.loadFile(fileName));
    Window b;
    QCOMPARE(MainWindow::windowShowing(fileName), &a.window);
    QCOMPARE(MainWindow::windowShowing(dir.filePath(QStringLiteral("./open.qink"))), &a.window);
    QVERIFY(!MainWindow::windowShowing(dir.filePath(QStringLiteral("other.qink"))));

    const QList<QWidget *> before = QApplication::topLevelWidgets();
    a.window.showMinimized();
    MainWindow::openFromSystem(fileName);
    QVERIFY(!a.window.isMinimized());
    QTRY_VERIFY(a.window.isActiveWindow());
    QVERIFY(otherWindows(before).isEmpty());

    // From another window's File > Open: that window keeps what it shows.
    b.window.activateWindow();
    QTRY_VERIFY(b.window.isActiveWindow());
    {
        const auto choosing = answerModals({chooseFile(fileName)});
        openFile(b.window);
    }
    QTRY_VERIFY(a.window.isActiveWindow());
    QVERIFY(b.widget->editor().document().docName().isEmpty());

    a.window.close();
    QVERIFY(!MainWindow::windowShowing(fileName));
}

void TestWindows::newerFileOpensWithTheWarning_data()
{
    QTest::addColumn<int>("docVersion");
    QTest::addColumn<int>("pages");
    QTest::addColumn<bool>("warned");
    QTest::newRow("this version") << DOC_VERSION << 1 << false;
    QTest::newRow("a newer version") << DOC_VERSION + 1 << 1 << true;
    QTest::newRow("a newer version, many pages") << DOC_VERSION + 1 << 40 << true;
}

// A file of a newer QInk opens with a warning, once: this version may not show all of it.
void TestWindows::newerFileOpensWithTheWarning()
{
    QFETCH(int, docVersion);
    QFETCH(int, pages);
    QFETCH(bool, warned);
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("later.qink"));
    QByteArray xml = "<QInk docversion=\"" + QByteArray::number(docVersion) + "\">";
    for (int i = 0; i < pages; ++i) {
        xml += "<page width=\"200\" height=\"300\"><layer/></page>";
    }
    xml += "</QInk>";
    QFile file(fileName);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(xml), xml.size());
    file.close();

    Window w;
    QStringList texts; // not the titles: macOS shows none, and says so by an empty one
    const std::function<void(QWidget *)> note = [&texts](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            texts.append(box->text());
            box->button(QMessageBox::Ok)->click();
        }
    };
    const auto answering = answerModals({note, note});
    QVERIFY(w.window.loadFile(fileName));
    QCOMPARE(texts.size(), warned ? 1 : 0);
    if (warned) {
        QVERIFY2(texts.first().contains(QStringLiteral("newer version of QInk")), qPrintable(texts.first()));
    }
}

void TestWindows::unreadablePicturesAreSaid_data()
{
    QTest::addColumn<bool>("damaged");
    QTest::newRow("a picture this version cannot show") << false;
    QTest::newRow("a picture damaged in the file") << true;
}

// Placeholders are in their places, and the user is told why and on which pages. The file keeps the
// data, or, if that is damaged, is not saved over.
void TestWindows::unreadablePicturesAreSaid()
{
    QFETCH(bool, damaged);
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    const QByteArray picture = "surely not a picture";
    QByteArray content = *QInkDoc::Container::build({{QStringLiteral("document.xml"),
                                                      "<QInk docversion=\"8\"><page width=\"200\" height=\"300\"/><page width=\"200\" height=\"300\"><layer>"
                                                      "<image src=\"images/a.png\" matrix=\"1 0 0 0 1 0 0 0 1\"/></layer></page></QInk>",
                                                      true},
                                                     {QStringLiteral("images/a.png"), picture, false}});
    if (damaged) {
        content.replace(picture, "SURELY not a picture");
    }
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(content), content.size());
    }
    Window w;
    QString told;
    {
        const auto answering = answerModals({[&told](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY2(box, modal->metaObject()->className());
            told = box->text();
            box->button(QMessageBox::Ok)->click();
        }});
        QVERIFY(w.window.loadFile(fileName));
    }
    QVERIFY2(told.contains(QStringLiteral("these pages cannot be shown: 2.")), qPrintable(told));
    QCOMPARE(told.contains(QStringLiteral("another name")), damaged);
    w.draw(100);
    if (damaged) {
        const auto cancelling = answerModals({[](QWidget *modal) {
            QVERIFY2(qobject_cast<QFileDialog *>(modal), modal->metaObject()->className());
            static_cast<QDialog *>(static_cast<QFileDialog *>(modal))->reject();
        }});
        QVERIFY(!w.window.saveFile());
        QCOMPARE(bytesOf(fileName), content);
    } else {
        const auto nothingAsked = answerModals({});
        QVERIFY(w.window.saveFile(MainWindow::SaveWait::Yes));
        QVERIFY(bytesOf(fileName).contains(picture));
    }
}

void TestWindows::repairedImportIsSaid()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.xopp"));
    {
        QFile file(fileName);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<xournal><page width=\"200\" height=\"300000\"><background type=\"solid\" color=\"white\" style=\"plain\"/><layer/></page></xournal>");
    }
    Window w;
    QString told;
    const auto answering = answerModals({[&told](QWidget *modal) {
        auto *box = qobject_cast<QMessageBox *>(modal);
        QVERIFY2(box, modal->metaObject()->className());
        told = box->text();
        box->button(QMessageBox::Ok)->click();
    }});
    QVERIFY(w.window.loadFile(fileName));
    QVERIFY2(told.contains(QStringLiteral("Damaged parts")), qPrintable(told));
}

// Where reading does not stop at once after a Cancel, the window says that it is stopping, and goes
// on saying so whatever is pressed: it takes no input meanwhile.
void TestWindows::slowStopIsSaid()
{
    QWidget window;
    window.show();
    const auto shown = [&window]() -> QProgressDialog * {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (dialog->isVisible()) {
                return dialog;
            }
        }
        return nullptr;
    };
    std::atomic_bool release = false;
    QStringList seen;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(0, &window, [&] {
        const auto finally = qScopeGuard([&release] {
            release = true;
        });
        QTRY_VERIFY(shown());
        seen << shown()->labelText();
        shown()->findChild<QPushButton *>()->click();
        QVERIFY(!shown()); // most often it is over now
        for (int times = 0; times < 2; ++times) {
            QTRY_VERIFY(shown());
            seen << shown()->labelText();
            QVERIFY(!shown()->findChild<QPushButton *>());
            QTest::keyClick(shown(), Qt::Key_Escape);
        }
        QTRY_VERIFY(shown());
    });
    QVERIFY(!opening.run({}, [&release](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!release) {
            QThread::msleep(5);
        }
        return !progress.cancelled();
    }));
    QVERIFY(opening.cancelled());
    QVERIFY(!shown());
    QCOMPARE(seen, QStringList({QStringLiteral("Opening file.qink…"), QStringLiteral("Stopping…"), QStringLiteral("Stopping…")}));

    // Nor is it said while a file is read that nobody cancelled, however long (Qt would show such a
    // dialog of itself after 4 seconds).
    seen.clear();
    QTimer looking;
    connect(&looking, &QTimer::timeout, &window, [&] {
        for (QProgressDialog *dialog : window.findChildren<QProgressDialog *>()) {
            if (dialog->isVisible() && !seen.contains(dialog->labelText())) {
                seen << dialog->labelText();
            }
        }
    });
    looking.start(50);
    BackgroundOpen slow(&window, QStringLiteral("slow.qink"));
    QVERIFY(slow.run({}, [](QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &) {
        QThread::msleep(4500);
        return true;
    }));
    looking.stop();
    QCOMPARE(seen, QStringList{QStringLiteral("Opening slow.qink…")});

    // Stopped at once, nothing is said, then or later.
    seen.clear();
    BackgroundOpen quick(&window, QStringLiteral("file.qink"));
    QTimer::singleShot(20, &window, [&quick] {
        quick.cancel();
    });
    QVERIFY(!quick.run({}, [](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
        while (!progress.cancelled()) {
            QThread::msleep(5);
        }
        return false;
    }));
    QTest::qWait(BackgroundOpen::ShowAfterMilliseconds + 100);
    QVERIFY(!shown());
}

// Importing an .xopp whose PDF is in another folder asks first, with the PDF's whole path.
void TestWindows::aPdfFromElsewhereIsAskedAbout()
{
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("sent")));
    const QString pdf = dir.filePath(QStringLiteral("payroll.pdf"));
    QVERIFY(PdfFixtures::write(pdf, PdfFixtures::pages({PdfFixtures::Spec()})));
    const QString xopp = dir.filePath(QStringLiteral("sent/homework.xopp"));
    {
        QFile file(xopp);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(
            "<xournal><page width=\"200\" height=\"300\"><background type=\"pdf\" domain=\"absolute\" filename=\"../payroll.pdf\" "
            "pageno=\"1\"/><layer/></page></xournal>");
    }
    for (const bool use : {false, true}) {
        emptyRecoveryFolder();
        Window w;
        QString asked;
        bool byDefault = true;
        QList<std::function<void(QWidget *)>> answers{[&](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY2(box, modal->metaObject()->className());
            asked = box->text();
            byDefault = box->defaultButton() == box->button(QMessageBox::Yes);
            box->button(use ? QMessageBox::Yes : QMessageBox::No)->click();
        }};
        if (!use) {
            answers << clickButton(QMessageBox::Ok); // that the page is blank
        }
        const auto answering = answerModals(answers);
        QVERIFY(w.window.loadFile(xopp));
        QVERIFY2(asked.contains(QDir::toNativeSeparators(QFileInfo(pdf).canonicalFilePath())), qPrintable(asked));
        QVERIFY(!byDefault);
        QCOMPARE(w.widget->editor().document().pages.at(0).hasPdf(), use);
    }
}

// Closing the window while a file opens stops the opening; the window stays until it has ended.
void TestWindows::closingWhileOpeningCancels()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    std::optional<bool> closed;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        closed = w.window.close();
        return QByteArray("secret");
    });
    QVERIFY(!w.window.loadFile(pdf));
    QCOMPARE(closed, std::optional<bool>(false));
    QVERIFY(w.window.wasCancelled());
    QVERIFY(w.window.isVisible());
    QVERIFY(!w.widget->editor().document().pages[0].hasPdf());
    QTRY_VERIFY(!w.window.isVisible()); // closed once the reading has stopped
}

// While a file is read, the window takes no input: what was drawn would be lost to the file opened.
void TestWindows::inputIgnoredWhileOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    std::optional<size_t> drawn;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        w.pen(QEvent::MouseButtonPress, {100, 100});
        w.pen(QEvent::MouseMove, {150, 120});
        w.pen(QEvent::MouseButtonRelease, {150, 120});
        drawn = w.widget->editor().document().pages.at(0).elements().size();
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(drawn, std::optional<size_t>(0));
}

// Nor do other windows: their dialog, once shown, blocks them too.
void TestWindows::inputToOtherWindowsIgnoredWhileOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    Window other;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        other.pen(QEvent::MouseButtonPress, {100, 100});
        other.pen(QEvent::MouseMove, {150, 120});
        other.pen(QEvent::MouseButtonRelease, {150, 120});
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(other.widget->editor().document().pages.at(0).elements().size(), size_t(0));
}

// A second file asked for while one is read is refused, not read inside the first.
void TestWindows::secondOpenWhileOpeningIsRefused()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    Window w;
    std::optional<bool> second;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        second = w.window.loadFile(dataFile(QStringLiteral("MrWriter.moj")));
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(second, std::optional<bool>(false));
    QVERIFY(w.widget->editor().document().pages[0].hasPdf());
}

// A file the system asks QInk to open (macOS) while a window reads one waits for that to end.
void TestWindows::openFromSystemWaitsForAnOpening()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    const auto openWindows = [] {
        QList<MainWindow *> windows;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<MainWindow *>(widget); window && window->isVisible()) {
                windows << window;
            }
        }
        return windows;
    };
    Window w;
    const qsizetype before = openWindows().size();
    std::optional<qsizetype> during;
    w.window.setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
        MainWindow::openFromSystem(dataFile(QStringLiteral("MrWriter.moj")));
        during = openWindows().size();
        return QByteArray("secret");
    });
    QVERIFY(w.window.loadFile(pdf));
    QCOMPARE(during, std::optional<qsizetype>(before));
    QTRY_COMPARE(openWindows().size(), before + 1);
    for (MainWindow *window : openWindows()) {
        if (window != &w.window) {
            QVERIFY(window->close());
            delete window;
        }
    }
}

// A file that opens at once shows no progress at any moment.
void TestWindows::quickFileShowsNoProgress()
{
    emptyRecoveryFolder();
    Window w;
    bool seen = false;
    QTimer probe;
    probe.setInterval(10);
    QObject::connect(&probe, &QTimer::timeout, &w.window, [&] {
        for (QProgressDialog *dialog : w.window.findChildren<QProgressDialog *>()) {
            seen = seen || dialog->isVisible();
        }
    });
    probe.start();
    QVERIFY(w.window.loadFile(dataFile(QStringLiteral("MrWriter.moj"))));
    QTest::qWait(BackgroundOpen::ShowAfterMilliseconds + 200);
    QVERIFY(!seen);
}

// Text read on the reading thread measures its fonts there, and shows as read on the main thread.
void TestWindows::textReadOnTheThreadShowsTheSame()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    QInkDoc::Document saved;
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hello, threads");
    text.m_color = QInkDoc::black;
    text.m_font = QFont(QStringLiteral("Sans Serif"), 14);
    text.m_transform = QTransform::fromTranslate(40, 60);
    saved.pages.edit(0).appendElement(text.clone());
    const QString file = dir.filePath(QStringLiteral("text.qink"));
    QVERIFY(saved.saveQInk(file));
    QInkDoc::Document onMain;
    QVERIFY(onMain.loadQInk(file));

    Window w;
    QThread *mainThread = qApp->thread();
    QVERIFY(w.window.loadFile(file));
    QCOMPARE(QThread::currentThread(), mainThread);
    QCOMPARE(pageSummary(w.widget->editor().document().pages.at(0)), pageSummary(onMain.pages.at(0)));
}

// Asked to quit while a file is read, the reading is stopped and nothing waits for good: not even
// a reading thread asking a password on the main thread.
void TestWindows::backgroundOpenEndsWhenTheAppQuits()
{
    QWidget window;
    window.show();
    bool asked = false;
    const QInkDoc::Pdf::PasswordPrompt prompt = [&asked](const QString &, bool) -> std::optional<QByteArray> {
        asked = true;
        return QByteArray("secret");
    };
    QSemaphore quit;
    QTimer::singleShot(50, qApp, [&quit] {
        QCoreApplication::exit(0);
        quit.release();
    });
    std::atomic_bool stopped = false;
    BackgroundOpen opening(&window, QStringLiteral("file.qink"));
    const bool opened = opening.run(prompt, [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &ask) {
        quit.acquire();
        QThread::msleep(150); // the main thread leaves its loop
        ask(QStringLiteral("locked.pdf"), false);
        for (int i = 0; i < 1000 && !progress.cancelled(); ++i) {
            QThread::msleep(10);
        }
        stopped = progress.cancelled();
        return !progress.cancelled();
    });
    // The quit asked ends once the application's own loop has run: later loops run again. Before the
    // checks, so that one that fails does not end the loops of the tests after this one.
    QTimer::singleShot(0, qApp, [] {
        QCoreApplication::exit(0);
    });
    QCoreApplication::exec();
    QVERIFY(!opened);
    QVERIFY(opening.cancelled());
    QVERIFY(stopped.load());
    QVERIFY(!asked); // the reading was stopped: nothing to ask
}

QTEST_MAIN(TestWindows)

#include "tst_windows.moc"
