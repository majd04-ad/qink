// Review evidence (QInk 1.0 review, area 06 Tools). A Qt6::Test program: links QInkApp and QInkCore,
// runs on the offscreen platform. See README.md beside it.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "core/model/document.h"
#include "core/formats/xopp.h"
#include <QPlainTextEdit>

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

class EvidenceFiles : public QObject
{
    Q_OBJECT
    // Saves what Save would write as .qink and as .xopp, and reads both again.
    static QString roundTrip(Canvas &c, const QString &base)
    {
        QInkDoc::Document doc = c.widget->snapshot();
        QString out;
        const QString qink = base + ".qink";
        const bool saved = doc.saveQInk(qink);
        QInkDoc::Document again;
        const bool loaded = saved && again.loadQInk(qink);
        out += QStringLiteral("qink: saved %1 loaded %2 elements %3").arg(saved).arg(loaded).arg(loaded ? again.pages[0].elements().size() : 0);
        const QString xopp = base + ".xopp";
        QInkDoc::XoppLosses losses;
        QInkDoc::Document copy = c.widget->snapshot();
        const bool xs = QInkDoc::saveXopp(copy, xopp, losses);
        QInkDoc::Document fromXopp;
        QInkDoc::XoppLosses losses2;
        const bool xl = xs && QInkDoc::loadXopp(fromXopp, xopp, losses2);
        out += QStringLiteral("; xopp: saved %1 loaded %2 elements %3").arg(xs).arg(xl).arg(xl ? fromXopp.pages[0].elements().size() : 0);
        if (loaded && again.pages[0].elements().size() == 1) {
            if (const auto *s = dynamic_cast<const Stroke *>(again.pages[0].elements().at(0).get())) {
                out += QStringLiteral("; read back: %1 points, %2 pressures, box %3x%4").arg(s->points.size()).arg(s->pressures.size())
                           .arg(s->boundingRect().width()).arg(s->boundingRect().height());
            }
        }
        return out;
    }
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
        PageDrawQueue::setThreaded(false);
    }
    void shapeTapFile_data()
    {
        QTest::addColumn<int>("tool");
        QTest::addColumn<int>("fill");
        QTest::addColumn<bool>("pen");
        const QList<QPair<const char *, Widget::Tool>> tools = {{"line", Widget::Tool::LINE}, {"arrow", Widget::Tool::ARROW},
            {"double arrow", Widget::Tool::DOUBLE_ARROW}, {"rectangle", Widget::Tool::RECT}, {"square", Widget::Tool::SQUARE},
            {"ellipse", Widget::Tool::ELLIPSE}, {"circle", Widget::Tool::CIRCLE}, {"triangle", Widget::Tool::TRIANGLE},
            {"right triangle", Widget::Tool::RIGHT_TRIANGLE}, {"axes", Widget::Tool::AXES}};
        for (const auto &t : tools) {
            QTest::addRow("%s, mouse", t.first) << int(t.second) << -1 << false;
            QTest::addRow("%s, pen, filled", t.first) << int(t.second) << 40 << true;
        }
    }
    void shapeTapFile()
    {
        QFETCH(int, tool);
        QFETCH(int, fill);
        QFETCH(bool, pen);
        QTemporaryDir dir;
        Canvas c;
        c.widget->setShapeFill(fill);
        c.widget->setCurrentTool(static_cast<Widget::Tool>(tool));
        if (pen) {
            c.tablet(QEvent::TabletPress, QPointF(300, 300), 0.2);
            c.tablet(QEvent::TabletRelease, QPointF(300, 300), 0.0);
        } else {
            QTest::mousePress(c.widget, Qt::LeftButton, {}, QPoint(300, 300));
            QTest::mouseRelease(c.widget, Qt::LeftButton, {}, QPoint(300, 300));
        }
        QCOMPARE(c.count(), size_t(1));
        const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
        const QString result = roundTrip(c, dir.filePath("tap"));
        qInfo().noquote() << "in memory:" << s->points.size() << "points, fill" << s->fill << ";" << result;
        QVERIFY(result.contains("qink: saved 1 loaded 1 elements 1"));
        QVERIFY(result.contains("xopp: saved 1 loaded 1 elements 1"));
    }
    void whitespaceTextFile()
    {
        QTemporaryDir dir;
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::TEXT);
        QTest::mouseClick(c.widget, Qt::LeftButton, {}, QPoint(200, 200));
        auto *edit = c.widget->findChild<QPlainTextEdit *>();
        QTest::keyClicks(edit, QStringLiteral("  "));
        QTest::keyClick(edit, Qt::Key_Return);
        c.widget->setCurrentTool(Widget::Tool::PEN);
        QCOMPARE(c.count(), size_t(1));
        const QString result = roundTrip(c, dir.filePath("text"));
        qInfo().noquote() << result;
        QInkDoc::Document again;
        QVERIFY(again.loadQInk(dir.filePath("text.qink")));
        if (again.pages[0].elements().size() == 1) {
            const auto *t = dynamic_cast<const QInkDoc::Text *>(again.pages[0].elements().at(0).get());
            qInfo() << "qink text read back:" << (t ? t->m_text : QStringLiteral("<not a text>"));
        }
        QInkDoc::Document fromXopp;
        QInkDoc::XoppLosses l;
        if (QInkDoc::loadXopp(fromXopp, dir.filePath("text.xopp"), l) && fromXopp.pages[0].elements().size() == 1) {
            const auto *t = dynamic_cast<const QInkDoc::Text *>(fromXopp.pages[0].elements().at(0).get());
            qInfo() << "xopp text read back:" << (t ? t->m_text : QStringLiteral("<not a text>"));
        }
    }
};

QTEST_MAIN(EvidenceFiles)
#include "tst_f046_files.moc"
