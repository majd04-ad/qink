// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the side panel: the list of pages with its thumbnails, the saved drawings, and where the
// panel was when a window opens again.

#include "answermodals.h"
#include "app/appsettings.h"
#include "app/canvas/widget.h"
#include "app/panels/pagelist.h"
#include "app/panels/savedlist.h"
#include "app/panels/sidepanel.h"
#include "app/panels/snippetstore.h"
#include "app/ui/mainwindow.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/container.h"
#include "core/formats/qinkdoc.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "panelwindow.h"
#include "savingwindow.h"

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>
#include <QTouchEvent>

#include <algorithm>
#include <optional>

class TestSidePanel : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void sidePanelRememberedWithTheWindow();
    void sidePanelHiddenAndToggled();
    void sidePanelNeverCoversThePages();
    void savedTabShowsItemsNewestFirst();
    void savedItemCopiedPastes();
    void savedItemDeletedAfterAsking();
    void savedItemGoneMeanwhileIsNotAskedAbout();
    void saveToSidePanelKeepsAndShows();
    void nothingSelectedIsNotKept();
    void sidePanelNeverFloats();
    void savedThumbnailsWaitWhileTheCanvasIsBusy();
    void savedItemDroppedWhileWritingTextLands();
    void failedKeepIsSaidInTheStatusBar();
    void pageListShowsEveryPageInOrder();
    void narrowPagesThumbnailIsBounded();
    void pageListFollowsTheView();
    void thumbnailsDrawnOnlyInSightAndWhenIdle();
    void thumbnailsWaitWhileFingersPanTheCanvas();
    void thumbnailsWaitWhileWritingText();
    void changeWhileBusyStartsNoTimer();
    void shownSelectionStaysInItsThumbnail();
    void thumbnailsFarOutOfSightAreDropped();
    void thumbnailsWaitForAStrokeBegunBeforeTheyWereDue();
    void otherPixelRatioDrawsThumbnailsAgain();
    void tappingAThumbnailJumps();
};

void TestSidePanel::initTestCase()
{
    prepareAppTests();
}

void TestSidePanel::sidePanelRememberedWithTheWindow()
{
    const auto forget = [] {
        AppSettings().remove(QStringLiteral("MainWindow/windowState"));
        AppSettings().remove(QStringLiteral("MainWindow/sidePanelTab"));
    };
    forget();
    auto forgetAfter = qScopeGuard(forget);
    {
        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *panel = window.findChild<SidePanel *>();
        window.addDockWidget(Qt::RightDockWidgetArea, panel);
        panel->show();
        panel->tabs()->setCurrentIndex(1);
        QTRY_VERIFY(panel->isVisible());
        window.close();
    }
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    QTRY_VERIFY(panel->isVisible());
    QCOMPARE(window.dockWidgetArea(panel), Qt::RightDockWidgetArea);
    QCOMPARE(panel->tabs()->currentIndex(), 1); // Saved
}

namespace
{

QList<qreal> a4Pages(int count)
{
    return QList<qreal>(count, 842.0);
}

}

// In a narrow window (a 2-in-1 turned upright) the open panel sits beside the pages, never over
// them: what lies under it is out of the view.
void TestSidePanel::sidePanelNeverCoversThePages()
{
    MainWindow window;
    window.resize(1200, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    actionNamed(window, u"Side &Panel")->trigger();
    QTRY_VERIFY(panel->isVisible());
    for (const int width : {1200, 800, 600, 500, 400, 300}) {
        window.resize(width, 900);
        QTRY_COMPARE(window.width(), std::max(width, window.minimumSizeHint().width()));
        QWidget *viewport = window.findChild<Widget *>()->parentWidget(); // the pages' view
        const QRect viewRect(viewport->mapTo(&window, QPoint()), viewport->size());
        const QRect panelRect(panel->mapTo(&window, QPoint()), panel->size());
        QVERIFY2(!viewRect.intersects(panelRect), qPrintable(QStringLiteral("width %1").arg(width)));
    }
}

void TestSidePanel::sidePanelHiddenAndToggled()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    QVERIFY(panel);
    QVERIFY(!panel->isVisible());
    QAction *toggle = actionNamed(window, u"Side &Panel");
    QVERIFY(toggle);
    QVERIFY(!toggle->isChecked());
    QCOMPARE(toggle->shortcut(), QKeySequence(Qt::Key_F9));
    // The first button of the top toolbar.
    auto *fileToolBar = window.findChild<QToolBar *>(QStringLiteral("fileToolBar"));
    QCOMPARE(fileToolBar->actions().first(), toggle);
    QCOMPARE(window.dockWidgetArea(panel), Qt::LeftDockWidgetArea);

    toggle->trigger();
    QTRY_VERIFY(panel->isVisible());
    QVERIFY(toggle->isChecked());
    QCOMPARE(panel->tabs()->tabText(0), QStringLiteral("Pages"));
    toggle->trigger();
    QTRY_VERIFY(!panel->isVisible());
    QVERIFY(!toggle->isChecked());
}

