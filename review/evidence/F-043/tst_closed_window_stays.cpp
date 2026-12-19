// Review evidence (area 3, Threads): a main window that is closed is never deleted. Its document,
// its page pictures and the threads of its PDF queues stay until QInk quits.
//
// Qt Test; links QInkApp:  qink_add_test(tst_closed_window_stays QInkApp)

#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"

#include <QDir>
#include <QPointer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace
{
int threadsOfThisProcess()
{
    return static_cast<int>(QDir(QStringLiteral("/proc/self/task")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
}
}

class TestClosedWindowStays : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
    }
    void closedWindowIsDeleted();
};

void TestClosedWindowStays::closedWindowIsDeleted()
{
    if (!QDir(QStringLiteral("/proc/self/task")).exists()) {
        QSKIP("counts threads through /proc");
    }
    const int threadsBefore = threadsOfThisProcess();
    QList<QPointer<MainWindow>> windows;
    for (int i = 0; i < 5; ++i) {
        windows.append(new MainWindow()); // as MainWindow::newWindow() and cloneWindow() do
        windows.last()->show();
        QVERIFY(QTest::qWaitForWindowExposed(windows.last()));
    }
    QTest::qWait(200);
    const int threadsOpen = threadsOfThisProcess();
    for (const QPointer<MainWindow> &window : windows) {
        QVERIFY(window->close()); // nothing unsaved: closes without a question
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QTest::qWait(500);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const int threadsClosed = threadsOfThisProcess();
    qInfo("threads: %d before, %d with 5 windows open, %d after closing them", threadsBefore, threadsOpen, threadsClosed);
    int alive = 0;
    for (const QPointer<MainWindow> &window : windows) {
        alive += window ? 1 : 0;
    }
    QCOMPARE(alive, 0); // every closed window is still there
    QCOMPARE(threadsClosed, threadsBefore);
}

QTEST_MAIN(TestClosedWindowStays)
#include "tst_closed_window_stays.moc"
