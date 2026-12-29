// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the text tool: its editor on the page, and when a text goes onto the page.

#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/formats/qinkdoc.h"
#include "core/model/text.h"
#include "testcanvas.h"

#include <QApplication>
#include <QInputMethodEvent>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTest>

using State = Widget::State;

class TestText : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void textEditorFollowsTheScroll();
    void textEditorEndsWhereTheCanvasDoes();
    void textEditorShowsTextColors();
    void textGoesOnThePageItWasStartedOn();
    void textIsOneUndoStep();
    void wordStillComposedGoesOnThePage();
    void blankTextIsNotAdded_data();
    void blankTextIsNotAdded();
    void textEditedToBlankIsRemoved();
    void textOpenedAndClosedIsUnchanged_data();
    void textOpenedAndClosedIsUnchanged();
    void editedTextStaysInItsPlace();
    void pageChangesEndTextEditing_data();
    void pageChangesEndTextEditing();
    void savingEndsTextEditing();
    void cloneOfWindowWritingText();
    void textEditorMatchesThePage_data();
    void textEditorMatchesThePage();
};

void TestText::initTestCase()
{
    prepareAppTests();
}

// The editor of a text lies on its page: it moves with it as the view scrolls, out of it too, and
// the text goes where it was begun.
void TestText::textEditorFollowsTheScroll()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {200, 300});
    canvas.pen(QEvent::MouseButtonRelease, {200, 300});
    auto *edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    const auto inView = [&] {
        return edit->mapTo(canvas.area.viewport(), QPoint(0, 0));
    };
    const QPoint before = inView();
    canvas.area.verticalScrollBar()->setValue(100);
    QCOMPARE(inView(), before - QPoint(0, 100));
    edit->setPlainText(QStringLiteral("Hello, a longer text"));
    QCOMPARE(inView(), before - QPoint(0, 100));
    canvas.area.verticalScrollBar()->setValue(700);
    QCOMPARE(inView(), before - QPoint(0, 700));
    canvas.area.verticalScrollBar()->setValue(0);
    QCOMPARE(inView(), before);
    canvas.widget->finishEditing();
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const auto *text = dynamic_cast<const QInkDoc::Text *>(canvas.page(0).elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_transform.dx(), 200.0);
    QCOMPARE(text->m_transform.dy(), 300.0 - text->m_font.pointSizeF() / 2.0);
}

// A text wider than the room left on the page shows and takes the pen on the canvas only, not on the
// desk beside it.
void TestText::textEditorEndsWhereTheCanvasDoes()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF nearTheEdge(canvas.widget->canvasRect().width() - 20, 300);
    canvas.pen(QEvent::MouseButtonPress, nearTheEdge);
    canvas.pen(QEvent::MouseButtonRelease, nearTheEdge);
    auto *edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("A text that goes on past the page"));
    const QRect lies = canvas.widget->canvasRect();
    const QPoint onThePage(lies.right() - 5, edit->geometry().center().y());
    const QPoint onTheDesk(lies.right() + 15, onThePage.y());
    QVERIFY(edit->geometry().contains(onTheDesk));
    QCOMPARE(canvas.widget->childAt(onTheDesk), nullptr);
    QVERIFY(canvas.widget->childAt(onThePage));
    canvas.area.verticalScrollBar()->setValue(30);
    QCOMPARE(canvas.widget->childAt(onTheDesk - QPoint(0, 30)), nullptr);
    QVERIFY(canvas.widget->childAt(onThePage - QPoint(0, 30)));
}

