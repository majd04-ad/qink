// Review evidence (QInk 1.0 review, area 06 Tools). A Qt6::Test program: links QInkApp and QInkCore,
// runs on the offscreen platform. See README.md beside it.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QApplication>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QtTest>

using QInkDoc::Stroke;

namespace
{
const QPointingDevice *stylus()
{
    static const QPointingDevice pen(QStringLiteral("test stylus"), 1001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    return &pen;
}

// A Widget in a scroll area, as the project's tests set one up (tests/tst_commands.cpp, Canvas),
// with an empty one-page A4 document at zoom 1.
struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
        widget->setDocument(QInkDoc::Document());
        widget->zoomTo(1.0);
    }
    const QInkDoc::Page &page(size_t n = 0)
    {
        return widget->editor().document().pages[n];
    }
    QUndoStack &stack()
    {
        return widget->editor().undoStack();
    }
    void tablet(QEvent::Type type, QPointF pos, qreal pressure = 1.0)
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type, stylus(), pos, widget->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(widget, &event);
    }
    void mouseStroke(const QList<QPoint> &path)
    {
        QTest::mousePress(widget, Qt::LeftButton, {}, path.first());
        for (const QPoint &p : path) {
            QTest::mouseMove(widget, p);
        }
        QTest::mouseRelease(widget, Qt::LeftButton, {}, path.last());
    }
    size_t count(size_t n = 0)
    {
        return page(n).elements().size();
    }
};
}

class Evidence : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
        PageDrawQueue::setThreaded(false); // pages drawn at once, as tst_commands does
    }

    // Select All (Ctrl+A is connected straight to Widget::selectAll) while the pen draws.
    void selectAllWhileDrawing()
    {
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.mouseStroke({QPoint(100, 100), QPoint(150, 100), QPoint(200, 100)});
        c.mouseStroke({QPoint(100, 200), QPoint(150, 200), QPoint(200, 200)});
        QCOMPARE(c.count(), size_t(2));
        // A third stroke, with Ctrl+A in the middle of it.
        QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(100, 300));
        QTest::mouseMove(c.widget, QPoint(150, 300));
        QCOMPARE(c.widget->currentState(), Widget::State::DRAWING);
        c.widget->selectAll();
        QTest::mouseMove(c.widget, QPoint(200, 300));
        QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(200, 300));
        qInfo() << "after the stroke: state" << int(c.widget->currentState()) << "(0 IDLE, 6 SELECTED), selection shown"
                << c.widget->editor().isSelectionShown() << ", elements on the page" << c.count() << ", held by the selection"
                << c.widget->editor().selection().elements().size();
        // The two earlier strokes are in a selection that is neither painted nor grabbable.
        QCOMPARE(c.widget->currentState(), Widget::State::IDLE);
        QVERIFY(c.widget->editor().isSelectionShown());
        // Any press with a select tool now throws them away (SelectTool::press assigns a new selection).
        c.widget->setCurrentTool(Widget::Tool::SELECT);
        c.mouseStroke({QPoint(400, 500), QPoint(450, 500), QPoint(450, 550), QPoint(400, 550)});
        qInfo() << "after a lasso on empty paper: elements on the page" << c.count() << ", held by the selection"
                << c.widget->editor().selection().elements().size() << ", in what Save writes (snapshot)"
                << c.widget->snapshot().pages[0].elements().size();
        c.widget->finishEditing(); // as Save does first
        QCOMPARE(c.count(), size_t(3)); // FAILS: 1
    }

    // Paste (Ctrl+V -> Widget::paste) while the pen draws: the pasted copy ends up the same way.
    void pasteWhileDrawing()
    {
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.mouseStroke({QPoint(100, 100), QPoint(150, 100), QPoint(200, 100)});
        c.widget->selectAll();
        c.widget->copy();
        c.widget->letGoSelection();
        QCOMPARE(c.count(), size_t(1));
        QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(100, 300));
        QTest::mouseMove(c.widget, QPoint(150, 300));
        c.widget->paste();
        QTest::mouseMove(c.widget, QPoint(200, 300));
        QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(200, 300));
        qInfo() << "after the stroke: state" << int(c.widget->currentState()) << ", selection shown" << c.widget->editor().isSelectionShown()
                << ", elements on the page" << c.count() << ", held by the selection" << c.widget->editor().selection().elements().size();
        QCOMPARE(c.widget->currentState(), Widget::State::SELECTED); // FAILS: IDLE, the pasted copy is not shown
    }

    // Delete while the selection is being dragged: the gesture goes on without a selection.
    void deleteWhileMovingSelection()
    {
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.mouseStroke({QPoint(100, 100), QPoint(150, 100), QPoint(200, 100)});
        c.widget->selectAll();
        QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(150, 100));
        QTest::mouseMove(c.widget, QPoint(160, 110));
        QCOMPARE(c.widget->currentState(), Widget::State::MOVING_SELECTION);
        c.widget->deleteSlot();
        QTest::mouseMove(c.widget, QPoint(170, 120));
        QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(170, 120));
        qInfo() << "after the drag: state" << int(c.widget->currentState()) << ", selection shown" << c.widget->editor().isSelectionShown()
                << ", elements on the page" << c.count() << ", undo steps" << c.stack().count();
        QCOMPARE(c.widget->currentState(), Widget::State::IDLE); // FAILS if the canvas says SELECTED with nothing selected
    }
};

QTEST_MAIN(Evidence)
#include "tst_f044.moc"
