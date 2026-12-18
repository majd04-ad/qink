// Review evidence for F-035 (QInk 1.0 review, commit 263abef). A Qt6::Test case on a real canvas:
// add to tests/CMakeLists.txt with
//   qink_add_test(tst_f035_text_reopened QInkApp)
//   target_sources(tst_f035_text_reopened PRIVATE cursors.qrc)
// Fails at 263abef: a text opened with the text tool and closed again, nothing typed, moves above
// the stroke drawn over it, adds an undo step and makes the saved document "changed".

#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/editing/editor.h"
#include "core/formats/qinkdoc.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QTest>

using namespace QInkDoc;

class TestF035 : public QObject
{
    Q_OBJECT

private slots:
    void openingATextAndClosingItChangesNothing();
};

void TestF035::openingATextAndClosingItChangesNothing()
{
    QScrollArea area;
    area.resize(800, 600);
    auto *widget = new Widget(&area);
    area.show();
    widget->setDocument(Document());
    widget->zoomTo(1.0);
    Editor &editor = widget->editor();
    const auto tap = [&](QPointF pos) {
        for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, pos, widget->mapToGlobal(pos), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(widget, &event);
        }
    };
    // The order of the page's elements, bottom first: T a text, S a stroke.
    const auto order = [&]() {
        QString s;
        for (const auto &element : editor.document().pages[0].elements()) {
            s += dynamic_cast<const Text *>(element.get()) ? u'T' : u'S';
        }
        return s;
    };

    // A text, and a stroke drawn over it afterwards.
    widget->setCurrentTool(Widget::Tool::TEXT);
    auto *edit = widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    tap({100, 100});
    edit->setPlainText(QStringLiteral("Hello"));
    tap({400, 400});
    Stroke stroke;
    stroke.points << QPointF(90, 95) << QPointF(160, 110);
    stroke.pressures << 1.0 << 1.0;
    stroke.penWidth = 8.0;
    stroke.color = black;
    stroke.pattern = solidLinePattern;
    editor.undoStack().push(new AddElementCommand(&editor, 0, stroke.clone()));
    QCOMPARE(order(), QStringLiteral("TS"));
    editor.setSaved(); // the document is saved
    QVERIFY(!editor.isModified());
    const int steps = editor.undoStack().count();

    tap({105, 100}); // on the text: it opens
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    tap({400, 400}); // beside it: it closes, nothing typed
    QVERIFY(!edit->isVisible());

    qInfo() << "order" << order() << "undo steps" << steps << "->" << editor.undoStack().count() << "changed" << editor.isModified();
    QCOMPARE(order(), QStringLiteral("TS"));
    QCOMPARE(editor.undoStack().count(), steps);
    QVERIFY(!editor.isModified());
}

QTEST_MAIN(TestF035)
#include "tst_f035_text_reopened.moc"