void TestSidePanel::pageListShowsEveryPageInOrder()
{
    PanelWindow w({842, 400, 1200});
    for (size_t i = 0; i < 3; ++i) {
        const QRectF rect = w.list->thumbnailRect(i);
        const QInkDoc::Page &page = w.canvas->editor().document().pages.at(i);
        QVERIFY2(qAbs(rect.height() - rect.width() * page.height() / page.width()) < 1, qPrintable(QString::number(i)));
        QVERIFY(rect.left() >= PageList::Margin && rect.right() <= w.list->width() - PageList::Margin + 1);
        if (i > 0) {
            QVERIFY(rect.top() > w.list->thumbnailRect(i - 1).bottom());
        }
    }
    QCOMPARE(w.list->pageAt(w.list->thumbnailRect(1).center()), std::optional<size_t>(1));
}

void TestSidePanel::pageListFollowsTheView()
{
    PanelWindow w(a4Pages(10));
    w.canvas->scrollDocumentToPageNum(7);
    QTRY_COMPARE(w.list->currentPage(), size_t(7));
    QTRY_VERIFY(w.sight().contains(w.list->thumbnailRect(7).toAlignedRect()));
    // Framed in the highlight colour.
    const QImage image = w.list->grab().toImage();
    const QRectF rect = w.list->thumbnailRect(7);
    const qreal dpr = image.devicePixelRatio();
    const QColor frame = image.pixelColor(QPointF((rect.left() - 1) * dpr, rect.center().y() * dpr).toPoint());
    QCOMPARE(frame, w.list->palette().highlight().color());
    const QRectF other = w.list->thumbnailRect(6);
    QVERIFY(image.pixelColor(QPointF((other.left() - 1) * dpr, other.center().y() * dpr).toPoint()) != w.list->palette().highlight().color());
}

void TestSidePanel::thumbnailsDrawnOnlyInSightAndWhenIdle()
{
    PanelWindow w(a4Pages(1000));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_COMPARE(w.list->currentPage(), size_t(0));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QVERIFY(!w.list->isThumbnailCurrent(999));
    QVERIFY(!w.list->isThumbnailCurrent(30));

    // A change while the pen is down on the canvas waits for it to lift.
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    const QPointF onPage(100, 100);
    QMouseEvent press(QEvent::MouseButtonPress, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &press);
    QVERIFY(w.canvas->penGestureUnderway());
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(300, 300), QPointF(400, 400)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    w.canvas->editor().undoStack().push(new AddElementCommand(&w.canvas->editor(), 0, stroke.clone()));
    QVERIFY(!w.list->isThumbnailCurrent(0));
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->isThumbnailCurrent(0));
    QMouseEvent release(QEvent::MouseButtonRelease, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &release);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

namespace
{

// A touch of one finger on the canvas's view, at a position in the view.
void touchView(QWidget *view, QPointingDevice *screen, QEvent::Type type, QPointF pos)
{
    const QEventPoint::State state = type == QEvent::TouchBegin ? QEventPoint::State::Pressed
        : type == QEvent::TouchEnd                              ? QEventPoint::State::Released
                                                                : QEventPoint::State::Updated;
    const QPointF global = view->mapToGlobal(pos);
    QTouchEvent event(type, screen, Qt::NoModifier, {QEventPoint(0, state, global, global)});
    QApplication::sendEvent(view, &event);
}

QScrollBar *listBar(PageList *list)
{
    return qobject_cast<QScrollArea *>(list->parentWidget()->parentWidget())->verticalScrollBar();
}

AddElementCommand *strokeOn(Widget *canvas, size_t pageNum)
{
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(100, 100), QPointF(500, 700)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 20;
    stroke.color = Qt::black;
    return new AddElementCommand(&canvas->editor(), pageNum, stroke.clone());
}

}

