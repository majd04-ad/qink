// Review evidence for F-044 (QInk 1.0 review, area 06 Tools; written by the verifier). A Qt6::Test
// program on a real MainWindow: the edit actions are reached through their real shortcuts (key
// events on the window) and a toolbar button, while a tablet pen is down. Links QInkApp.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QAction>
#include <QApplication>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

namespace
{
const QPointingDevice *stylus()
{
    static const QPointingDevice pen(QStringLiteral("test stylus"), 1001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    return &pen;
}

struct Window {
    MainWindow window;
    Widget *canvas;
    Window()
        : canvas(window.findChild<Widget *>())
    {
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        canvas->zoomTo(1.0);
        canvas->setCurrentTool(Widget::Tool::PEN);
    }
    void tablet(QEvent::Type type, QPointF pos, qreal pressure = 0.6)
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type, stylus(), pos, canvas->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(canvas, &event);
    }
    void stroke(const QList<QPointF> &path)
    {
        tablet(QEvent::TabletPress, path.first(), 0.3);
        for (qsizetype i = 1; i < path.size(); ++i) {
            tablet(QEvent::TabletMove, path.at(i));
        }
        tablet(QEvent::TabletRelease, path.last(), 0.0);
    }
    size_t count(size_t n = 0)
    {
        return canvas->editor().document().pages[n].elements().size();
    }
    QAction *action(const QString &text)
    {
        for (QAction *a : window.findChildren<QAction *>()) {
            if (a->text() == text) {
                return a;
            }
        }
        return nullptr;
    }
    QString describe()
    {
        return QStringLiteral("state %1 (0 IDLE, 6 SELECTED), editor shows selection %2, on page %3, held by selection %4, snapshot %5, undo steps %6")
            .arg(int(canvas->currentState()))
            .arg(canvas->editor().isSelectionShown())
            .arg(count())
            .arg(canvas->editor().selection().elements().size())
            .arg(canvas->snapshot().pages[0].elements().size())
            .arg(canvas->editor().undoStack().count());
    }
    size_t savedCount(const QString &file)
    {
        if (!window.saveAs(file, MainWindow::SaveWait::Yes)) {
            return 9999;
        }
        QInkDoc::Document loaded;
        if (!loaded.loadQInk(file)) {
            return 8888;
        }
        return loaded.pages[0].elements().size();
    }
};
}

