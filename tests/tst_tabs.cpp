// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Several documents open as tabs of one window: each with its own pages, zoom, place, undo steps and
// selection, and with how the user draws shared by them all.

#include "answermodals.h"
#include "app/canvas/widget.h"
#include "app/panels/pagelist.h"
#include "app/panels/sidepanel.h"
#include "app/ui/autosave.h"
#include "app/ui/documenttabs.h"
#include "app/ui/mainwindow.h"
#include "app/ui/pagesettingsdialog.h"
#include "apptests.h"
#include "filedialogs.h"
#include "pdffiles.h"
#include "savingwindow.h"

#include <QAbstractScrollArea>
#include <QAction>
#include <QCheckBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>

class TestTabs : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void oneDocumentShowsNoTabs();
    void newAndOpenedFilesComeInTabsOfTheirOwn();
    void aDocumentNotStartedIsReplaced();
    void aFileOpenInATabIsShownThere();
    void aFileThatDoesNotOpenLeavesNoTab();
    void cancelledImportLeavesNoTab();
    void eachTabKeepsItsOwnPagesZoomPlaceUndoAndSelection();
    void textBeingWrittenIsFinishedAsItsTabGoes();
    void theTabsShareHowTheUserDraws();
    void onlyTheTabShownKeepsPictures();
    void theWindowFollowsTheTabShown();
    void thePanelShowsThePagesOfTheTabShown();
    void tabsTellNameAndUnsavedWork();
    void namesAreShownAsTheyAre();
    void tabsAreMovedAndStepped();
    void closingATabAsksToSaveIt();
    void closingATabOutOfSightShowsItToAsk();
    void closingTheLastTabClosesTheWindow();
    void closingTheWindowAsksForEachTab();
    void cancelInOneTabKeepsAll();
    void everyTabHasItsRecoveryCopy();
    void aWindowGoneUnclosedKeepsTheWorkOfAllTabs();
    void windowShowingFindsATabOutOfSight();
    void anOpenedFileStartsAtItsFirstPage();
    void aNewTabOpensAtTheZoomOfTheOneBefore();
    void oneDocumentOpensFittedToTheWidth();
    void aTabIsLaidOutForTheSizeTheWindowHasNow();
    void aFailedSaveOutOfSightWaitsForThePen();
    void pageSettingsStayWithTheirDocument();
    void aPolygonBegunEndsAsItsTabGoes();
    void inputIsBackAfterASwitchUnderTheQuickMenu();
    void noPdfPicturesAreKeptOutOfSight();
    void cancelledReadingLeavesNoTab();
    void closingTheWindowStopsTheReadingOfANewTab();
    void tabKeysAreFreeWithOneDocument();
};

namespace
{

// A window with its tabs.
struct TabWindow : Window {
    DocumentTabs *tabs;
    QTabBar *bar;
    explicit TabWindow(int idleMs = 60000, int ceilingMs = 60000)
        : Window(idleMs, ceilingMs)
        , tabs(window.findChild<DocumentTabs *>())
        , bar(tabs->findChild<QTabBar *>())
    {
    }

    Widget *canvas() const
    {
        return &window.canvas();
    }
    // Draws on the tab shown.
    void drawHere(qreal y)
    {
        widget = canvas();
        draw(y);
    }
    size_t elements() const
    {
        return canvas()->editor().document().pages.at(0).elements().size();
    }
    void trigger(const QString &text)
    {
        QAction *action = actionNamed(window, text);
        QVERIFY2(action, qPrintable(text));
        QVERIFY2(action->isEnabled(), qPrintable(text));
        action->trigger();
    }
    void open(const QString &fileName)
    {
        const auto choosing = answerModals({chooseFile(fileName)});
        openFile(window);
    }
};

QString savedDocument(const QTemporaryDir &dir, const QString &name, int strokes)
{
    const QString fileName = dir.filePath(name);
    if (!documentWith(strokes).saveQInk(fileName)) {
        qFatal("cannot save a document");
    }
    return fileName;
}

qint64 bytesOfPictures(const Widget &canvas)
{
    qint64 bytes = 0;
    for (const QPixmap &buffer : canvas.pageBuffers()) {
        bytes += qint64(buffer.width()) * buffer.height() * 4;
    }
    return bytes;
}

}

void TestTabs::initTestCase()
{
    prepareAppTests();
}

void TestTabs::init()
{
    settingsOfANewUser();
    emptyRecoveryFolder();
}

void TestTabs::oneDocumentShowsNoTabs()
{
    TabWindow w;
    QCOMPARE(w.tabs->count(), 1);
    QVERIFY(!w.bar->isVisible());
    const QSize view = w.canvas()->scrollArea()->viewport()->size();
    w.drawHere(100);
    w.window.newFile();
    QCOMPARE(w.tabs->count(), 2);
    QVERIFY(w.bar->isVisible());
    w.tabs->closeTab(1);
    QCOMPARE(w.tabs->count(), 1);
    QVERIFY(!w.bar->isVisible());
    QTRY_COMPARE(w.canvas()->scrollArea()->viewport()->size(), view);
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.window.close();
}

