// Evidence for F-014 (QInk review, area 01 "Saving and loading", commit 263abef).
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

class TestF014 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void restoredThenDiscardedIsInDiscarded();
    void discardKeepsTheLatestWork();
};

void TestF014::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

// Both belong in tst_commands.
void TestF014::restoredThenDiscardedIsInDiscarded()
{
    const QString folder = emptyRecoveryFolder();
    const QInkDoc::Recovery::Leftover left = leftover(folder, QStringLiteral("Lecture"), QString(), 3);
    QVERIFY(QFile::exists(left.copyPath));
    Window w(50, 500);
    // The writer is busy, as it is with the copy of a large document (the same holds, without
    // this, when Discard comes before the idle delay has passed).
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    QVERIFY(w.window.restore(left));
    QCOMPARE(w.elements(), size_t(3));
    std::thread releaser([&blocker]() {
        QThread::msleep(400);
        blocker.release.release();
    });
    const auto answering = answerModals({clickButton(QMessageBox::Discard)});
    const bool closed = w.window.close();
    releaser.join();
    QVERIFY(closed);
    QTest::qWait(500);
    const QStringList discarded = QDir(folder + QStringLiteral("/discarded")).entryList({QStringLiteral("*.qink")}, QDir::Files);
    qInfo() << "the restored copy is still there:" << QFile::exists(left.copyPath) << "copies:" << recoveryCopies(folder) << "in discarded/:" << discarded;
    QVERIFY2(QFile::exists(left.copyPath) || !discarded.isEmpty(), "the recovered work is nowhere: not in recovery/, not in recovery/discarded/");
}

void TestF014::discardKeepsTheLatestWork()
{
    const QString folder = emptyRecoveryFolder();
    Window w(60000, 60000); // copies only when asked
    w.draw(100);
    w.window.autosave().writeNow();
    w.window.autosave().finish();
    QCOMPARE(recoveryCopies(folder).size(), 1); // a copy with one stroke
    // The writer is busy for a moment, as it is with a large document ("about a second for 30
    // pages", ADR 0032), and the user answers the question quickly.
    Blocker blocker;
    blocker.block(w.window.autosave().writer());
    w.draw(150);
    w.draw(200);
    std::thread releaser([&blocker]() {
        QThread::msleep(300);
        blocker.release.release();
    });
    const auto answering = answerModals({clickButton(QMessageBox::Discard)});
    const bool closed = w.window.close();
    releaser.join();
    QVERIFY(closed);
    QTest::qWait(300);
    const QString discardedFolder = folder + QStringLiteral("/discarded");
    const QStringList discarded = QDir(discardedFolder).entryList({QStringLiteral("*.qink")}, QDir::Files);
    QCOMPARE(discarded.size(), 1);
    const size_t kept = elementsInFile(QDir(discardedFolder).filePath(discarded.first()));
    qInfo() << "strokes drawn: 3; in the discarded copy:" << kept;
    QCOMPARE(kept, size_t(3)); // ADR 0032: "Discard moves it, brought up to date", "waits for one write"
}

QTEST_MAIN(TestF014)
#include "tst_f014_discard.moc"