// The text tool's editor shows the text in its own color on the page's background, whatever the
// desktop palette, so it stays legible.
void TestText::textEditorShowsTextColors()
{
    const QPalette original = QApplication::palette();
    QPalette dark = original;
    dark.setColor(QPalette::Base, QColor(30, 30, 30));
    dark.setColor(QPalette::Text, QColor(235, 235, 235));
    QApplication::setPalette(dark);

    Canvas canvas;
    canvas.page().setBackgroundColor(QColor(255, 250, 220));
    canvas.widget->setPenColor(QInkDoc::red);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(120, 120)).toPoint());

    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QVERIFY(edit->isVisible());
    edit->ensurePolished();
    const QColor text = edit->palette().color(QPalette::Text);
    const QColor base = edit->palette().color(QPalette::Base);
    QApplication::setPalette(original);
    QCOMPARE(text, QInkDoc::red);
    QCOMPARE(base, QColor(255, 250, 220));
}

void TestText::textGoesOnThePageItWasStartedOn()
{
    // Text stays on the page it was started on when the tap that ends editing is on another page.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    canvas.pen(QEvent::MouseButtonPress, {100, 700});
    canvas.pen(QEvent::MouseButtonRelease, {100, 700});
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello"));

    canvas.pen(QEvent::MouseButtonPress, {100, 900}); // on page 1
    canvas.pen(QEvent::MouseButtonRelease, {100, 900});
    QVERIFY(!edit->isVisible());
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QVERIFY(canvas.page(1).elements().empty());
}

void TestText::textIsOneUndoStep()
{
    // Writing new text, and editing text, are one undo step each.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("endMacro")));
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    const auto tap = [&](QPointF pos) {
        canvas.pen(QEvent::MouseButtonPress, pos);
        canvas.pen(QEvent::MouseButtonRelease, pos);
    };
    const auto text = [&]() {
        return dynamic_cast<const QInkDoc::Text *>(canvas.page(0).elements().at(0).get())->m_text;
    };

    const int depth = canvas.stack().count();
    tap({100, 100});
    edit->setPlainText(QStringLiteral("Hello"));
    tap({400, 400});
    QCOMPARE(canvas.stack().count(), depth + 1);
    QCOMPARE(text(), QStringLiteral("Hello"));

    tap({105, 100}); // on the text
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    edit->setPlainText(QStringLiteral("Hello again"));
    tap({400, 400});
    QCOMPARE(canvas.stack().count(), depth + 2);
    QCOMPARE(text(), QStringLiteral("Hello again"));

    canvas.stack().undo();
    QCOMPARE(text(), QStringLiteral("Hello"));
    canvas.stack().undo();
    QVERIFY(canvas.page(0).elements().empty());
}

// Adding or removing pages while text is being written first puts the text on its page, so that it
// does not end up on a page that moved or is gone.
void TestText::pageChangesEndTextEditing_data()
{
    QTest::addColumn<QString>("change");
    QTest::addColumn<size_t>("pages");
    QTest::addColumn<size_t>("textPage");

    QTest::newRow("remove the page") << QStringLiteral("remove") << size_t(1) << size_t(1);
    QTest::newRow("add a page before") << QStringLiteral("before") << size_t(3) << size_t(2);
    QTest::newRow("add a page at the beginning") << QStringLiteral("beginning") << size_t(3) << size_t(2);
    QTest::newRow("add a page after") << QStringLiteral("after") << size_t(3) << size_t(1);
}

void TestText::pageChangesEndTextEditing()
{
    QFETCH(QString, change);
    QFETCH(size_t, pages);
    QFETCH(size_t, textPage);

    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->pageLast();
    QCOMPARE(canvas.widget->currentPage(), size_t(1));
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF onPage1(100, canvas.widget->pageLayout().pageTop(1) + 100);
    canvas.pen(QEvent::MouseButtonPress, onPage1);
    canvas.pen(QEvent::MouseButtonRelease, onPage1);
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello"));

    if (change == u"remove") {
        canvas.widget->pageRemove();
    } else if (change == u"before") {
        canvas.widget->pageAddBefore();
    } else if (change == u"beginning") {
        canvas.widget->pageAddBeginning();
    } else {
        canvas.widget->pageAddAfter();
    }

    QVERIFY(!edit->isVisible());
    QCOMPARE(canvas.widget->currentState(), State::IDLE);
    QVERIFY(canvas.widget->inputEnabled());
    QCOMPARE(canvas.document().pages.size(), pages);
    if (change == u"remove") {
        canvas.stack().undo(); // the page comes back with the text
    }
    QCOMPARE(canvas.page(textPage).elements().size(), size_t(1));

    // The next tap works as usual.
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseButtonRelease, {100, 100});
    QVERIFY(edit->isVisible());
}