void TestTabs::newAndOpenedFilesComeInTabsOfTheirOwn()
{
    QTemporaryDir dir;
    TabWindow w;
    w.drawHere(100);
    Widget *first = w.canvas();
    w.window.newFile(); // nothing is asked: the other document stays open
    Widget *second = w.canvas();
    QVERIFY(second != first);
    QVERIFY(second->editor().document().docName().isEmpty());
    QCOMPARE(w.elements(), size_t(0));
    // It is as large as the view, its page as wide, as in a window of its own.
    QCOMPARE(second->size(), second->scrollArea()->viewport()->size());
    const qreal zoom = second->zoom();
    second->zoomFitWidth();
    QCOMPARE(second->zoom(), zoom);
    QCOMPARE(second->scrollArea()->verticalScrollBar()->value(), 0);

    w.drawHere(200);
    w.open(savedDocument(dir, QStringLiteral("three.qink"), 3));
    QCOMPARE(w.tabs->count(), 3);
    QCOMPARE(w.elements(), size_t(3));
    QCOMPARE(w.canvas()->editor().document().docName(), QStringLiteral("three"));
    QCOMPARE(w.tabs->currentIndex(), 2);
    QVERIFY(first->editor().isModified());
    QVERIFY(second->editor().isModified());

    // A new tab comes beside the one shown.
    w.tabs->showTab(0);
    w.window.newFile();
    QCOMPARE(w.tabs->currentIndex(), 1);
    const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
    w.window.close();
    QVERIFY(!w.window.isVisible());
}

// A new document without anything in it makes room for the file opened, as the start of QInk does.
void TestTabs::aDocumentNotStartedIsReplaced()
{
    QTemporaryDir dir;
    TabWindow w;
    w.window.newFile();
    QCOMPARE(w.tabs->count(), 1);
    w.open(savedDocument(dir, QStringLiteral("one.qink"), 1));
    QCOMPARE(w.tabs->count(), 1);
    QCOMPARE(w.elements(), size_t(1));
}

void TestTabs::aFileOpenInATabIsShownThere()
{
    QTemporaryDir dir;
    const QString one = savedDocument(dir, QStringLiteral("one.qink"), 1);
    const QString two = savedDocument(dir, QStringLiteral("two.qink"), 2);
    TabWindow w;
    w.open(one);
    Widget *shownFirst = w.canvas();
    w.open(two);
    QCOMPARE(w.tabs->count(), 2);
    w.open(one);
    QCOMPARE(w.tabs->count(), 2);
    QCOMPARE(w.canvas(), shownFirst);
    // From another window, this one comes to the front with that tab.
    TabWindow other;
    other.drawHere(100);
    other.open(two);
    QCOMPARE(other.tabs->count(), 1);
    QCOMPARE(w.elements(), size_t(2));
    QTRY_VERIFY(w.window.isActiveWindow());
    // The one shown is read again, asking first for what was changed.
    w.drawHere(300);
    QCOMPARE(w.elements(), size_t(3));
    {
        const auto answering = answerModals({chooseFile(two), clickButton(QMessageBox::Discard)});
        openFile(w.window);
    }
    QCOMPARE(w.tabs->count(), 2);
    QCOMPARE(w.elements(), size_t(2));
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    other.window.close();
}

void TestTabs::aFileThatDoesNotOpenLeavesNoTab()
{
    QTemporaryDir dir;
    const QString broken = dir.filePath(QStringLiteral("broken.qink"));
    QFile file(broken);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("this is no document");
    file.close();
    TabWindow w;
    w.drawHere(100);
    Widget *canvas = w.canvas();
    {
        const auto answering = answerModals({chooseFile(broken), clickButton(QMessageBox::Ok)});
        openFile(w.window);
    }
    QCOMPARE(w.tabs->count(), 1);
    QCOMPARE(w.canvas(), canvas);
    QCOMPARE(w.elements(), size_t(1));
    w.window.undo();
    QCOMPARE(w.elements(), size_t(0));
}

void TestTabs::cancelledImportLeavesNoTab()
{
    TabWindow w;
    w.drawHere(100);
    const auto answering = answerModals({[](QWidget *modal) {
        static_cast<QDialog *>(modal)->reject();
    }});
    w.trigger(QStringLiteral("Import Xournal++ or Xournal File…"));
    QCOMPARE(w.tabs->count(), 1);
    QCOMPARE(w.elements(), size_t(1));
    w.window.undo();
}

