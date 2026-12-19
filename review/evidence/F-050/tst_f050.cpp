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
#include <QInputMethodEvent>
#include <QPlainTextEdit>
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

    // How far from a line, on the screen, a tap of the stroke eraser still erases it.
    void eraserReach_data()
    {
        QTest::addColumn<qreal>("zoom");
        QTest::newRow("25%") << 0.25;
        QTest::newRow("50%") << 0.5;
        QTest::newRow("100%") << 1.0;
        QTest::newRow("200%") << 2.0;
        QTest::newRow("400%") << 4.0;
    }

    void eraserReach()
    {
        QFETCH(qreal, zoom);
        Canvas c;
        c.widget->zoomTo(zoom);
        int reach = -1;
        for (int d = 0; d <= 120; ++d) {
            c.widget->setCurrentTool(Widget::Tool::PEN);
            c.mouseStroke({QPoint(20, 30), QPoint(60, 30), QPoint(100, 30)});
            const size_t before = c.count();
            c.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
            QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(60, 30 + d));
            QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(60, 30 + d));
            if (c.count() < before) {
                reach = d;
            } else {
                break;
            }
        }
        qInfo() << "zoom" << zoom << "display scale" << c.widget->devicePixelRatio() << ": the eraser reaches" << reach
                << "logical pixels from its middle (its cursor is a 32 x 32 picture at every zoom)";
        // Within its cursor, and wide enough to hit a stroke, at every zoom.
        QVERIFY2(reach >= 2 && reach <= 16, "the eraser's reach does not match its cursor"); // FAILS but at 100%
    }
};

QTEST_MAIN(Evidence)
#include "tst_f050.moc"
