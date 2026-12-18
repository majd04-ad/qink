// Evidence for F-009 (QInk review, area 01 "Saving and loading", commit 263abef).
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
#include <QFileDialog>
#include <QLineEdit>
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

// Types a name into the Save dialog (Qt's own dialog, as shown where the desktop gives none)
// and accepts it.
[[maybe_unused]] std::function<void(QWidget *)> typeFileName(const QString &path)
{
    return [path](QWidget *modal) {
        if (auto dialog = qobject_cast<QFileDialog *>(modal)) {
            // As a user does: the dialog opens with the proposed name ("<date>-Note-<time>.qink")
            // in the name field, all of it selected, ".qink" included (QFileDialog calls
            // selectAll()), so the first key typed replaces the suffix too. (selectFile() is not
            // used: it leaves the name field alone when the field has the focus, which made this
            // test depend on timing.)
            auto *edit = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
            if (!edit) {
                qFatal("not Qt's own file dialog");
            }
            qInfo().noquote() << "Save dialog proposes" << edit->text() << "| selected:" << edit->selectedText();
            QTest::keyClicks(edit, path);
            static_cast<QDialog *>(dialog)->accept();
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

class TestF009 : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase();
    void mojBesideAQinkOfTheSameName();
    void saveAsWithoutSuffixThenSave();
    void chapterNamesTypedInTheSaveDialogCollide();
};

void TestF009::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

// Belongs in tst_commands.
void TestF009::mojBesideAQinkOfTheSameName()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString moj = dir.filePath(QStringLiteral("notes.moj"));
    const QString qink = dir.filePath(QStringLiteral("notes.qink"));
    // An old MrWriter document, and another document of the same name saved as .qink (5 strokes).
    QVERIFY(QFile::copy(QStringLiteral(QINK_TEST_DATA_DIR "/MrWriter.moj"), moj));
    QVERIFY(documentWith(5).saveQInk(qink));
    const QByteArray before = bytesOf(qink);
    Window w;
    QStringList told;
    const auto answering = answerModals({record(told, QMessageBox::Cancel), record(told, QMessageBox::Cancel)});
    QVERIFY(w.window.loadFile(moj));
    const size_t inMoj = w.elements();
    w.draw(100);
    w.window.saveFile(); // Ctrl+S
    w.window.autosave().finishSaves();
    QTest::qWait(100);
    const bool replaced = bytesOf(qink) != before;
    qInfo() << "asked or told:" << told << "title:" << w.window.windowTitle();
    qInfo() << "the .moj had" << inMoj << "elements; notes.qink had 5 and now has" << elementsInFile(qink);
    const auto closing = answerModals({clickButton(QMessageBox::Discard)});
    w.window.close();
    QVERIFY2(!replaced || !told.isEmpty(), "notes.qink, another document, was replaced without a question");
}

void TestF009::saveAsWithoutSuffixThenSave()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    const QString typed = dir.filePath(QStringLiteral("lecture 1.2")); // what the user typed in Save As
    const QString other = dir.filePath(QStringLiteral("lecture 1.qink")); // another document
    QVERIFY(documentWith(7).saveQInk(other));
    const QByteArray before = bytesOf(other);
    Window w;
    w.draw(100);
    QVERIFY(w.window.saveAs(typed));
    w.window.autosave().finishSaves();
    QCOMPARE(elementsInFile(typed), size_t(1));
    w.draw(200);
    QStringList told;
    const auto answering = answerModals({record(told, QMessageBox::Cancel)});
    w.window.saveFile(); // Ctrl+S
    w.window.autosave().finishSaves();
    QTest::qWait(100);
    const bool replaced = bytesOf(other) != before;
    qInfo() << "files:" << QDir(dir.path()).entryList(QDir::Files) << "title:" << w.window.windowTitle() << "told:" << told;
    qInfo() << "the file chosen has" << elementsInFile(typed) << "elements (the window has" << w.elements()
            << "); 'lecture 1.qink' had 7 and now has" << elementsInFile(other);
    const auto closing = answerModals({clickButton(QMessageBox::Discard)});
    w.window.close();
    QVERIFY2(!replaced || !told.isEmpty(), "'lecture 1.qink', another document, was replaced without a question");
    QCOMPARE(elementsInFile(typed), size_t(2)); // Save writes the file that was chosen
}

// The same through the Save dialog itself: two lectures named as chapters, "Math 1.1" and
// "Math 1.2", each named with Save (the dialog), then saved again with Ctrl+S.
void TestF009::chapterNamesTypedInTheSaveDialogCollide()
{
    emptyRecoveryFolder();
    QTemporaryDir dir;
    {
        Window first;
        first.draw(100);
        {
            const auto typing = answerModals({typeFileName(dir.filePath(QStringLiteral("Math 1.1")))});
            QVERIFY(first.window.saveFile()); // untitled: the dialog asks for the name
            first.window.autosave().finishSaves();
        }
        for (int i = 1; i < 5; ++i) {
            first.draw(100 + 40 * i); // the lecture: five strokes in all
        }
        QVERIFY(first.window.saveFile()); // Ctrl+S
        first.window.autosave().finishSaves();
        QVERIFY(!first.widget->editor().isModified());
        QVERIFY(first.window.close());
    }
    qInfo() << "after the first lecture:" << QDir(dir.path()).entryList(QDir::Files);
    QStringList told;
    {
        Window second;
        second.draw(100);
        {
            const auto typing = answerModals({typeFileName(dir.filePath(QStringLiteral("Math 1.2")))});
            QVERIFY(second.window.saveFile());
            second.window.autosave().finishSaves();
        }
        second.draw(200);
        const auto answering = answerModals({record(told, QMessageBox::Cancel)});
        second.window.saveFile(); // Ctrl+S
        second.window.autosave().finishSaves();
        QTest::qWait(100);
        const auto closing = answerModals({clickButton(QMessageBox::Discard)});
        second.window.close();
    }
    bool firstLectureKept = false;
    for (const QString &name : QDir(dir.path()).entryList(QDir::Files)) {
        const size_t elements = elementsInFile(dir.filePath(name));
        qInfo().noquote() << QStringLiteral("file \"%1\": %2 elements").arg(name).arg(elements);
        firstLectureKept = firstLectureKept || elements == 5;
    }
    qInfo() << "asked on the second lecture's Ctrl+S:" << told;
    QVERIFY2(firstLectureKept || !told.isEmpty(), "the five strokes of the first lecture are in no file any more, and nothing was asked");
}

QTEST_MAIN(TestF009)
#include "tst_f009_save_other_file.moc"
