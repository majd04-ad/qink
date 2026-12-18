// F-006 (window half): what a window does with a page of a size no paper has.
//
//  - tall page: a 180-byte .qink, or a 1 KB PDF, whose one page is 595 x 60000 points. The canvas
//    draws whole pages into buffers at the zoom that fits the width, so the window takes more
//    than 1 GB for it (5.4 GB at 300000 points: the memory grows with the height).
//  - dotted page: a 200-byte .qink whose one page is 60000 x 60000 points of dotted paper, dots
//    1 point apart. PageBackground lists every dot of the page before drawing: 3.6e9 points of 16
//    bytes. The process ends in std::bad_alloc (abort) or is killed for memory. This row ENDS THE
//    TEST PROGRAM and is skipped unless F006_RUN_DOTTED=1 is set; run it only with a memory cap,
//    as the README shows.
//
// Qt6::Test case for tests/tst_commands.cpp (links QInkApp and qink_pdffixtures). Fails at 263abef.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"
#include "pdffixtures.h"

#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

namespace
{
// The most memory this process has held since the last call, in MiB (Linux: VmHWM of
// /proc/self/status, started again by writing 5 to /proc/self/clear_refs); -1 elsewhere.
qint64 peakMemoryMiB()
{
    qint64 peak = -1;
    QFile status(QStringLiteral("/proc/self/status"));
    if (status.open(QIODevice::ReadOnly)) {
        for (const QByteArray &line : status.readAll().split('\n')) {
            if (line.startsWith("VmHWM:")) {
                peak = line.mid(6).trimmed().split(' ').first().toLongLong() / 1024;
            }
        }
    }
    QFile reset(QStringLiteral("/proc/self/clear_refs"));
    if (reset.open(QIODevice::WriteOnly)) {
        reset.write("5");
    }
    return peak;
}

QByteArray qink(const QByteArray &page)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><QInk version=\"0.9.0\" docversion=\"5\">" + page + "</QInk>";
}
}

class TestF006App : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void aSmallFileNeedsLittleMemory_data();
    void aSmallFileNeedsLittleMemory();
};

void TestF006App::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    PageDrawQueue::setThreaded(false);
}

void TestF006App::aSmallFileNeedsLittleMemory_data()
{
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<QByteArray>("content");
    QTest::newRow("tall page in a .qink")
        << QStringLiteral("qink") << qink(R"(<page width="595" height="60000"><background type="solid" color="#ffffffff" style="plain"/><layer/></page>)");
    PdfFixtures::Spec tall;
    tall.size = QSizeF(595, 60000);
    QTest::newRow("tall page in a PDF") << QStringLiteral("pdf") << PdfFixtures::pages({tall});
    if (qEnvironmentVariableIntValue("F006_RUN_DOTTED") == 1) {
        QTest::newRow("dotted page in a .qink")
            << QStringLiteral("qink") << qink(R"(<page width="60000" height="60000"><background type="solid" color="#ffffffff" style="dotted" config="r1=1"/><layer/></page>)");
    }
}

void TestF006App::aSmallFileNeedsLittleMemory()
{
    QFETCH(QString, suffix);
    QFETCH(QByteArray, content);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("small.") + suffix);
    {
        QFile file(name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }
    if (peakMemoryMiB() < 0) {
        QSKIP("needs /proc/self/status");
    }
    const qint64 before = peakMemoryMiB(); // what the process holds now
    MainWindow window;
    window.resize(1200, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const bool opened = window.loadFile(name);
    auto *canvas = window.findChild<Widget *>();
    QVERIFY(canvas);
    QTest::qWait(500);
    window.grab();
    const qint64 after = peakMemoryMiB();
    qInfo() << "file of" << content.size() << "bytes; opened:" << opened << "zoom:" << canvas->zoom() << "canvas:" << canvas->size();
    qInfo() << "peak memory before:" << before << "MiB, after:" << after << "MiB";
    QVERIFY2(after - before < 512, "a file of a few hundred bytes made the window take more than 512 MiB");
}

QTEST_MAIN(TestF006App)
#include "tst_f006_page_size_app.moc"
