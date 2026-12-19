// Review evidence for F-060 (canvas and drawing): which way of owning the scroll area makes
// Widget's event filter run while the scroll area is being destroyed.
//
// Links QInkApp:  qink_add_test(tst_canvasteardown QInkApp)  and, as for tst_commands,
// target_sources(tst_canvasteardown PRIVATE cursors.qrc). Build with Clang and
// -fsanitize=address,undefined and run with UBSAN_OPTIONS=print_stacktrace=1 on the offscreen
// platform. Both functions pass; the first one prints UBSan reports, the second none.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/model/document.h"

#include <QApplication>
#include <QMainWindow>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTest>

class TestCanvasTeardown : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        PageDrawQueue::setThreaded(false);
    }

    // As the tests' Canvas fixture (tests/tst_commands.cpp:143): the scroll area is a visible
    // top-level window, destroyed as a value. UBSan reports widget.cpp:1495, 1499 and 1552.
    void scrollAreaIsTheWindow()
    {
        QScrollArea area;
        area.resize(800, 600);
        auto *widget = new Widget(&area);
        area.show();
        widget->setDocument(QInkDoc::Document());
        QVERIFY(QTest::qWaitForWindowExposed(&area));
        qInfo("destroying a visible top-level scroll area");
    }

    // As MainWindow (src/app/ui/mainwindow.cpp:150-151): the scroll area is the central widget
    // of a window that is closed and then destroyed. No report.
    void scrollAreaIsTheCentralWidget()
    {
        auto *window = new QMainWindow;
        auto *area = new QScrollArea(window);
        auto *widget = new Widget(area);
        window->setCentralWidget(area);
        window->resize(800, 600);
        window->show();
        widget->setDocument(QInkDoc::Document());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        qInfo("closing the window");
        window->close();
        QCoreApplication::processEvents();
        qInfo("destroying the closed window");
        delete window;
        // and a window destroyed while it is shown, which QInk never does
        auto *shown = new QMainWindow;
        auto *area2 = new QScrollArea(shown);
        auto *widget2 = new Widget(area2);
        shown->setCentralWidget(area2);
        shown->show();
        widget2->setDocument(QInkDoc::Document());
        QVERIFY(QTest::qWaitForWindowExposed(shown));
        qInfo("destroying a window that is still shown");
        delete shown;
    }
};

QTEST_MAIN(TestCanvasTeardown)
#include "tst_canvasteardown.moc"
