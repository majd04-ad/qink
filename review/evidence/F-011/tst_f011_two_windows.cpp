// Evidence for F-011 (QInk review, area 01 "Saving and loading", commit 263abef).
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

class TestF011 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void secondWindowDoesNotSilentlyReplaceTheOthersSave();
};

void TestF011::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

// Belongs in tst_commands.
void TestF011::secondWindowDoesNotSilentlyReplaceTheOthersSave()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString fileName = dir.filePath(QStringLiteral("shared.qink"));
    QVERIFY(documentWith(1).saveQInk(fileName));
    Window a;
    Window b;
    QStringList told;
    const auto answering = answerModals({record(told, QMessageBox::Cancel), record(told, QMessageBox::Cancel)});
    QVERIFY(a.window.loadFile(fileName));
    QVERIFY(b.window.loadFile(fileName));
    qInfo() << "told when the second window opened the file:" << told;
    a.draw(100);
    a.draw(150);
    a.draw(200);
    QVERIFY(a.window.saveFile());
    a.window.autosave().finishSaves();
    QCOMPARE(elementsInFile(fileName), size_t(4));
    b.draw(300);
    b.window.saveFile();
    b.window.autosave().finishSaves();
    QTest::qWait(100);
    const size_t inFile = elementsInFile(fileName);
    qInfo() << "told:" << told << "elements in the file: 4 after A saved," << inFile << "after B saved";
    qInfo() << "window A has" << a.elements() << "elements, shows" << a.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text()
            << "and is modified:" << a.widget->editor().isModified();
    const auto closing = answerModals({clickButton(QMessageBox::Discard), clickButton(QMessageBox::Discard)});
    a.window.close();
    b.window.close();
    QVERIFY2(inFile >= 4 || !told.isEmpty(), "window B replaced what window A had saved, without a question");
}

QTEST_MAIN(TestF011)
#include "tst_f011_two_windows.moc"