// Saving while a text is being changed saves the text as it is.
void TestText::savingEndsTextEditing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fileName = dir.filePath(QStringLiteral("text.qink"));
    {
        QInkDoc::Document document;
        QInkDoc::Text text;
        text.m_text = QStringLiteral("Hello");
        text.m_font.setPointSizeF(12);
        text.m_transform = QTransform::fromTranslate(100, 100);
        document.pages.edit(0).appendElement(text.clone());
        QVERIFY(document.saveQInk(fileName));
    }

    MainWindow window;
    QVERIFY(window.loadFile(fileName));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto widget = window.findChild<Widget *>();
    window.setTool(Widget::Tool::TEXT);
    const QPointF onText = widget->pageLayout().toCanvas(widget->editor().document().pages[0].elements().at(0)->boundingRect().center(), 0);
    for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,
                          onWidget(*widget, onText),
                          widget->toGlobal(onText),
                          Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                          Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }
    auto edit = widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->setPlainText(QStringLiteral("Hello again"));

    QVERIFY(window.saveFile());
    window.waitForSaves();
    QVERIFY(!edit->isVisible());
    QInkDoc::Document saved;
    QVERIFY(saved.loadQInk(fileName));
    QCOMPARE(saved.pages[0].elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(saved.pages[0].elements().at(0).get())->m_text, QStringLiteral("Hello again"));
}

// A window cloned while text is being written shows the document without the text editor, ready
// to be drawn on.
void TestText::cloneOfWindowWritingText()
{
    Canvas first{QString()};
    first.widget->setCurrentTool(Widget::Tool::TEXT);
    first.pen(QEvent::MouseButtonPress, {100, 100});
    first.pen(QEvent::MouseButtonRelease, {100, 100});
    QCOMPARE(first.widget->currentState(), State::TEXTING);

    Canvas second{QString()};
    second.widget->cloneFrom(*first.widget);
    QCOMPARE(second.widget->currentState(), State::IDLE);
    QCOMPARE(first.widget->currentState(), State::TEXTING);
}

namespace
{

QInkDoc::Text textAt(const QString &string, QPointF at)
{
    QInkDoc::Text text;
    text.m_text = string;
    text.m_font.setPointSizeF(12);
    text.m_transform = QTransform::fromTranslate(at.x(), at.y());
    return text;
}

// The page's elements by kind, in its order.
QString kinds(const QInkDoc::Page &page)
{
    QString all;
    for (const auto &element : page.elements()) {
        all += dynamic_cast<const QInkDoc::Text *>(element.get()) ? u'T' : u'S';
    }
    return all;
}

// Opens the first text of the first page with a tap of the text tool.
QPlainTextEdit *openText(Canvas &canvas)
{
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    const QPointF at = canvas.widget->pageLayout().toCanvas(canvas.document().pages.at(0).elements().at(0)->boundingRect().center(), 0);
    canvas.pen(QEvent::MouseButtonPress, at);
    canvas.pen(QEvent::MouseButtonRelease, at);
    return canvas.widget->findChild<QPlainTextEdit *>();
}

}

