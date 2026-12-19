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

    void shapeTap_data()
    {
        QTest::addColumn<int>("tool");
        QTest::newRow("line") << int(Widget::Tool::LINE);
        QTest::newRow("arrow") << int(Widget::Tool::ARROW);
        QTest::newRow("double arrow") << int(Widget::Tool::DOUBLE_ARROW);
        QTest::newRow("rectangle") << int(Widget::Tool::RECT);
        QTest::newRow("square") << int(Widget::Tool::SQUARE);
        QTest::newRow("ellipse") << int(Widget::Tool::ELLIPSE);
        QTest::newRow("circle") << int(Widget::Tool::CIRCLE);
        QTest::newRow("triangle") << int(Widget::Tool::TRIANGLE);
        QTest::newRow("right triangle") << int(Widget::Tool::RIGHT_TRIANGLE);
        QTest::newRow("axes") << int(Widget::Tool::AXES);
    }
    // Pen down and up in one place with a shape tool.
    void shapeTap()
    {
        QFETCH(int, tool);
        Canvas c;
        c.widget->setCurrentTool(static_cast<Widget::Tool>(tool));
        QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(300, 300));
        QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(300, 300));
        if (c.count() == 1) {
            const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
            const QImage picture = c.widget->pageBuffers().at(0).toImage();
            const qreal dpr = c.widget->devicePixelRatio();
            int dark = 0;
            for (int y = int(290 * dpr); y < int(310 * dpr); ++y) {
                for (int x = int(290 * dpr); x < int(310 * dpr); ++x) {
                    dark += qGray(picture.pixel(x, y)) < 128 ? 1 : 0;
                }
            }
            qInfo() << "element with" << s->points.size() << "points, extent" << s->points.boundingRect().size() << ", undo steps" << c.stack().count()
                    << ", modified" << c.widget->editor().isModified() << ", dark pixels on the page picture" << dark;
        }
        QCOMPARE(c.count(), size_t(0)); // FAILS: 1
        QCOMPARE(c.stack().count(), 0);
    }
};

QTEST_MAIN(Evidence)
#include "tst_f046.moc"