void TestTabs::eachTabKeepsItsOwnPagesZoomPlaceUndoAndSelection()
{
    TabWindow w;
    w.drawHere(100);
    w.drawHere(200);
    Widget *first = w.canvas();
    for (int i = 0; i < 3; ++i) {
        first->pageAddEnd();
    }
    first->zoomTo(1.7);
    QScrollBar *bar = first->scrollArea()->verticalScrollBar();
    bar->setValue(bar->maximum() / 2);
    const int place = bar->value();
    const size_t page = first->currentPage();

    w.window.newFile();
    QAction *undo = w.window.quickMenuActions().undo;
    QAction *redo = w.window.quickMenuActions().redo;
    QVERIFY(!undo->isEnabled());
    w.drawHere(100);
    QVERIFY(undo->isEnabled());
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->currentState(), Widget::State::SELECTED);
    Widget *second = w.canvas();
    QVERIFY(w.window.quickMenuActions().cut->isEnabled());

    w.tabs->showTab(0);
    QCOMPARE(w.canvas(), first);
    QCOMPARE(first->editor().document().pages.size(), size_t(4));
    QCOMPARE(first->zoom(), 1.7);
    QCOMPARE(bar->value(), place);
    QCOMPARE(first->currentPage(), page);
    QVERIFY(!w.window.quickMenuActions().cut->isEnabled());
    for (int i = 0; i < 4; ++i) { // the three pages, and a stroke
        undo->trigger();
    }
    QCOMPARE(w.elements(), size_t(1));
    QVERIFY(redo->isEnabled());

    w.tabs->showTab(1);
    QCOMPARE(second->currentState(), Widget::State::SELECTED);
    QCOMPARE(second->editor().selection().elements().size(), size_t(1));
    QVERIFY(!second->editor().selection().buffer().isNull());
    QVERIFY(!redo->isEnabled());
    QVERIFY(w.window.quickMenuActions().cut->isEnabled());
    const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
    w.window.close();
}

void TestTabs::textBeingWrittenIsFinishedAsItsTabGoes()
{
    TabWindow w;
    w.window.setTool(Widget::Tool::TEXT);
    w.widget = w.canvas();
    w.pen(QEvent::MouseButtonPress, {100, 100});
    w.pen(QEvent::MouseButtonRelease, {100, 100});
    QTRY_VERIFY(QApplication::focusWidget());
    QTest::keyClicks(QApplication::focusWidget(), QStringLiteral("note"));
    QVERIFY(w.canvas()->hasUnsavedText());
    w.window.newFile();
    QCOMPARE(w.tabs->count(), 2);
    w.tabs->showTab(0);
    QVERIFY(!w.canvas()->hasUnsavedText());
    QCOMPARE(w.elements(), size_t(1));
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.window.close();
}

void TestTabs::theTabsShareHowTheUserDraws()
{
    TabWindow w;
    w.drawHere(100);
    w.window.newFile();
    w.drawHere(100);
    w.canvas()->selectAll(); // it is not changed by what is chosen in the other tab
    const QColor before = static_cast<const QInkDoc::Stroke *>(w.canvas()->editor().selection().elements().front().get())->color;

    w.tabs->showTab(0);
    w.window.setTool(Widget::Tool::HIGHLIGHTER);
    w.window.setPenColor(Qt::red);
    w.canvas()->setPenWidth(5.5);
    w.canvas()->setShapeFill(128);
    w.window.windowActions().applyPressure(false);
    w.window.windowActions().applyPenCursor(Widget::Cursor::DOT);
    const PenButtons::Action undoes{PenButtons::Action::Kind::Undo};
    w.window.windowActions().applyButtonAction(PenButtons::Button::First, undoes);
    w.window.snapToGrid();

    w.tabs->showTab(1);
    Widget *second = w.canvas();
    QCOMPARE(second->chosenTool(), Widget::Tool::HIGHLIGHTER);
    QCOMPARE(second->penStyle().color, QColor(Qt::red));
    QCOMPARE(second->penStyle().width, 5.5);
    QCOMPARE(second->penStyle().fill, 128);
    QVERIFY(!second->pressureEnabled());
    QCOMPARE(second->penCursor(), Widget::Cursor::DOT);
    QCOMPARE(second->buttonAction(PenButtons::Button::First), undoes);
    QVERIFY(second->snappingToGrid());
    QVERIFY(w.window.toolAction(Widget::Tool::HIGHLIGHTER)->isChecked());
    QCOMPARE(w.canvas()->currentState(), Widget::State::SELECTED);
    QCOMPARE(static_cast<const QInkDoc::Stroke *>(second->editor().selection().elements().front().get())->color, before);
    QVERIFY(second->editor().undoStack().undoText() != QStringLiteral("Change Color"));

    // A new one starts with them too.
    w.window.newFile();
    QCOMPARE(w.canvas()->chosenTool(), Widget::Tool::HIGHLIGHTER);
    QCOMPARE(w.canvas()->penStyle().color, QColor(Qt::red));
    QVERIFY(w.canvas()->snappingToGrid());
    const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
    w.window.close();
}

