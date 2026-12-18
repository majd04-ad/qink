// Evidence for F-008 (QInk review, area 01 "Saving and loading", commit 263abef).
// A Qt6::Test case: it states what should hold, and FAILS at the reviewed commit.
// The helpers are copied from tests/tst_commands.cpp, so that each test function can be pasted
// into that file as it is.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/mainwindow.h"
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <functional>
#include <memory>
#include <thread>

using QInkDoc::Stroke;

namespace
{

std::unique_ptr<QInkDoc::Element> strokeAt(qreal x, qreal y)
{
    Stroke stroke;
    stroke.points = QPolygonF({QPointF(x, y), QPointF(x + 10, y + 5)});
    stroke.pressures = {1.0, 1.0};
    stroke.color = QInkDoc::blue;
    stroke.penWidth = 1.41;
    stroke.pattern = QInkDoc::solidLinePattern;
    return stroke.clone();
}

[[maybe_unused]] QInkDoc::Document documentWith(int strokes)
{
    QInkDoc::Document document;
    for (int i = 0; i < strokes; ++i) {
        document.pages.edit(0).appendElement(strokeAt(20, 20 + 30 * i));
    }
    return document;
}

// Answers the modal windows that show, one answer each, as tst_commands does.
[[nodiscard]] std::unique_ptr<QTimer> answerModals(QList<std::function<void(QWidget *)>> answers)
{
    auto timer = std::make_unique<QTimer>();
    auto queue = std::make_shared<QList<std::function<void(QWidget *)>>>(std::move(answers));
    auto answered = std::make_shared<QPointer<QWidget>>();
    QTimer *ticks = timer.get();
    QObject::connect(ticks, &QTimer::timeout, [ticks, queue, answered]() {
        if (queue->isEmpty()) {
            ticks->stop();
            return;
        }
        QWidget *modal = QApplication::activeModalWidget();
        if (!modal || modal == *answered) {
            return;
        }
        *answered = modal;
        queue->takeFirst()(modal);
    });
    timer->start(10);
    return timer;
}

[[maybe_unused]] std::function<void(QWidget *)> clickButton(QMessageBox::StandardButton button)
{
    return [button](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            box->button(button)->click();
        }
    };
}

// Records the text of a message box that shows and clicks the button given (or closes the box
// when it has no such button). Any other dialog (a file dialog, say) is recorded and rejected.
[[maybe_unused]] std::function<void(QWidget *)> record(QStringList &texts, QMessageBox::StandardButton button)
{
    return [&texts, button](QWidget *modal) {
        if (auto box = qobject_cast<QMessageBox *>(modal)) {
            texts << box->text();
            if (auto *b = box->button(button)) {
                b->click();
            } else {
                box->close();
            }
        } else if (auto dialog = qobject_cast<QDialog *>(modal)) {
            texts << QStringLiteral("dialog: ") + dialog->windowTitle();
            dialog->reject();
        }
    };
}

QString emptyRecoveryFolder()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    QDir(folder).removeRecursively();
    QDir().mkpath(folder);
    return folder;
}

[[maybe_unused]] QStringList recoveryCopies(const QString &folder)
{
    return QDir(folder).entryList({QStringLiteral("*.qink")}, QDir::Files);
}

// How many elements the first page of a saved file has (999999: the file cannot be read).
[[maybe_unused]] size_t elementsInFile(const QString &fileName)
{
    QInkDoc::Document saved;
    return saved.loadQInk(fileName) ? saved.pages.at(0).elements().size() : size_t(999999);
}

[[maybe_unused]] QByteArray bytesOf(const QString &fileName)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct Window {
    MainWindow window;
    Widget *widget;
    explicit Window(int idleMs = 50, int ceilingMs = 500)
    {
        window.autosave().setDelays(idleMs, ceilingMs);
        window.show();
        if (!QTest::qWaitForWindowExposed(&window)) {
            qFatal("the window is not shown");
        }
        widget = window.findChild<Widget *>();
        window.setTool(Widget::Tool::PEN);
    }
    void pen(QEvent::Type type, QPointF pos)
    {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, pos, widget->mapToGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }
    void draw(qreal y)
    {
        pen(QEvent::MouseButtonPress, QPointF(100, y));
        pen(QEvent::MouseMove, QPointF(150, y + 10));
        pen(QEvent::MouseMove, QPointF(200, y + 20));
        pen(QEvent::MouseButtonRelease, QPointF(200, y + 20));
    }
    size_t elements() const
    {
        return widget->editor().document().pages.at(0).elements().size();
    }
};

// Keeps the writer thread busy, as the copy of a large document does.
struct [[maybe_unused]] Blocker {
    QSemaphore started;
    QSemaphore release;
    QSemaphore done;
    bool blocking = false;
    void block(QInkDoc::Recovery::Writer &writer)
    {
        blocking = true;
        writer.runOnThread([this]() {
            started.release();
            release.acquire();
            done.release();
        });
        started.acquire();
    }
    ~Blocker()
    {
        if (blocking) {
            if (!done.tryAcquire()) {
                release.release();
                done.acquire();
            }
        }
    }
};