void TestSidePanel::thumbnailsWaitWhileFingersPanTheCanvas()
{
    PanelWindow w(a4Pages(100));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QWidget *view = w.canvas->scrollArea()->viewport();
    QPointingDevice *screen = QTest::createTouchDevice();
    touchView(view, screen, QEvent::TouchBegin, QPointF(300, 300));
    touchView(view, screen, QEvent::TouchUpdate, QPointF(300, 290));
    listBar(w.list)->setValue(listBar(w.list)->maximum());
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->isThumbnailCurrent(99));
    touchView(view, screen, QEvent::TouchEnd, QPointF(300, 290));
    QTRY_VERIFY(w.list->isThumbnailCurrent(99));
}

void TestSidePanel::thumbnailsWaitWhileWritingText()
{
    PanelWindow w(a4Pages(3));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    w.canvas->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.canvas, Qt::LeftButton, {}, onWidget(*w.canvas, QPoint(120, 120)).toPoint());
    QCOMPARE(w.canvas->currentState(), Widget::State::TEXTING);
    w.canvas->editor().undoStack().push(strokeOn(w.canvas, 0));
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->isThumbnailCurrent(0));
    w.canvas->finishEditing();
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

// No timer starts for a change while the pen is down: the list waits for the canvas to settle.
void TestSidePanel::changeWhileBusyStartsNoTimer()
{
    PanelWindow w(a4Pages(3));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    const QPointF onPage(100, 100);
    QMouseEvent press(QEvent::MouseButtonPress, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &press);
    w.canvas->editor().undoStack().push(strokeOn(w.canvas, 0));
    QVERIFY(!w.list->refreshScheduled());
    QMouseEvent release(QEvent::MouseButtonRelease, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &release);
    QVERIFY(w.list->refreshScheduled());
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestSidePanel::shownSelectionStaysInItsThumbnail()
{
    PanelWindow w(a4Pages(2));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    w.canvas->editor().undoStack().push(strokeOn(w.canvas, 0));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    // Dark pixels in the page's thumbnail: the stroke.
    const auto inked = [&w] {
        const QImage image = w.list->grab().toImage();
        const qreal ratio = image.devicePixelRatio();
        const QRect rect =
            QRectF(QRectF(w.list->thumbnailRect(0)).topLeft() * ratio, QRectF(w.list->thumbnailRect(0)).size() * ratio).toRect().adjusted(3, 3, -3, -3);
        for (int y = rect.top(); y <= rect.bottom(); ++y) {
            for (int x = rect.left(); x <= rect.right(); ++x) {
                if (image.pixelColor(x, y).lightness() < 100) {
                    return true;
                }
            }
        }
        return false;
    };
    QVERIFY(inked());
    w.canvas->selectAll();
    QVERIFY(w.canvas->editor().isSelectionShown());
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QVERIFY(inked());
    // Moved, it is drawn again where it is now.
    w.canvas->editor().undoStack().push(new TransformSelectionCommand(&w.canvas->editor(), 0, QTransform::fromTranslate(20, 0)));
    QVERIFY(!w.list->isThumbnailCurrent(0));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestSidePanel::thumbnailsFarOutOfSightAreDropped()
{
    PanelWindow w(a4Pages(200));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    listBar(w.list)->setValue(listBar(w.list)->maximum());
    QTRY_VERIFY(w.list->isThumbnailCurrent(199));
    QVERIFY(!w.list->hasThumbnail(0));
}

// A stroke begun before the thumbnails were due, as the next letter is: they wait for it too.
void TestSidePanel::thumbnailsWaitForAStrokeBegunBeforeTheyWereDue()
{
    PanelWindow w(a4Pages(3));
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    QTRY_VERIFY(w.list->isThumbnailCurrent(0) && !w.list->refreshScheduled());
    const auto pen = [&w](QEvent::Type type, QPointF pos) {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, onWidget(*w.canvas, pos), w.canvas->toGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(w.canvas, &event);
    };
    pen(QEvent::MouseButtonPress, {100, 100});
    pen(QEvent::MouseMove, {200, 120});
    pen(QEvent::MouseButtonRelease, {200, 120});
    QVERIFY(w.list->refreshScheduled());
    pen(QEvent::MouseButtonPress, {100, 200});
    QTest::qWait(PageList::RefreshDelay * 2);
    QVERIFY(!w.list->refreshScheduled()); // it came due
    QVERIFY(!w.list->isThumbnailCurrent(0));
    pen(QEvent::MouseButtonRelease, {100, 200});
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
}

void TestSidePanel::otherPixelRatioDrawsThumbnailsAgain()
{
    PanelWindow w(a4Pages(3));
    QTRY_VERIFY(w.list->isThumbnailCurrent(0));
    QTRY_VERIFY(!w.list->refreshScheduled());
    QEvent change(QEvent::DevicePixelRatioChange);
    QApplication::sendEvent(w.list, &change);
    QVERIFY(w.list->refreshScheduled());
}

void TestSidePanel::tappingAThumbnailJumps()
{
    PanelWindow w(a4Pages(10));
    const QPointF pos = w.list->thumbnailRect(5).center();
    QMouseEvent press(QEvent::MouseButtonPress, pos, w.list->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.list, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, w.list->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.list, &release);
    QTRY_COMPARE(w.canvas->currentPage(), size_t(5));
}

namespace
{

// A main window with its own store of saved drawings, its side panel open on the Saved tab.
struct SavedWindow {
    QTemporaryDir dir;
    SnippetStore store{dir.path()};
    MainWindow window{store};
    Widget *canvas;
    SavedList *list;

    SavedWindow()
        : canvas(window.findChild<Widget *>())
        , list(window.findChild<SavedList *>())
    {
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *panel = window.findChild<SidePanel *>();
        panel->show();
        panel->tabs()->setCurrentIndex(1);
        QTRY_VERIFY(list->isVisible());
    }

    QMenu *menu() const
    {
        for (QMenu *menu : window.findChildren<QMenu *>()) {
            if (menu->isVisible() && menu->objectName() == QStringLiteral("savedMenu")) {
                return menu;
            }
        }
        return nullptr;
    }

    void openMenu(qsizetype index)
    {
        const QPointF pos = list->itemRect(index).center();
        QMouseEvent press(QEvent::MouseButtonPress, pos, list->mapToGlobal(pos), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(list, &press);
        QTRY_VERIFY(menu());
    }

    void choose(const QString &text)
    {
        QMenu *shown = menu();
        QVERIFY(shown);
        for (QAction *action : shown->actions()) {
            if (action->text() == text) {
                shown->close();
                action->trigger();
                return;
            }
        }
        QFAIL(qPrintable(text));
    }
};

}

void TestSidePanel::savedTabShowsItemsNewestFirst()
{
    SavedWindow w;
    QCOMPARE(w.window.findChild<SidePanel *>()->tabs()->tabText(1), QStringLiteral("Saved"));
    const QString a = *w.store.add(savedStroke(Qt::red));
    const QString b = *w.store.add(savedStroke(Qt::blue));
    QTRY_COMPARE(w.list->itemAt(w.list->itemRect(0).center()), b);
    QCOMPARE(w.list->itemAt(w.list->itemRect(1).center()), a);
    // A grid: two items side by side where the list is wide enough.
    if (w.list->width() >= 2 * SavedList::Cell + 2 * SavedList::Margin) {
        QCOMPARE(w.list->itemRect(1).top(), w.list->itemRect(0).top());
    }
    const QString c = *w.store.add(savedStroke(Qt::green));
    QTRY_COMPARE(w.list->itemAt(w.list->itemRect(0).center()), c);
    QVERIFY(w.list->itemAt(QPointF(-5, -5)).isEmpty());
}

void TestSidePanel::savedItemCopiedPastes()
{
    SavedWindow w;
    w.store.add(savedStroke(Qt::red));
    QTRY_VERIFY(!w.list->itemAt(w.list->itemRect(0).center()).isEmpty());
    w.openMenu(0);
    QStringList texts;
    for (QAction *action : w.menu()->actions()) {
        texts << action->text();
    }
    QCOMPARE(texts, QStringList({"Copy", "Delete…"}));
    w.choose("Copy");
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime)));
    QVERIFY(QGuiApplication::clipboard()->mimeData()->hasImage());
    w.canvas->paste();
    QVERIFY(w.canvas->editor().isSelectionShown());
    QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
    QCOMPARE(static_cast<const QInkDoc::Stroke *>(w.canvas->editor().selection().elements().front().get())->color, QColor(Qt::red));
}