void TestTabs::onlyTheTabShownKeepsPictures()
{
    TabWindow w;
    w.drawHere(100);
    Widget *first = w.canvas();
    first->selectAll();
    QVERIFY(bytesOfPictures(*first) > 0);
    w.window.newFile();
    QCOMPARE(bytesOfPictures(*first), qint64(0));
    QVERIFY(first->editor().selection().buffer().isNull());
    first->updateAllPageBuffers(); // as a change of the display's scale asks for
    QCOMPARE(bytesOfPictures(*first), qint64(0));
    QVERIFY(bytesOfPictures(*w.canvas()) > 0);
    w.tabs->showTab(0);
    QVERIFY(bytesOfPictures(*first) > 0);
    QVERIFY(first->pageRenderer().current(0, {first->zoom(), first->devicePixelRatioF()}));
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.window.close();
}

void TestTabs::theWindowFollowsTheTabShown()
{
    QTemporaryDir dir;
    TabWindow w;
    w.open(savedDocument(dir, QStringLiteral("one.qink"), 1));
    w.canvas()->setRulerShown(true);
    QAction *ruler = actionNamed(w.window, u"&Ruler");
    QVERIFY(ruler);
    QVERIFY(ruler->isChecked());
    w.window.newFile();
    QVERIFY(!ruler->isChecked()); // it lies on a page of the other
    Widget *second = w.canvas();
    second->pageAddEnd();
    const auto text = [&w](const char *name) {
        return w.window.findChild<QLabel *>(QLatin1String(name))->text();
    };
    QVERIFY(w.window.windowTitle().contains(QStringLiteral("untitled")));
    QVERIFY(w.window.isWindowModified());
    QVERIFY2(text("pageStatus").contains(QStringLiteral("/ 2")), qPrintable(text("pageStatus")));
    QCOMPARE(text("savedStatus"), QStringLiteral("Unsaved"));

    w.tabs->showTab(0);
    QVERIFY(ruler->isChecked());
    QVERIFY(w.window.windowTitle().contains(QStringLiteral("one")));
    QVERIFY(!w.window.isWindowModified());
    QVERIFY2(text("pageStatus").contains(QStringLiteral("/ 1")), qPrintable(text("pageStatus")));
    QCOMPARE(text("savedStatus"), QStringLiteral("Saved"));
    // What changes out of sight does not show in the window.
    second->undo();
    second->zoomTo(3.0);
    QVERIFY2(text("pageStatus").contains(QStringLiteral("/ 1")), qPrintable(text("pageStatus")));
    w.canvas()->zoomTo(2.0);
    w.window.zoomRealSize();
    QVERIFY(w.canvas()->zoom() != 2.0);
    QCOMPARE(second->zoom(), 3.0);
}

