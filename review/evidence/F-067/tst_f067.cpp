// Review evidence for F-067 (QInk 1.0 review, area 06 Tools; found by the verifier). A Qt6::Test program: links QInkApp and QInkCore,
// runs on the offscreen platform. See README.md beside it.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "core/model/document.h"
#include <QRandomGenerator>
#include <QScrollBar>
#include <cmath>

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

    // Snap to Grid: where a shape's corners land, in millimetres (the manual and ADR 0028: 5 mm).
    void snapToGridStep()
    {
        Canvas c;
        c.widget->toggleSnapToGrid();
        QVERIFY(c.widget->snappingToGrid());
        c.widget->setCurrentTool(Widget::Tool::LINE);
        const double mm = 72.0 / 25.4; // points in a millimetre
        // Pen down 37 mm from the page's corner, up at 62 mm: both nearer a half step than a 5 mm line.
        c.tablet(QEvent::TabletPress, QPointF(37 * mm, 37 * mm), 0.3);
        c.tablet(QEvent::TabletMove, QPointF(50 * mm, 50 * mm), 0.6);
        c.tablet(QEvent::TabletRelease, QPointF(62 * mm, 62 * mm), 0.0);
        QCOMPARE(c.count(), size_t(1));
        const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
        const double start = s->points.first().x() / mm;
        const double end = s->points.last().x() / mm;
        qInfo() << "pen down at 37 mm, up at 62 mm: the line runs from" << start << "mm to" << end << "mm";
        const auto offGrid = [](double value) {
            return std::abs(value / 5.0 - std::round(value / 5.0)) * 5.0;
        };
        QVERIFY2(offGrid(start) < 0.1 && offGrid(end) < 0.1, "the corners are not on the 5 mm grid"); // FAILS: 37.5 and 62.5
    }

    // The same for the corners of a polygon.
    void snapToGridPolygon()
    {
        Canvas c;
        c.widget->toggleSnapToGrid();
        c.widget->setCurrentTool(Widget::Tool::POLYGON);
        const double mm = 72.0 / 25.4;
        for (const QPointF corner : {QPointF(22, 22), QPointF(48, 23), QPointF(47, 52)}) {
            c.tablet(QEvent::TabletPress, corner * mm, 0.3);
            c.tablet(QEvent::TabletRelease, corner * mm, 0.0);
        }
        c.widget->setCurrentTool(Widget::Tool::PEN); // ends the polygon
        QCOMPARE(c.count(), size_t(1));
        const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
        QStringList corners;
        bool onGrid = true;
        for (const QPointF &point : s->points) {
            corners << QStringLiteral("(%1, %2)").arg(point.x() / mm, 0, 'f', 2).arg(point.y() / mm, 0, 'f', 2);
            for (double value : {point.x() / mm, point.y() / mm}) {
                onGrid = onGrid && std::abs(value / 5.0 - std::round(value / 5.0)) * 5.0 < 0.1;
            }
        }
        qInfo().noquote() << "taps at (22, 22), (48, 23), (47, 52) mm: corners at" << corners.join(QStringLiteral(" ")) << "mm";
        QVERIFY2(onGrid, "the corners are not on the 5 mm grid"); // FAILS: 22.5, 47.5 and 52.5
    }
};

QTEST_MAIN(Evidence)
#include "tst_f067.moc"