class EvidenceMainWindow : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
        PageDrawQueue::setThreaded(false);
    }

    // Ctrl+A as a key event on the window while the tablet pen is down and drawing.
    void ctrlAWhilePenDraws()
    {
        QTemporaryDir dir;
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        w.stroke({{100, 200}, {150, 200}, {200, 200}});
        QCOMPARE(w.count(), size_t(2));
        w.tablet(QEvent::TabletPress, {100, 300}, 0.3);
        w.tablet(QEvent::TabletMove, {150, 300});
        QCOMPARE(w.canvas->currentState(), Widget::State::DRAWING);
        qInfo() << "Select All action enabled while drawing:" << w.action(QStringLiteral("Select &All"))->isEnabled();
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        qInfo() << "after Ctrl+A, pen still down:" << w.describe();
        w.tablet(QEvent::TabletMove, {200, 300});
        w.tablet(QEvent::TabletRelease, {200, 300}, 0.0);
        qInfo() << "after pen-up:" << w.describe();
        qInfo() << "Save now writes" << w.savedCount(dir.filePath("a1.qink")) << "elements; after it:" << w.describe();
        // FAILS: the canvas is IDLE while the editor holds the two strokes in a selection.
        QCOMPARE(w.canvas->currentState() == Widget::State::SELECTED, w.canvas->editor().isSelectionShown());
    }

    // The same, then what a user may do next, each from the same start.
    void whatFollows_data()
    {
        QTest::addColumn<int>("next");
        QTest::newRow("lasso on empty paper") << 0;
        QTest::newRow("Ctrl+A again") << 1;
        QTest::newRow("tap with Select on empty paper") << 2;
        QTest::newRow("Ctrl+V") << 3;
        QTest::newRow("another pen stroke") << 4;
        QTest::newRow("rectangle select drag") << 5;
    }
    void whatFollows()
    {
        QFETCH(int, next);
        QTemporaryDir dir;
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        w.stroke({{100, 200}, {150, 200}, {200, 200}});
        w.tablet(QEvent::TabletPress, {100, 300}, 0.3);
        w.tablet(QEvent::TabletMove, {150, 300});
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        w.tablet(QEvent::TabletMove, {200, 300});
        w.tablet(QEvent::TabletRelease, {200, 300}, 0.0);
        QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
        QVERIFY(w.canvas->editor().isSelectionShown());
        switch (next) {
        case 0:
            w.canvas->setCurrentTool(Widget::Tool::SELECT);
            w.stroke({{400, 500}, {450, 500}, {450, 550}, {400, 550}});
            break;
        case 1:
            QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
            break;
        case 2:
            w.canvas->setCurrentTool(Widget::Tool::SELECT);
            w.stroke({{400, 500}, {400, 500}});
            break;
        case 3:
            QTest::keyClick(&w.window, Qt::Key_V, Qt::ControlModifier);
            break;
        case 4:
            w.stroke({{100, 400}, {150, 400}, {200, 400}});
            break;
        case 5:
            w.canvas->setCurrentTool(Widget::Tool::RECT_SELECT);
            w.stroke({{400, 500}, {450, 550}});
            break;
        }
        qInfo() << "then:" << w.describe();
        // Let go of whatever is shown, as a tap on empty paper with the pen does.
        w.canvas->setCurrentTool(Widget::Tool::PEN);
        const size_t saved = w.savedCount(dir.filePath("b.qink"));
        qInfo() << "Save writes" << saved << "elements (3 or 4 were drawn);" << w.describe();
        // Undo, as the user would press it (Ctrl+Z), twice, then Redo twice.
        QTest::keyClick(&w.window, Qt::Key_Z, Qt::ControlModifier);
        qInfo() << "Ctrl+Z once:" << w.describe();
        QTest::keyClick(&w.window, Qt::Key_Z, Qt::ControlModifier);
        qInfo() << "Ctrl+Z twice:" << w.describe();
        // FAILS (1 element saved) after a lasso, a tap or a rectangle with a select tool, and after a second Ctrl+A.
        QCOMPARE(saved, size_t(next == 4 ? 4 : 3));
    }

    // Ctrl+V while the pen draws.
    void ctrlVWhilePenDraws()
    {
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
        QTest::keyClick(&w.window, Qt::Key_C, Qt::ControlModifier);
        w.stroke({{600, 600}, {600, 600}}); // a tap on empty paper lets go and leaves a dot
        const size_t before = w.count();
        w.tablet(QEvent::TabletPress, {100, 300}, 0.3);
        w.tablet(QEvent::TabletMove, {150, 300});
        QTest::keyClick(&w.window, Qt::Key_V, Qt::ControlModifier);
        w.tablet(QEvent::TabletMove, {200, 300});
        w.tablet(QEvent::TabletRelease, {200, 300}, 0.0);
        qInfo() << "before" << before << "; after the stroke with Ctrl+V in it:" << w.describe();
        // FAILS: the pasted copy is in a selection the canvas does not show.
        QCOMPARE(w.canvas->currentState() == Widget::State::SELECTED, w.canvas->editor().isSelectionShown());
    }

    // Delete while the selection is dragged: is the action reachable at all?
    void deleteWhileSelectionIsDragged()
    {
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
        w.tablet(QEvent::TabletPress, {150, 100}, 0.3);
        w.tablet(QEvent::TabletMove, {160, 110});
        QCOMPARE(w.canvas->currentState(), Widget::State::MOVING_SELECTION);
        qInfo() << "while dragging: Delete enabled" << w.action(QStringLiteral("Delete"))->isEnabled() << ", Cut enabled"
                << w.action(QStringLiteral("Cut"))->isEnabled();
        QTest::keyClick(&w.window, Qt::Key_Delete);
        QTest::keyClick(&w.window, Qt::Key_X, Qt::ControlModifier);
        w.tablet(QEvent::TabletMove, {170, 120});
        w.tablet(QEvent::TabletRelease, {170, 120}, 0.0);
        qInfo() << "after the drag with Delete and Ctrl+X in it:" << w.describe();
        // PASSES: MainWindow::updateEditActions disables Delete and Cut outside SELECTED, so these
        // two do not reach Widget::deleteSlot()/cut() during a drag.
        QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
        QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
    }

    // Ctrl+A while a lasso is drawn.
    void ctrlAWhileLasso()
    {
        QTemporaryDir dir;
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        w.stroke({{100, 200}, {150, 200}, {200, 200}});
        w.canvas->setCurrentTool(Widget::Tool::SELECT);
        w.tablet(QEvent::TabletPress, {50, 50}, 0.3);
        w.tablet(QEvent::TabletMove, {250, 50});
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        w.tablet(QEvent::TabletMove, {250, 150});
        w.tablet(QEvent::TabletMove, {50, 150});
        w.tablet(QEvent::TabletRelease, {50, 150}, 0.0);
        qInfo() << "after the lasso with Ctrl+A in it:" << w.describe();
        // The user sees an empty page and tries the lasso again.
        w.stroke({{50, 50}, {250, 50}, {250, 250}, {50, 250}});
        qInfo() << "after a second lasso round where the ink was:" << w.describe();
        w.canvas->setCurrentTool(Widget::Tool::PEN);
        const size_t saved = w.savedCount(dir.filePath("c.qink"));
        qInfo() << "Save writes" << saved << "elements (2 were drawn)";
        QTest::keyClick(&w.window, Qt::Key_Z, Qt::ControlModifier);
        qInfo() << "Ctrl+Z once:" << w.describe();
        QCOMPARE(saved, size_t(2)); // FAILS: 0
    }

    // Ctrl+A while a selection of one stroke is dragged, with another stroke on the page.
    void ctrlAWhileSelectionIsDragged()
    {
        QTemporaryDir dir;
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        w.stroke({{100, 300}, {150, 300}, {200, 300}});
        w.canvas->setCurrentTool(Widget::Tool::SELECT);
        w.stroke({{50, 50}, {250, 50}, {250, 150}, {50, 150}}); // round the first stroke
        QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
        QCOMPARE(w.canvas->editor().selection().elements().size(), size_t(1));
        w.tablet(QEvent::TabletPress, {150, 100}, 0.3);
        w.tablet(QEvent::TabletMove, {160, 110});
        QCOMPARE(w.canvas->currentState(), Widget::State::MOVING_SELECTION);
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        w.tablet(QEvent::TabletMove, {170, 120});
        w.tablet(QEvent::TabletRelease, {170, 120}, 0.0);
        qInfo() << "after the drag with Ctrl+A in it:" << w.describe();
        w.canvas->setCurrentTool(Widget::Tool::PEN);
        w.stroke({{600, 600}, {600, 600}}); // a tap on empty paper lets the selection go
        const size_t saved = w.savedCount(dir.filePath("d.qink"));
        qInfo() << "Save writes" << saved << "elements (2 strokes were drawn);" << w.describe();
        QCOMPARE(saved, size_t(2)); // FAILS: 1, the stroke that was being dragged is gone
    }

    // A click on the toolbar's Paste button (what a finger's tap becomes) while the pen is down.
    void toolbarPasteWhilePenDraws()
    {
        Window w;
        w.stroke({{100, 100}, {150, 100}, {200, 100}});
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(&w.window, Qt::Key_C, Qt::ControlModifier);
        w.stroke({{600, 600}, {600, 600}});
        QToolButton *button = nullptr;
        for (QToolButton *b : w.window.findChildren<QToolButton *>()) {
            if (b->defaultAction() == w.action(QStringLiteral("&Paste")) && b->isVisible()) {
                button = b;
            }
        }
        if (!button) {
            QSKIP("no visible Paste button in a toolbar");
        }
        w.tablet(QEvent::TabletPress, {100, 300}, 0.3);
        w.tablet(QEvent::TabletMove, {150, 300});
        QTest::mouseClick(button, Qt::LeftButton);
        w.tablet(QEvent::TabletMove, {200, 300});
        w.tablet(QEvent::TabletRelease, {200, 300}, 0.0);
        qInfo() << "after the stroke with a click on Paste in it:" << w.describe();
        QCOMPARE(w.canvas->currentState() == Widget::State::SELECTED, w.canvas->editor().isSelectionShown()); // FAILS
    }

    // The unseen selection outliving its page: what the recovery copy's snapshot does.
    void unseenSelectionAndItsPageRemoved()
    {
        Window w;
        w.canvas->pageAddEnd();
        w.canvas->zoomTo(1.0);
        QCOMPARE(w.canvas->editor().document().pages.size(), size_t(2));
        w.canvas->scrollDocumentToPageNum(1);
        QCoreApplication::processEvents();
        const size_t current = w.canvas->currentPage();
        const QInkDoc::PageLayout layout = w.canvas->pageLayout();
        auto at = [&](qreal x, qreal y) {
            return layout.toCanvas(QPointF(x, y), current);
        };
        w.stroke({at(100, 100), at(150, 100), at(200, 100)});
        w.tablet(QEvent::TabletPress, at(100, 300), 0.3);
        w.tablet(QEvent::TabletMove, at(150, 300));
        QTest::keyClick(&w.window, Qt::Key_A, Qt::ControlModifier);
        w.tablet(QEvent::TabletRelease, at(200, 300), 0.0);
        qInfo() << "current page" << current << "selection's page" << w.canvas->editor().selection().pageNum() << "shown"
                << w.canvas->editor().isSelectionShown() << "state" << int(w.canvas->currentState());
        w.canvas->removePageAt(current);
        qInfo() << "pages now" << w.canvas->editor().document().pages.size() << ", selection's page" << w.canvas->editor().selection().pageNum()
                << ", editor shows selection" << w.canvas->editor().isSelectionShown();
        QTemporaryDir dir;
        try {
            const bool saved = w.window.saveAs(dir.filePath("e.qink"), MainWindow::SaveWait::Yes);
            qInfo() << "saved" << saved;
        } catch (const std::exception &e) {
            qInfo() << "MainWindow::saveAs threw" << e.what() << "(uncaught in the application: the autosave timer would end the program)";
            QFAIL("saving threw"); // FAILS
        }
    }
};

QTEST_MAIN(EvidenceMainWindow)
#include "tst_f044_mainwindow.moc"