void TestTabs::thePanelShowsThePagesOfTheTabShown()
{
    TabWindow w;
    w.window.findChild<SidePanel *>()->show();
    auto *list = w.window.findChild<PageList *>();
    QTRY_VERIFY(list->isVisible());
    w.canvas()->pageAddEnd();
    w.canvas()->pageAddEnd();
    QTRY_VERIFY(list->isThumbnailCurrent(0));
    Widget *first = w.canvas();
    w.window.newFile();
    QVERIFY(list->thumbnailRect(1).isEmpty());
    QTRY_VERIFY(list->isThumbnailCurrent(0));
    w.canvas()->pageAddEnd();
    QVERIFY(!list->thumbnailRect(1).isEmpty());
    first->pageAddEnd(); // out of sight
    QVERIFY(list->thumbnailRect(2).isEmpty());
    // A page clicked and moved is that of the tab shown.
    Q_EMIT list->pageMoveRequested(0, 1);
    QCOMPARE(first->editor().undoStack().index(), 3);
    QCOMPARE(w.canvas()->editor().undoStack().index(), 2);
    Q_EMIT list->pageClicked(1);
    QCOMPARE(w.canvas()->currentPage(), size_t(1));

    w.tabs->showTab(0);
    QVERIFY(!list->thumbnailRect(3).isEmpty());
    QTRY_VERIFY(list->isThumbnailCurrent(0));
    // Closed, its pages are not asked for any more.
    {
        const auto answering = answerNextMessageBox(QMessageBox::Discard);
        w.tabs->closeTab(0);
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(list->thumbnailRect(2).isEmpty());
    QTRY_VERIFY(list->isThumbnailCurrent(w.canvas()->currentPage()));
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.window.close();
}

void TestTabs::tabsTellNameAndUnsavedWork()
{
    QTemporaryDir dir;
    const QString fileName = savedDocument(dir, QStringLiteral("one.qink"), 1);
    TabWindow w;
    w.open(fileName);
    w.window.newFile();
    QCOMPARE(w.bar->tabText(0), QStringLiteral("one"));
    QCOMPARE(w.bar->tabText(1), QStringLiteral("untitled"));
    QCOMPARE(w.bar->tabToolTip(0), QDir::toNativeSeparators(fileName));
    w.drawHere(100);
    QCOMPARE(w.bar->tabText(1), QStringLiteral("untitled*"));
    QVERIFY(w.window.saveAs(dir.filePath(QStringLiteral("two.qink")), MainWindow::SaveWait::Yes));
    QCOMPARE(w.bar->tabText(1), QStringLiteral("two"));
    // Saved while another tab shows.
    w.drawHere(200);
    w.window.saveFile();
    w.tabs->showTab(0);
    QTRY_COMPARE(w.bar->tabText(1), QStringLiteral("two"));
    QCOMPARE(elementsInFile(dir.filePath(QStringLiteral("two.qink"))), size_t(2));
}

void TestTabs::namesAreShownAsTheyAre()
{
    QTemporaryDir dir;
#ifdef Q_OS_WIN
    const QString name = QStringLiteral("a & b");
#else
    const QString name = QStringLiteral("a & <b>b");
#endif
    TabWindow w;
    w.open(savedDocument(dir, name + QStringLiteral(".qink"), 1));
    w.window.newFile();
    QCOMPARE(w.bar->tabText(0), QString(name).replace(QLatin1Char('&'), QLatin1String("&&")));
    QVERIFY(!Qt::mightBeRichText(w.bar->tabToolTip(0)) || w.bar->tabToolTip(0).contains(QStringLiteral("&lt;b&gt;")));
}

void TestTabs::tabsAreMovedAndStepped()
{
    TabWindow w;
    for (int i = 0; i < 2; ++i) {
        w.drawHere(100);
        w.window.newFile();
    }
    w.drawHere(100);
    w.drawHere(200); // the third has two
    QCOMPARE(w.tabs->currentIndex(), 2);
    w.trigger(QStringLiteral("Next Tab"));
    QCOMPARE(w.tabs->currentIndex(), 0);
    w.trigger(QStringLiteral("Previous Tab"));
    QCOMPARE(w.tabs->currentIndex(), 2);
    QCOMPARE(w.elements(), size_t(2));
    w.bar->moveTab(2, 0);
    QCOMPARE(w.tabs->currentIndex(), 0);
    QCOMPARE(w.elements(), size_t(2));
    w.tabs->showTab(1);
    QCOMPARE(w.elements(), size_t(1));
    w.tabs->showTab(0);
    QCOMPARE(w.elements(), size_t(2));
    const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
    w.window.close();
}

void TestTabs::closingATabAsksToSaveIt()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    QTemporaryDir dir;
    const QString fileName = savedDocument(dir, QStringLiteral("one.qink"), 1);
    TabWindow w;
    w.open(fileName);
    w.window.newFile();
    w.drawHere(100);
    const QPointer<Widget> second = w.canvas();
    {
        const auto answering = answerNextMessageBox(QMessageBox::Cancel);
        w.trigger(QStringLiteral("Close Tab"));
    }
    QCOMPARE(w.tabs->count(), 2);
    QCOMPARE(w.canvas(), second.data());
    QCOMPARE(w.elements(), size_t(1));
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    {
        const auto answering = answerNextMessageBox(QMessageBox::Discard);
        w.trigger(QStringLiteral("Close Tab"));
    }
    QCOMPARE(w.tabs->count(), 1);
    QCOMPARE(w.canvas()->editor().document().docName(), QStringLiteral("one"));
    QTRY_VERIFY(!second);
    QVERIFY(recoveryCopies(folder).isEmpty());
    QCOMPARE(::elementsInCopy(folder + QStringLiteral("/discarded")), size_t(1));

    // Saved as it closes, by its button on the bar.
    w.drawHere(200);
    w.window.newFile();
    {
        const auto answering = answerNextMessageBox(QMessageBox::Save);
        Q_EMIT w.bar->tabCloseRequested(0);
    }
    QCOMPARE(w.tabs->count(), 1);
    QCOMPARE(elementsInFile(fileName), size_t(2));
    QCOMPARE(w.elements(), size_t(0));
}

void TestTabs::closingATabOutOfSightShowsItToAsk()
{
    TabWindow w;
    w.drawHere(100);
    Widget *first = w.canvas();
    w.window.newFile();
    w.window.newFile(); // not started: no other comes
    QCOMPARE(w.tabs->count(), 2);
    Widget *second = w.canvas();
    Widget *shown = nullptr;
    {
        const auto answering = answerModals({[&](QWidget *modal) {
            shown = w.canvas();
            clickButton(QMessageBox::Discard)(modal);
        }});
        w.tabs->closeTab(0);
    }
    QCOMPARE(shown, first);
    QCOMPARE(w.canvas(), second); // as before
    QCOMPARE(w.tabs->count(), 1);
}

void TestTabs::closingTheLastTabClosesTheWindow()
{
    TabWindow w;
    w.drawHere(100);
    {
        const auto answering = answerNextMessageBox(QMessageBox::Cancel);
        w.trigger(QStringLiteral("Close Tab"));
    }
    QVERIFY(w.window.isVisible());
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.trigger(QStringLiteral("Close Tab"));
    QVERIFY(!w.window.isVisible());
}

