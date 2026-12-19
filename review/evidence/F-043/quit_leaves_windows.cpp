// Review evidence for F-043 (added by the verifier, v03): at quit, too, nothing deletes a main
// window, so the destructors that stop and join its threads never run in the application.
// A program that does what src/main.cpp does: a TabletApplication, `new MainWindow()`, show, the
// event loop; then the last window is closed (MainWindow::closeEvent -> QGuiApplication::exit(0)),
// exec() returns and the application object is destroyed, as when main() returns.
// Expected after a fix: "the window is deleted" and only the main thread left.
//
// Not a Qt Test (it needs its own main()). Links QInkApp. Linux only (counts /proc/self/task).

#include "app/input/tabletapplication.h"
#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"

#include <QDir>
#include <QPointer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

namespace
{
int threads()
{
    return static_cast<int>(QDir(QStringLiteral("/proc/self/task")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
}
}

int main(int argc, char **argv)
{
    QTemporaryDir dir;
    QPointer<MainWindow> window;
    int result = 0;
    {
        TabletApplication a(argc, argv); // src/main.cpp:13
        QStandardPaths::setTestModeEnabled(true);
        QInkDoc::Recovery::setDefaultFolder(dir.filePath(QStringLiteral("recovery")));
        MainWindow *w = new MainWindow(); // src/main.cpp:25
        a.mainWindows.append(w);
        window = w;
        w->show();
        w->updateGUI();
        QTimer::singleShot(500, w, [w] {
            w->close(); // the user closes the last window
        });
        result = a.exec();
        std::fprintf(stderr, "exec() returned %d: %d threads\n", result, threads());
    } // ~TabletApplication, as at the end of main()
    std::fprintf(stderr, "the application object is destroyed: the window is %s, %d threads\n", window ? "still alive" : "deleted", threads());
    return window ? 1 : 0;
}