void TestText::wordStillComposedGoesOnThePage()
{
    // An on-screen keyboard, or an input method, composes a word in the editor and gives it only
    // when it is done, such as at the next space. A text that ends first keeps the word.
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 200)).toPoint());
    QTest::keyClicks(edit, QStringLiteral("hello !"));
    QTest::keyClick(edit, Qt::Key_Left);
    QInputMethodEvent compose(QStringLiteral("world"), {});
    QApplication::sendEvent(edit, &compose);
    QCOMPARE(edit->toPlainText(), QStringLiteral("hello !")); // not in the text yet
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(500, 500)).toPoint());
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(0).get())->m_text, QStringLiteral("hello world!"));

    // The only word, ended by another tool. Nothing of the first text comes along.
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 400)).toPoint());
    QApplication::sendEvent(edit, &compose);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page().elements().size(), size_t(2));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(1).get())->m_text, QStringLiteral("world"));
}

void TestText::blankTextIsNotAdded_data()
{
    QTest::addColumn<QString>("typed");
    QTest::newRow("nothing") << QString();
    QTest::newRow("a space") << QStringLiteral(" ");
    QTest::newRow("a line break") << QStringLiteral("\n");
    QTest::newRow("spaces, a tab and line breaks") << QStringLiteral("  \t\n \n");
}

void TestText::blankTextIsNotAdded()
{
    // Nothing of it would show: it is no element, no undo step, and in no recovery copy.
    QFETCH(QString, typed);
    Canvas canvas{QString()};
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 200)).toPoint());
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    edit->insertPlainText(typed);
    QVERIFY(canvas.widget->snapshot().pages.at(0).elements().empty());
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(!edit->isVisible());
    QVERIFY(canvas.page().elements().empty());
    QCOMPARE(canvas.stack().count(), 0);
}

void TestText::textEditedToBlankIsRemoved()
{
    // As a text emptied is. One that was blank before, from an older file, stays while it is not
    // changed.
    Canvas canvas{QString()};
    QInkDoc::Text text;
    text.m_font.setPointSizeF(12);
    text.m_transform = QTransform::fromTranslate(100, 100);
    text.m_text = QStringLiteral("Hello");
    canvas.page().appendElement(text.clone());
    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    const auto open = [&] {
        canvas.widget->setCurrentTool(Widget::Tool::TEXT);
        const QPointF onText = canvas.widget->pageLayout().toCanvas(canvas.page().elements().at(0)->boundingRect().center(), 0);
        QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, onText).toPoint());
    };
    open();
    QCOMPARE(edit->toPlainText(), QStringLiteral("Hello"));
    edit->setPlainText(QStringLiteral(" \n"));
    QVERIFY(canvas.widget->snapshot().pages.at(0).elements().empty());
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QVERIFY(canvas.page().elements().empty());
    canvas.stack().undo();
    QCOMPARE(canvas.page().elements().size(), size_t(1));

    canvas.page().removeElementAt(0);
    text.m_text = QStringLiteral("    \n    ");
    canvas.page().appendElement(text.clone());
    open();
    QVERIFY(edit->isVisible());
    QCOMPARE(edit->toPlainText(), text.m_text);
    QCOMPARE(canvas.widget->snapshot().pages.at(0).elements().size(), size_t(1));
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    QCOMPARE(canvas.page().elements().size(), size_t(1));
}

void TestText::textOpenedAndClosedIsUnchanged_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("typedAndTakenBack");
    QTest::newRow("looked at") << QStringLiteral("Hello") << false;
    QTest::newRow("typed and taken back") << QStringLiteral("Hello") << true;
    QTest::newRow("with a no-break space") << QStringLiteral("5\u00a0km") << false; // the editor gives a plain one
}