void TestTabs::closingTheWindowAsksForEachTab()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    QTemporaryDir dir;
    const QString fileName = savedDocument(dir, QStringLiteral("one.qink"), 1);
    TabWindow w;
    w.open(fileName);
    w.drawHere(200);
    w.window.newFile();
    w.drawHere(100);
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    w.open(savedDocument(dir, QStringLiteral("three.qink"), 3)); // nothing to ask for
    QStringList asked;
    const auto note = [&](QMessageBox::StandardButton button) {
        return [&, button](QWidget *modal) {
            asked << w.canvas()->editor().document().docName();
            clickButton(button)(modal);
        };
    };
    const auto answering = answerModals({note(QMessageBox::Save), note(QMessageBox::Discard)});
    w.window.close();
    QVERIFY(!w.window.isVisible());
    QCOMPARE(asked, QStringList({QStringLiteral("one"), QString()}));
    QCOMPARE(elementsInFile(fileName), size_t(2));
    QVERIFY(recoveryCopies(folder).isEmpty());
    QCOMPARE(::elementsInCopy(folder + QStringLiteral("/discarded")), size_t(1));
}

// Also Discard for one is taken back when another is not to close.
void TestTabs::cancelInOneTabKeepsAll()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    TabWindow w;
    w.drawHere(100);
    w.window.newFile();
    w.drawHere(100);
    w.drawHere(200);
    for (const bool quitting : {false, true}) {
        const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Cancel)});
        if (quitting) {
            QVERIFY(!w.window.askToQuit());
            w.window.stayOpen();
        } else {
            w.window.close();
        }
        QVERIFY(w.window.isVisible());
        QCOMPARE(w.tabs->count(), 2);
        for (int i = 0; i < 2; ++i) {
            w.tabs->showTab(i);
            QVERIFY(w.canvas()->editor().isModified());
            w.window.autosave().writeNow();
            w.window.autosave().finish();
        }
        QCOMPARE(recoveryCopies(folder).size(), 2);
        QVERIFY(QDir(folder + QStringLiteral("/discarded")).entryList(QDir::Files).isEmpty());
    }
    // Asked by quitting, it closes without asking again.
    {
        const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
        QVERIFY(w.window.askToQuit());
    }
    w.window.close();
    QVERIFY(!w.window.isVisible());
    QVERIFY(recoveryCopies(folder).isEmpty());
}

void TestTabs::everyTabHasItsRecoveryCopy()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    TabWindow w;
    w.drawHere(100);
    Autosave &first = w.window.autosave();
    w.window.newFile(); // the tab left is out of sight: its work is kept at once
    first.finish();
    QCOMPARE(recoveryCopies(folder).size(), 1);
    w.drawHere(100);
    Autosave &second = w.window.autosave();
    QVERIFY(&first != &second);
    w.tabs->showTab(0);
    second.finish();
    QCOMPARE(recoveryCopies(folder).size(), 2);
    const auto answering = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
    w.window.close();
}

void TestTabs::aWindowGoneUnclosedKeepsTheWorkOfAllTabs()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    {
        TabWindow w;
        w.drawHere(100);
        w.window.newFile();
        w.drawHere(100);
        w.tabs->showTab(0);
        w.drawHere(200);
    }
    QCOMPARE(recoveryCopies(folder).size(), 2);
    size_t elements = 0;
    for (const QString &copy : recoveryCopies(folder)) {
        elements += elementsInFile(QDir(folder).filePath(copy));
    }
    QCOMPARE(elements, size_t(3));
}

void TestTabs::windowShowingFindsATabOutOfSight()
{
    QTemporaryDir dir;
    const QString one = savedDocument(dir, QStringLiteral("one.qink"), 1);
    TabWindow w;
    w.open(one);
    w.open(savedDocument(dir, QStringLiteral("two.qink"), 2));
    QCOMPARE(w.elements(), size_t(2));
    QCOMPARE(MainWindow::windowShowing(one), &w.window);
    MainWindow::openFromSystem(one);
    QCOMPARE(w.elements(), size_t(1));
    QCOMPARE(w.tabs->count(), 2);
}

// Loaded while its view has no size yet, and shown from its top, fitted to the width, as in a window
// of its own.
void TestTabs::anOpenedFileStartsAtItsFirstPage()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("long.qink"));
    QInkDoc::Document document;
    document.pages = QInkDoc::PageList(std::vector<QInkDoc::Page>(8));
    document.pages.edit(3).setWidth(1200);
    QVERIFY(document.saveQInk(fileName));
    TabWindow w;
    w.window.resize(1000, 700);
    w.drawHere(100);
    for (const QString &opened : {fileName, savedDocument(dir, QStringLiteral("short.qink"), 1)}) {
        w.open(opened);
        QCOMPARE(w.canvas()->scrollArea()->verticalScrollBar()->value(), 0);
        QCOMPARE(w.canvas()->currentPage(), size_t(0));
    }
    w.tabs->showTab(0);
    w.window.undo();
}