void TestSidePanel::savedItemDeletedAfterAsking()
{
    SavedWindow w;
    w.store.add(savedStroke(Qt::red));
    QTRY_VERIFY(!w.list->itemAt(w.list->itemRect(0).center()).isEmpty());
    const auto answer = [](QMessageBox::StandardButton button) {
        return answerModals({[button](QWidget *modal) {
            auto *box = qobject_cast<QMessageBox *>(modal);
            QVERIFY(box);
            QVERIFY(box->text().contains(QStringLiteral("cannot be undone")));
            clickButton(button)(modal);
        }});
    };
    w.openMenu(0);
    auto answering = answer(QMessageBox::No);
    w.choose("Delete…");
    QCOMPARE(w.store.snippets().size(), 1);
    w.openMenu(0);
    answering = answer(QMessageBox::Yes);
    w.choose("Delete…");
    QCOMPARE(w.store.snippets().size(), 0);
}

// Deleted by another QInk, or another window, while its menu shows.
void TestSidePanel::savedItemGoneMeanwhileIsNotAskedAbout()
{
    SavedWindow w;
    const QString id = *w.store.add(savedStroke(Qt::red));
    QTRY_VERIFY(!w.list->itemAt(w.list->itemRect(0).center()).isEmpty());
    const auto answering = answerModals({}); // a question fails the test
    w.openMenu(0);
    w.store.remove(id);
    w.choose("Delete…");
    QCOMPARE(w.store.snippets().size(), 0);
}

