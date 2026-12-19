// Review evidence for F-043 (added by the verifier, v03): how much memory each closed main window
// keeps. One window stays open; ten more are made, shown and closed as File > New Window and the
// window's close button do. Linux only (reads /proc/self/statm). Qt Test; links QInkApp.
#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"

#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace
{
double residentMb()
{
    QFile statm(QStringLiteral("/proc/self/statm"));
    if (!statm.open(QIODevice::ReadOnly)) {
        return 0;
    }
    return statm.readAll().split(' ').value(1).toDouble() * 4096.0 / (1024.0 * 1024.0);
}
}

class TestClosedWindowMemory : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
    }
    void memoryOfClosedWindows();
};

void TestClosedWindowMemory::memoryOfClosedWindows()
{
    const QString file = qEnvironmentVariable("QINK_FILE"); // a .qink to open in each window, if set
    // One window stays open, as the user's first window does.
    auto *first = new MainWindow();
    first->resize(1200, 900);
    first->show();
    QVERIFY(QTest::qWaitForWindowExposed(first));
    QTest::qWait(300);
    const double before = residentMb();
    double last = before;
    for (int i = 1; i <= 10; ++i) {
        auto *window = new MainWindow(); // File > New Window
        window->resize(1200, 900);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        if (!file.isEmpty()) {
            QVERIFY(window->loadFile(file)); // File > Open in it
        }
        QTest::qWait(700); // pages drawn
        QVERIFY(window->close());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTest::qWait(200);
        const double now = residentMb();
        qInfo("window %d opened and closed: %.0f MB resident (+%.1f)", i, now, now - last);
        last = now;
    }
    qInfo("10 windows opened and closed: %.0f MB more than before (%.1f MB each)", last - before, (last - before) / 10.0);
}

QTEST_MAIN(TestClosedWindowMemory)
#include "tst_closed_window_memory.moc"