// So that the pen draws as wide on the screen as in the tab before.
void TestTabs::aNewTabOpensAtTheZoomOfTheOneBefore()
{
    QTemporaryDir dir;
    TabWindow w;
    w.drawHere(100);
    w.canvas()->zoomTo(1.3);
    w.window.newFile();
    QCOMPARE(w.tabs->count(), 2);
    QCOMPARE(w.canvas()->zoom(), 1.3);
    // A file opened in the place of a new document that is not the only one.
    w.canvas()->zoomTo(1.7);
    w.open(savedDocument(dir, QStringLiteral("one.qink"), 1));
    QCOMPARE(w.tabs->count(), 2);
    QCOMPARE(w.canvas()->zoom(), 1.7);
    // A file opened in a tab of its own.
    w.canvas()->zoomTo(0.8);
    w.open(savedDocument(dir, QStringLiteral("two.qink"), 2));
    QCOMPARE(w.tabs->count(), 3);
    QCOMPARE(w.canvas()->zoom(), 0.8);
    // Each keeps its own.
    w.tabs->showTab(0);
    QCOMPARE(w.canvas()->zoom(), 1.3);
    w.window.undo();
}

void TestTabs::oneDocumentOpensFittedToTheWidth()
{
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("wide.qink"));
    QInkDoc::Document document;
    document.pages = QInkDoc::PageList(std::vector<QInkDoc::Page>(3));
    document.pages.edit(2).setWidth(1200); // the fit is of the first page, not of the widest
    QVERIFY(document.saveQInk(fileName));
    TabWindow w;
    w.canvas()->zoomTo(0.5);
    w.open(fileName);
    QCOMPARE(w.tabs->count(), 1);
    const qreal zoom = w.canvas()->zoom();
    QVERIFY(zoom > 0.5);
    w.canvas()->zoomFitWidth();
    QCOMPARE(w.canvas()->zoom(), zoom);
}

void TestTabs::aTabIsLaidOutForTheSizeTheWindowHasNow()
{
    TabWindow w;
    w.window.resize(700, 600);
    w.drawHere(100);
    Widget *first = w.canvas();
    w.window.newFile();
    w.window.resize(1000, 800);
    QCoreApplication::processEvents();
    w.tabs->showTab(0);
    QCOMPARE(first->size(), first->scrollArea()->viewport()->size());
    QCOMPARE(first->scrollArea()->size(), w.tabs->size() - QSize(0, w.bar->height()));
    QVERIFY(first->pageRenderer().current(0, {first->zoom(), first->devicePixelRatioF()}));
    w.window.undo();
}

// A box that says a save failed would take the rest of a stroke: it waits for the pen, also where
// that writes in another tab.
void TestTabs::aFailedSaveOutOfSightWaitsForThePen()
{
    QTemporaryDir dir;
    TabWindow w;
    w.drawHere(100);
    Autosave &first = w.window.autosave();
    Blocker blocker;
    blocker.block(first.writer());
    QVERIFY(w.window.saveAs(notAFolder(dir) + QStringLiteral("/lost.qink")));
    w.window.newFile();
    w.widget = w.canvas();
    w.pen(QEvent::MouseButtonPress, {100, 100});
    w.pen(QEvent::MouseMove, {150, 110});
    blocker.release.release();
    QTRY_VERIFY(!first.isSaving());
    QVERIFY(!QApplication::activeModalWidget());
    QString told;
    const auto answering = answerModals({[&told](QWidget *modal) {
                                             told = static_cast<QMessageBox *>(modal)->text();
                                             clickButton(QMessageBox::Ok)(modal);
                                         },
                                         clickButton(QMessageBox::Discard),
                                         clickButton(QMessageBox::Discard)});
    w.pen(QEvent::MouseButtonRelease, {200, 120});
    QTRY_VERIFY(told.contains(QStringLiteral("lost.qink")));
    QCOMPARE(w.elements(), size_t(1));
    QTRY_VERIFY(!QApplication::activeModalWidget());
    w.window.close();
}

// Another window can show another tab of this one while the dialog is open.
void TestTabs::pageSettingsStayWithTheirDocument()
{
    TabWindow w;
    w.drawHere(100);
    Widget *first = w.canvas();
    w.window.newFile();
    Widget *second = w.canvas();
    second->pageAddEnd();
    w.tabs->showTab(0);
    const auto answering = answerModals({[&w](QWidget *modal) {
                                             auto *dialog = qobject_cast<PageSettingsDialog *>(modal);
                                             QVERIFY(dialog);
                                             w.tabs->showTab(1);
                                             dialog->findChild<QLineEdit *>(QStringLiteral("width"))->setText(QStringLiteral("400"));
                                             dialog->findChild<QCheckBox *>(QStringLiteral("applyToAll"))->setChecked(true);
                                             static_cast<QDialog *>(dialog)->accept();
                                         },
                                         clickButton(QMessageBox::Discard),
                                         clickButton(QMessageBox::Discard)});
    w.window.pageSettings();
    QCOMPARE(second->editor().undoStack().count(), 1);
    QCOMPARE(first->editor().undoStack().count(), 2);
    w.window.close();
}

