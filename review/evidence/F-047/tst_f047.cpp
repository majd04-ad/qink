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

    // A pen tap with light pressure (0.1 of the tablet's range), pen width 8, zoom 2.
    void undoneLightDotStaysOnThePicture()
    {
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.widget->setPenWidth(8.0);
        c.widget->zoomTo(2.0);
        const QPointF pos(300, 300);
        c.tablet(QEvent::TabletPress, pos, 0.1);
        c.tablet(QEvent::TabletRelease, pos, 0.0);
        QCOMPARE(c.count(), size_t(1));
        const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
        qInfo() << "dot: pressure" << s->pressures << "pen width" << s->penWidth << "(drawn with radius" << s->penWidth / 2 << "), boundingRect"
                << s->boundingRect();
        const qreal dpr = c.widget->devicePixelRatio();
        const auto darkAt = [&](QPointF canvasPos) {
            return qGray(c.widget->pageBuffers().at(0).toImage().pixel((canvasPos * dpr).toPoint())) < 128;
        };
        const QPointF probe = pos + QPointF(6, 0); // inside the dot (radius 8 px on the canvas), outside its box (2 px)
        QVERIFY(darkAt(probe));
        c.widget->undo();
        QCoreApplication::processEvents();
        QCOMPARE(c.count(), size_t(0));
        qInfo() << "after undo: dark at the centre" << darkAt(pos) << ", dark 6 px from it" << darkAt(probe);
        QVERIFY2(!darkAt(probe), "the undone dot is still on the page picture"); // FAILS
    }

    // The same dot, and a stroke drawn next to it and undone: the redraw of the stroke's region
    // wipes the part of the dot that lies in it, although the dot is still in the document.
    void redrawBesideALightDotClipsIt()
    {
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.widget->setPenWidth(8.0);
        c.widget->zoomTo(2.0);
        const QPointF pos(300, 300);
        c.tablet(QEvent::TabletPress, pos, 0.1);
        c.tablet(QEvent::TabletRelease, pos, 0.0);
        const qreal dpr = c.widget->devicePixelRatio();
        const auto darkAt = [&](QPointF canvasPos) {
            return qGray(c.widget->pageBuffers().at(0).toImage().pixel((canvasPos * dpr).toPoint())) < 128;
        };
        const QPointF probe = pos + QPointF(6, 0);
        QVERIFY(darkAt(probe));
        // A thin vertical stroke through the probe, 6 px right of the dot's centre.
        c.widget->setPenWidth(1.0);
        c.mouseStroke({QPoint(306, 250), QPoint(306, 300), QPoint(306, 350)});
        QCOMPARE(c.count(), size_t(2));
        c.widget->undo();
        QCoreApplication::processEvents();
        QCOMPARE(c.count(), size_t(1)); // the dot is in the document
        qInfo() << "dot still in the document; dark at its centre" << darkAt(pos) << ", dark 6 px from it" << darkAt(probe);
        QVERIFY2(darkAt(probe), "part of the dot was wiped from the page picture"); // FAILS
    }
};

QTEST_MAIN(Evidence)
#include "tst_f047.moc"