void TestText::textOpenedAndClosedIsUnchanged()
{
    // It stays under what was drawn over it, and there is nothing to undo or save (F-035).
    QFETCH(QString, text);
    QFETCH(bool, typedAndTakenBack);
    Canvas canvas{QString()};
    canvas.page().appendElement(textAt(text, {100, 100}).clone());
    canvas.page().appendElement(strokeAt(300, 300));
    const QByteArray before = snapshot(canvas.page());
    QPlainTextEdit *edit = openText(canvas);
    QVERIFY(edit && edit->isVisible());
    QCOMPARE(kinds(canvas.page()), QStringLiteral("S"));
    QVERIFY(!canvas.widget->editor().isModified());
    QCOMPARE(snapshot(canvas.widget->snapshot().pages.at(0)), before);
    if (typedAndTakenBack) {
        edit->insertPlainText(QStringLiteral("x"));
        edit->textCursor().deletePreviousChar();
        QCOMPARE(edit->toPlainText(), text);
    }
    canvas.widget->finishEditing();
    QVERIFY(!edit->isVisible());
    QCOMPARE(snapshot(canvas.page()), before);
    QCOMPARE(canvas.stack().count(), 0);
    QVERIFY(!canvas.widget->editor().isModified());
}

void TestText::editedTextStaysInItsPlace()
{
    Canvas canvas{QString()};
    canvas.page().appendElement(textAt(QStringLiteral("Hello"), {100, 100}).clone());
    canvas.page().appendElement(strokeAt(300, 300));
    const QByteArray before = snapshot(canvas.page());
    openText(canvas)->setPlainText(QStringLiteral("Hello again"));
    canvas.widget->finishEditing();
    QCOMPARE(kinds(canvas.page()), QStringLiteral("TS"));
    QCOMPARE(dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(0).get())->m_text, QStringLiteral("Hello again"));
    QCOMPARE(canvas.stack().count(), 1);
    canvas.widget->undo();
    QCOMPARE(snapshot(canvas.page()), before);
    // Emptied, it is gone, in one step too.
    openText(canvas)->clear();
    canvas.widget->finishEditing();
    QCOMPARE(kinds(canvas.page()), QStringLiteral("S"));
    canvas.widget->undo();
    QCOMPARE(snapshot(canvas.page()), before);
}

// The text editor shows text as large as the page will, and where it will be. A text's point size
// is in page units, so at zoom 2 a text of 24 points is 48 pixels.
void TestText::textEditorMatchesThePage_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("zoom 1") << 1.0;
    QTest::newRow("zoom 2") << 2.0;
}

void TestText::textEditorMatchesThePage()
{
    QFETCH(qreal, zoom);

    Canvas canvas{QString()};
    canvas.widget->zoomTo(zoom);
    QFont font(QStringLiteral("Sans Serif"));
    font.setPointSizeF(24);
    canvas.widget->setPenFont(font);
    canvas.widget->setCurrentTool(Widget::Tool::TEXT);
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(120, 120)).toPoint());

    auto edit = canvas.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit);
    QVERIFY(edit->isVisible());
    QFont expected = font;
    expected.setPixelSize(static_cast<int>(24 * zoom));
    QCOMPARE(QFontMetricsF(edit->font(), edit).height(), QFontMetricsF(expected, edit).height());

    const QPointF editPos = canvas.widget->fromView(edit->pos()); // on the canvas

    // The editor's top is where the text's top will be on the page: half the text's size above the pen.
    QTest::keyClicks(edit, QStringLiteral("Hi"));
    QTest::mouseClick(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(300, 400)).toPoint());
    QCOMPARE(canvas.page().elements().size(), size_t(1));
    auto text = dynamic_cast<const QInkDoc::Text *>(canvas.page().elements().at(0).get());
    QVERIFY(text);
    QCOMPARE(text->m_text, QStringLiteral("Hi"));
    const QPointF topLeft(text->m_transform.dx(), text->m_transform.dy());
    QCOMPARE(topLeft, QPointF(120, 120) / zoom - QPointF(0, 12));
    QCOMPARE(qRound(editPos.y()), qRound(canvas.widget->pageLayout().toCanvas(topLeft, 0).y()));
}

QTEST_MAIN(TestText)

#include "tst_text.moc"
