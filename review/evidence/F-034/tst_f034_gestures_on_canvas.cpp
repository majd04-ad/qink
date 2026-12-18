// Review evidence for F-034 (QInk 1.0 review, commit 263abef). A Qt6::Test case on a real canvas:
// add to tests/CMakeLists.txt with
//   qink_add_test(tst_f034_gestures_on_canvas QInkApp)
//   target_sources(tst_f034_gestures_on_canvas PRIVATE cursors.qrc)
// Fails at 263abef: a selection dragged twice, the pen lifted in between, is one undo step, and
// one Undo takes back both drags.

#include "app/canvas/widget.h"
#include "core/editing/editor.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScrollArea>
#include <QTest>

using namespace QInkDoc;

class TestF034Canvas : public QObject
{
    Q_OBJECT

private slots:
    void twoDragsAreTwoUndoSteps();
};

void TestF034Canvas::twoDragsAreTwoUndoSteps()
{
    QScrollArea area;
    area.resize(800, 600);
    auto *widget = new Widget(&area);
    area.show();
    widget->setDocument(Document());
    widget->zoomTo(1.0);
    Editor &editor = widget->editor();
    // The pen as the mouse: down at the first point, moves, up at the last (as tst_commands does).
    const auto draw = [&](const QList<QPointF> &path) {
        const auto send = [&](QEvent::Type type, QPointF pos) {
            const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent event(type, pos, widget->mapToGlobal(pos), button, buttons, Qt::NoModifier);
            QApplication::sendEvent(widget, &event);
        };
        send(QEvent::MouseButtonPress, path.first());
        for (qsizetype i = 1; i < path.size(); ++i) {
            send(QEvent::MouseMove, path.at(i));
        }
        send(QEvent::MouseButtonRelease, path.last());
    };
    const auto left = [&]() {
        return editor.selection().elements().at(0)->boundingRect().left();
    };

    widget->setCurrentTool(Widget::Tool::PEN);
    draw({{100, 100}, {150, 100}, {200, 100}});
    widget->setCurrentTool(Widget::Tool::SELECT);
    draw({{50, 50}, {250, 50}, {250, 150}, {50, 150}, {50, 60}}); // a loop around it, clockwise
    QVERIFY(editor.isSelectionShown());
    QCOMPARE(editor.selection().elements().size(), size_t(1));
    const int steps = editor.undoStack().count();
    const qreal start = left();

    draw({{150, 100}, {200, 100}, {250, 100}}); // first drag: 100 to the right
    const qreal afterFirst = left();
    QCOMPARE(afterFirst, start + 100);
    draw({{250, 100}, {250, 150}, {250, 300}}); // second drag, later: 200 down
    QVERIFY(editor.isSelectionShown());

    qInfo() << "undo steps for two drags:" << editor.undoStack().count() - steps;
    widget->undo(); // meant to take back the second drag
    qInfo() << "left edge at the start" << start << "after the first drag" << afterFirst << "after one Undo" << left();
    QCOMPARE(left(), afterFirst);
    QCOMPARE(editor.undoStack().count() - steps, 2);
}

QTEST_MAIN(TestF034Canvas)
#include "tst_f034_gestures_on_canvas.moc"
