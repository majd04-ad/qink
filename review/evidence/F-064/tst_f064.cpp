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
    void zoomDuringShapeDrag_data()
    {
        QTest::addColumn<int>("tool");
        QTest::newRow("line") << int(Widget::Tool::LINE);
        QTest::newRow("rectangle") << int(Widget::Tool::RECT);
        QTest::newRow("ellipse") << int(Widget::Tool::ELLIPSE);
    }
    // The pen goes down, drags, the zoom changes (Zoom In: its shortcut, or Ctrl + wheel), the
    // drag goes on and the pen is lifted. The shape must start where the pen went down on the paper.
    void zoomDuringShapeDrag()
    {
        QFETCH(int, tool);
        Canvas c;
        c.widget->setCurrentTool(static_cast<Widget::Tool>(tool));
        const QPointF down = c.widget->pageLayout().toPage(QPointF(200, 200), 0);
        QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(200, 200));
        QTest::mouseMove(c.widget, QPoint(260, 240));
        c.widget->zoomIn();
        QTest::mouseMove(c.widget, QPoint(300, 280));
        QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(300, 280));
        QCOMPARE(c.count(), size_t(1));
        const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
        QVERIFY(s);
        const QRectF box = s->points.boundingRect();
        qInfo() << "the pen went down at page point" << down << "and was lifted at"
                << c.widget->pageLayout().toPage(QPointF(300, 280), 0) << "; the shape's box is" << box;
        QVERIFY2(QLineF(box.topLeft(), down).length() < 1.0, "the shape does not start where the pen went down");
    }
};

QTEST_MAIN(Evidence)
#include "tst_f064.moc"