// A copy of unsaved work as a crashed QInk leaves it.
[[maybe_unused]] QInkDoc::Recovery::Leftover leftover(const QString &folder, const QString &docName, const QString &original, int strokes)
{
    QString path;
    {
        QInkDoc::Recovery::Copy copy(folder, docName, QDateTime::currentDateTime());
        QInkDoc::Recovery::Info info{docName, original, QInkDoc::Recovery::fingerprint(original), QDateTime::currentDateTimeUtc()};
        if (!copy.write(documentWith(strokes), info)) {
            qFatal("cannot write a copy");
        }
        path = copy.path();
    }
    for (const QInkDoc::Recovery::Leftover &found : QInkDoc::Recovery::leftovers(folder)) {
        if (found.copyPath == path) {
            return found;
        }
    }
    qFatal("no leftover");
}

}

class TestF008 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void textWithControlCharacterCanBeSaved_data();
    void textWithControlCharacterCanBeSaved();
    void pastedVerticalTabDoesNotStopSaving();
};

void TestF008::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

void TestF008::textWithControlCharacterCanBeSaved_data()
{
    QTest::addColumn<QString>("content");
    QTest::newRow("plain (passes)") << QStringLiteral("hello");
    QTest::newRow("form feed") << QStringLiteral("a\fb");
    QTest::newRow("vertical tab") << QStringLiteral("a\vb");
    QTest::newRow("U+0001") << QString(QChar(1));
    QTest::newRow("escape") << QStringLiteral("a\x1b[0m");
    QTest::newRow("NUL") << QString(QChar(0));
    QTest::newRow("U+FFFE") << QString(QChar(0xfffe));
    QTest::newRow("U+FFFF") << QString(QChar(0xffff));
    QTest::newRow("lone surrogate") << QString(QChar(0xd800));
}

// Core only (QInkCore): belongs in tst_fileformat.
void TestF008::textWithControlCharacterCanBeSaved()
{
    QFETCH(QString, content);
    QInkDoc::Document document;
    for (int i = 0; i < 3; ++i) {
        document.pages.edit(0).appendElement(strokeAt(20, 20 + 30 * i)); // the user's ink
    }
    QInkDoc::Text text;
    text.m_text = content;
    text.m_color = Qt::black;
    text.m_font = QFont(QStringLiteral("Sans"), 12);
    document.pages.edit(0).appendElement(text.clone());

    QTemporaryDir dir;
    const bool hasXml = !document.toQInkXml().isEmpty();
    const bool saved = document.saveQInk(dir.filePath(QStringLiteral("t.qink")));
    QInkDoc::XoppLosses losses;
    const bool exported = QInkDoc::saveXopp(document, dir.filePath(QStringLiteral("t.xopp")), losses);
    qInfo() << "toQInkXml gives XML:" << hasXml << "saveQInk:" << saved << "saveXopp:" << exported;
    QVERIFY2(hasXml, "toQInkXml() returns nothing: the whole document cannot be written");
    QVERIFY2(saved, "saveQInk fails for the whole document");
    QVERIFY2(exported, "saveXopp fails for the whole document");
    QCOMPARE(elementsInFile(dir.filePath(QStringLiteral("t.qink"))), size_t(4));
}

// On a real main window: belongs in tst_commands.
void TestF008::pastedVerticalTabDoesNotStopSaving()
{
    const QString folder = emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("notes.qink"));
    Window w;
    w.draw(100);
    QVERIFY(w.window.saveAs(fileName));
    w.window.autosave().finishSaves();
    QCOMPARE(elementsInFile(fileName), size_t(1));

    // A text box, and text pasted into it that holds a vertical tab, as PowerPoint and Word put
    // on the clipboard for a line break inside a paragraph.
    w.window.setTool(Widget::Tool::TEXT);
    w.pen(QEvent::MouseButtonPress, QPointF(100, 300));
    w.pen(QEvent::MouseButtonRelease, QPointF(100, 300));
    auto *edit = w.widget->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QGuiApplication::clipboard()->setText(QStringLiteral("first line\vsecond line"));
    edit->paste();
    w.widget->finishEditing();
    QCOMPARE(w.elements(), size_t(2));
    auto *text = dynamic_cast<const QInkDoc::Text *>(w.widget->editor().document().pages.at(0).elements().at(1).get());
    QVERIFY(text);
    qInfo() << "text on the page:" << text->m_text;

    // The user goes on writing, then saves.
    QSignalSpy failedCopy(&w.window.autosave(), &Autosave::failed);
    w.window.setTool(Widget::Tool::PEN);
    w.draw(400);
    w.draw(450);
    QTest::qWait(700); // the copy of unsaved work is due after 50 ms, at the latest after 500 ms
    w.window.autosave().finish();
    const QStringList copies = recoveryCopies(folder);
    qInfo() << "recovery copies:" << copies << "Autosave::failed emitted:" << failedCopy.size()
            << "status bar:" << w.window.statusBar()->currentMessage();
    QStringList told;
    const auto answering = answerModals({record(told, QMessageBox::Ok)});
    QVERIFY(w.window.saveFile());
    w.window.autosave().finishSaves();
    QTest::qWait(200);
    const size_t inFile = elementsInFile(fileName);
    qInfo() << "told on Save:" << told << "elements in the file after Save:" << inFile << "of" << w.elements();
    const auto closing = answerModals({clickButton(QMessageBox::Discard)});
    w.window.close();
    QVERIFY2(!copies.isEmpty(), "no copy of the unsaved work could be written");
    QVERIFY2(told.isEmpty(), "Save failed with a warning box");
    QCOMPARE(inFile, size_t(4));
}

QTEST_MAIN(TestF008)
#include "tst_f008_control_character.moc"
