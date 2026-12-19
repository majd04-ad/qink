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

    void pressOnAnotherPageTakesTheSelectionThere()
    {
        Canvas c;
        c.stack().push(new AddPageCommand(&c.widget->editor(), 1)); // page 1 starts at canvas y 852
        c.widget->zoomTo(1.0);
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.mouseStroke({QPoint(100, 100), QPoint(150, 100), QPoint(200, 100)});
        QCOMPARE(c.count(0), size_t(1));
        // Lassoed, clockwise: what it touches is selected.
        QInkDoc::Selection selection;
        selection.setSelectionPolygon(QPolygonF(QRectF(90, 90, 120, 20)));
        c.stack().push(new CreateSelectionCommand(&c.widget->editor(), 0, selection));
        QCOMPARE(c.widget->currentState(), Widget::State::SELECTED);
        qInfo() << "selection on page" << c.widget->editor().selection().pageNum() << "box" << c.widget->editor().selection().boundingRect();

        // The user scrolls to page 1 and writes there, where on page 0 the selection lies.
        c.area.verticalScrollBar()->setValue(700);
        const int top1 = 852;
        c.mouseStroke({QPoint(150, top1 + 100), QPoint(152, top1 + 101), QPoint(180, top1 + 130)});
        qInfo() << "after writing on page 1: state" << int(c.widget->currentState()) << "(6 SELECTED), selection shown"
                << c.widget->editor().isSelectionShown() << ", selection on page" << c.widget->editor().selection().pageNum() << "box"
                << c.widget->editor().selection().boundingRect() << ", elements on page 0:" << c.count(0) << ", on page 1:" << c.count(1);
        // Expected: the selection let go on page 0, and a stroke on page 1.
        QCOMPARE(c.widget->editor().isSelectionShown(), false); // FAILS
        QCOMPARE(c.count(0), size_t(1));
        QCOMPARE(c.count(1), size_t(1));
    }
};

QTEST_MAIN(Evidence)
#include "tst_f045.moc"