void TestSidePanel::nothingSelectedIsNotKept()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    MainWindow window(store);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    panel->hide();
    window.saveToSidePanel();
    QCOMPARE(store.snippets().size(), 0);
    QVERIFY(window.statusBar()->currentMessage().isEmpty()); // nothing failed
    QVERIFY(!panel->isVisible());
}

void TestSidePanel::saveToSidePanelKeepsAndShows()
{
    QTemporaryDir dir;
    SnippetStore store(dir.path());
    MainWindow window(store);
    window.resize(1000, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *panel = window.findChild<SidePanel *>();
    panel->hide();
    panel->tabs()->setCurrentIndex(0);
    auto *canvas = window.findChild<Widget *>();
    auto *action = window.findChild<QAction *>(QStringLiteral("saveToSidePanelAction"));
    QVERIFY(action);
    QVERIFY(!action->isEnabled());

    QInkDoc::Selection elements = savedStroke(Qt::red);
    QInkDoc::Text text;
    text.m_text = QStringLiteral("Hi");
    text.m_color = QInkDoc::black;
    text.m_font = QFont(QStringLiteral("Sans Serif"), 12);
    text.m_transform = QTransform::fromTranslate(60, 0);
    elements.appendElement(text.clone());
    QImage picture(20, 10, QImage::Format_ARGB32);
    picture.fill(Qt::blue);
    elements.appendElement(QInkDoc::Editor::imageSelection(picture).elements().front()->clone());
    elements.finalize();
    canvas->editor().paste(elements, 0, QPointF(50, 50));
    QTRY_VERIFY(action->isEnabled());
    const QRectF box = canvas->editor().selection().boundingRect();

    action->trigger();
    QCOMPARE(store.snippets().size(), 1);
    QCOMPARE(store.snippets().front().elements.elements().size(), size_t(3));
    QTRY_VERIFY(panel->isVisible());
    QCOMPARE(panel->tabs()->currentIndex(), 1);
    // The selection stays where it is.
    QVERIFY(canvas->editor().isSelectionShown());
    QCOMPARE(canvas->editor().selection().boundingRect(), box);

    canvas->editor().releaseSelection();
    QTRY_VERIFY(!action->isEnabled());
}

// A floating dock would be a window of its own, which Wayland places where it likes.
void TestSidePanel::sidePanelNeverFloats()
{
    MainWindow window;
    auto *panel = window.findChild<SidePanel *>();
    QVERIFY(!panel->features().testFlag(QDockWidget::DockWidgetFloatable));
    QVERIFY(panel->features().testFlag(QDockWidget::DockWidgetMovable));
    QVERIFY(panel->features().testFlag(QDockWidget::DockWidgetClosable));
}

void TestSidePanel::savedThumbnailsWaitWhileTheCanvasIsBusy()
{
    SavedWindow w;
    w.canvas->setCurrentTool(Widget::Tool::PEN);
    const QPointF onPage(100, 100);
    QMouseEvent press(QEvent::MouseButtonPress, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &press);
    QVERIFY(w.canvas->busy());
    const QString id = *w.store.add(savedStroke(Qt::red));
    QTest::qWait(100);
    QVERIFY(!w.list->isThumbnailDrawn(id));
    QMouseEvent release(QEvent::MouseButtonRelease, onWidget(*w.canvas, onPage), w.canvas->toGlobal(onPage), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w.canvas, &release);
    QTRY_VERIFY(w.list->isThumbnailDrawn(id));
}

void TestSidePanel::savedItemDroppedWhileWritingTextLands()
{
    SavedWindow w;
    w.canvas->zoomTo(1.0);
    w.canvas->scrollDocumentToPageNum(0);
    w.canvas->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(w.canvas, Qt::LeftButton, {}, onWidget(*w.canvas, QPoint(120, 120)).toPoint());
    QCOMPARE(w.canvas->currentState(), Widget::State::TEXTING);
    w.canvas->pasteSelectionAt(savedStroke(Qt::red), QPointF(300, 300));
    QVERIFY(w.canvas->editor().isSelectionShown());
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
}

void TestSidePanel::failedKeepIsSaidInTheStatusBar()
{
    QTemporaryDir dir;
    QFile file(dir.path() + QStringLiteral("/file"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    SnippetStore store(file.fileName()); // a file, not a folder: nothing can be kept
    MainWindow window(store);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *canvas = window.findChild<Widget *>();
    canvas->editor().paste(savedStroke(Qt::red), 0, QPointF(50, 50));
    QTRY_COMPARE(canvas->currentState(), Widget::State::SELECTED);
    window.findChild<QAction *>(QStringLiteral("saveToSidePanelAction"))->trigger();
    QCOMPARE(window.statusBar()->currentMessage(), QStringLiteral("Could not save the drawing"));
    QCOMPARE(store.snippets().size(), 0);
}

void TestSidePanel::narrowPagesThumbnailIsBounded()
{
    // A page of 20 by 14400 points, which Page Settings takes: as wide as the list, its thumbnail
    // would be 110,880 pixels high (F-089).
    PanelWindow w({842, 14400, 842});
    w.canvas->editor().setPageSettings(1, QSizeF(20, 14400), Qt::white, QInkDoc::PageBackground());
    const QRectF first = w.list->thumbnailRect(0);
    const QRectF narrow = w.list->thumbnailRect(1);
    QVERIFY(narrow.height() <= 3 * first.width() + 1);
    QVERIFY(qAbs(narrow.width() / narrow.height() - 20.0 / 14400) < 1e-6);
    QVERIFY(qAbs(narrow.center().x() - first.center().x()) < 0.01);
    QVERIFY(w.list->heightForWidth(w.list->width()) < 10 * w.list->width());
    // Its place is as wide as any page's, to be tapped and dragged by.
    const QPointF beside(first.left() + 5, narrow.center().y());
    QCOMPARE(w.list->pageAt(beside), std::optional<size_t>(1));
    w.canvas->scrollDocumentToPageNum(1);
    QTRY_VERIFY(w.list->isThumbnailCurrent(1));
    const QSize pixels = w.list->thumbnail(1).size();
    QVERIFY2(qint64(pixels.width()) * pixels.height() < 1'000'000, qPrintable(QStringLiteral("%1 x %2").arg(pixels.width()).arg(pixels.height())));
}

QTEST_MAIN(TestSidePanel)

#include "tst_sidepanel.moc"