void TestTabs::aPolygonBegunEndsAsItsTabGoes()
{
    TabWindow w;
    w.drawHere(100);
    Widget *first = w.canvas();
    w.window.newFile();
    w.tabs->showTab(0);
    w.window.setTool(Widget::Tool::POLYGON);
    w.widget = first;
    for (const QPointF corner : {QPointF(100, 40), QPointF(200, 40), QPointF(200, 90)}) {
        w.pen(QEvent::MouseButtonPress, corner);
        w.pen(QEvent::MouseButtonRelease, corner);
    }
    w.tabs->showTab(1);
    QCOMPARE(first->editor().document().pages.at(0).elements().size(), size_t(2));
    const int steps = first->editor().undoStack().count();
    w.window.setTool(Widget::Tool::PEN);
    w.tabs->showTab(0);
    QCOMPARE(first->editor().undoStack().count(), steps);
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.window.close();
}

void TestTabs::inputIsBackAfterASwitchUnderTheQuickMenu()
{
    TabWindow w;
    w.drawHere(100);
    Widget *first = w.canvas();
    w.window.newFile();
    w.tabs->showTab(0);
    first->disableInput(); // as the quick menu does while it is open
    w.tabs->showTab(1);
    w.window.quickmenuClose();
    w.tabs->showTab(0);
    QVERIFY(first->inputEnabled());
    w.window.undo();
}

void TestTabs::noPdfPicturesAreKeptOutOfSight()
{
    QTemporaryDir dir;
    TabWindow w;
    w.window.findChild<SidePanel *>()->show();
    auto *list = w.window.findChild<PageList *>();
    Widget *first = w.canvas();
    QSemaphore started;
    QSemaphore go;
    first->pdfQueue().setRenderFunction([&](const QInkDoc::PdfRef &, int, QSize size, const std::atomic<bool> &) {
        started.release();
        go.acquire();
        QImage image(size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::red);
        return image;
    });
    QVERIFY(w.window.loadFile(redSquarePdf(dir)));
    started.acquire(); // its page is being drawn
    QTRY_VERIFY(list->pdfQueue().cachedBytes() > 0);
    w.window.findChild<SidePanel *>()->hide();
    w.window.newFile();
    go.release(1000);
    QTRY_COMPARE(first->pdfQueue().renderedCount(), 1);
    QCoreApplication::processEvents();
    QCOMPARE(first->pdfQueue().cachedBytes(), qint64(0));
    QCOMPARE(list->pdfQueue().cachedBytes(), qint64(0));
    QTRY_COMPARE(list->pdfQueue().readerCount(), 0);
    w.tabs->showTab(0);
    QTRY_VERIFY(first->pdfQueue().cachedBytes() > 0);
    const auto answering = answerNextMessageBox(QMessageBox::Discard);
    w.window.close();
}

void TestTabs::cancelledReadingLeavesNoTab()
{
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    TabWindow w;
    w.drawHere(100);
    bool cancelled = false;
    connect(w.tabs, &DocumentTabs::sessionMade, &w.window, [&](DocumentSession *session) {
        session->setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
            if (auto *dialog = w.window.findChild<QProgressDialog *>()) {
                dialog->findChild<QPushButton *>()->click();
                cancelled = true;
            }
            return QByteArray("secret");
        });
    });
    w.open(pdf);
    QVERIFY(cancelled);
    QCOMPARE(w.tabs->count(), 1);
    QCOMPARE(w.elements(), size_t(1));
    w.window.undo();
}

void TestTabs::closingTheWindowStopsTheReadingOfANewTab()
{
    QTemporaryDir dir;
    const QString pdf = pdfFile(dir, QStringLiteral("locked.pdf"), {QSizeF(200, 300)}, "secret");
    TabWindow w;
    w.open(savedDocument(dir, QStringLiteral("one.qink"), 1));
    std::optional<bool> closed;
    connect(w.tabs, &DocumentTabs::sessionMade, &w.window, [&](DocumentSession *session) {
        session->setPasswordPrompt([&](const QString &, bool) -> std::optional<QByteArray> {
            closed = w.window.close();
            return QByteArray("secret");
        });
    });
    w.open(pdf);
    QCOMPARE(closed, std::optional<bool>(false));
    QCOMPARE(w.tabs->count(), 1);
    QTRY_VERIFY(!w.window.isVisible());
}

// The side panel's own tabs take them then, as before.
void TestTabs::tabKeysAreFreeWithOneDocument()
{
    TabWindow w;
    QAction *next = actionNamed(w.window, u"Next Tab");
    QAction *previous = actionNamed(w.window, u"Previous Tab");
    QVERIFY(!next->isEnabled());
    QVERIFY(!previous->isEnabled());
    w.drawHere(100);
    w.window.newFile();
    QVERIFY(next->isEnabled());
    QVERIFY(previous->isEnabled());
    w.tabs->closeTab(1);
    QVERIFY(!next->isEnabled());
    w.window.undo();
}

QTEST_MAIN(TestTabs)
#include "tst_tabs.moc"
