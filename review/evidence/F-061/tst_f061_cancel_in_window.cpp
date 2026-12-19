// F-061, what the user sees (added by the verifier, v02f): a real MainWindow opens a .qink whose
// first page element has 60,000 attributes; Cancel of "Opening ..." is clicked once it shows.
// Measured: how long the window goes on reading after Cancel, whether the dialog is still there,
// whether the window takes a key press or can be closed meanwhile.
// Links QInkApp. Add to tests/CMakeLists.txt with:
//   qink_add_test(tst_f061_cancel_in_window QInkApp)
#include "app/canvas/pagedrawqueue.h"
#include "app/ui/backgroundopen.h"
#include "app/ui/mainwindow.h"
#include "core/formats/gzip.h"
#include "core/formats/recovery.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QProgressDialog>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

class TstF061Window : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cancelInARealWindow();
};

void TstF061Window::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

// Counts the key presses that reach the window (a filter of the application is asked before it).
class KeySeen : public QObject
{
public:
    int seen = 0;
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            ++seen;
        }
        return false;
    }
};

void TstF061Window::cancelInARealWindow()
{
    QByteArray attributes;
    for (int i = 0; i < 60000; ++i) {
        attributes += " a" + QByteArray::number(i, 36) + "=\"\"";
    }
    const QByteArray xml = "<?xml version=\"1.0\"?><QInk docversion=\"7\"><page width=\"100\" height=\"100\"" + attributes
        + "/><page width=\"100\" height=\"100\"/></QInk>";
    QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("attributes.qink"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QInkDoc::gzipCompress(xml));
    file.close();

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QElapsedTimer timer;
    qint64 cancelledAt = -1;
    bool dialogSeenBeforeCancel = false;
    bool dialogSeenAfterCancel = true;
    bool closedAfterCancel = true;
    int keysReachingAfterCancel = -1;
    QTimer probe;
    probe.setInterval(20);
    QObject::connect(&probe, &QTimer::timeout, &window, [&] {
        QProgressDialog *dialog = window.findChild<QProgressDialog *>();
        if (cancelledAt < 0) {
            if (dialog && dialog->isVisible()) {
                dialogSeenBeforeCancel = true;
                // As the user does: the dialog's own Cancel button.
                QPushButton *button = dialog->findChild<QPushButton *>();
                QVERIFY(button);
                cancelledAt = timer.elapsed();
                button->click();
            }
            return;
        }
        if (timer.elapsed() - cancelledAt > 500 && keysReachingAfterCancel < 0) {
            // Half a second after Cancel.
            dialogSeenAfterCancel = dialog && dialog->isVisible();
            KeySeen seen;
            window.installEventFilter(&seen);
            QKeyEvent press(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
            QApplication::sendEvent(&window, &press);
            window.removeEventFilter(&seen);
            keysReachingAfterCancel = seen.seen;
            closedAfterCancel = window.close();
        }
    });
    timer.start();
    probe.start();
    const bool opened = window.loadFile(path);
    const qint64 returnedAt = timer.elapsed();
    probe.stop();

    qInfo("dialog shown before Cancel: %d; Cancel clicked after %lld ms; loadFile came back after %lld ms (%s)", dialogSeenBeforeCancel,
          static_cast<long long>(cancelledAt), static_cast<long long>(returnedAt), opened ? "opened" : "not opened");
    qInfo("half a second after Cancel: dialog visible %d, key presses reaching the window %d of 1, window.close() gave %d", dialogSeenAfterCancel,
          keysReachingAfterCancel, closedAfterCancel);
    QVERIFY(dialogSeenBeforeCancel);
    QVERIFY(!opened);
    // Fails: the reading goes on for seconds after Cancel (minutes for a larger file).
    QVERIFY2(returnedAt - cancelledAt < 1000, qPrintable(QStringLiteral("the window went on reading for %1 ms after Cancel").arg(returnedAt - cancelledAt)));
}

QTEST_MAIN(TstF061Window)
#include "tst_f061_cancel_in_window.moc"
