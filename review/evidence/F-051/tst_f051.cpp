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

    // The word being composed by an input method when the pen ends the text.
    void composedTextAtFinish()
    {
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::TEXT);
        QTest::mouseClick(c.widget, Qt::LeftButton, {}, QPoint(200, 200));
        QCOMPARE(c.widget->currentState(), Widget::State::TEXTING);
        auto *edit = c.widget->findChild<QPlainTextEdit *>();
        QVERIFY(edit && edit->isVisible());
        QTest::keyClicks(edit, QStringLiteral("hello "));
        QInputMethodEvent compose(QStringLiteral("world"), {}); // an input method's composing text (preedit)
        QApplication::sendEvent(edit, &compose);
        qInfo() << "editor shows committed" << edit->toPlainText() << "and composing" << edit->inputMethodQuery(Qt::ImSurroundingText);
        QTest::mouseClick(c.widget, Qt::LeftButton, {}, QPoint(500, 500)); // the pen lifts elsewhere: the text ends
        QCOMPARE(c.widget->currentState(), Widget::State::IDLE);
        QCOMPARE(c.count(), size_t(1));
        const auto *t = dynamic_cast<const QInkDoc::Text *>(c.page().elements().at(0).get());
        qInfo() << "text on the page:" << t->m_text;
        QCOMPARE(t->m_text, QStringLiteral("hello world")); // FAILS: "hello "
    }
};

QTEST_MAIN(Evidence)
#include "tst_f051.moc"
