// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// QInk from its start to its end, as main() runs it. Not a Qt Test, which ends inside its main():
// what goes wrong as the program ends shows only in its exit status, which ctest checks.
//   tst_quit drawing    closes the only window while its pages are being drawn
//   tst_quit windows    closes a second window, also under a dialog of its own, and goes on
//   tst_quit files      is given several files, one of which there is not
//   tst_quit asking     quits with changes in two windows: all are asked before any closes

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "app/input/tabletapplication.h"
#include "app/ui/mainwindow.h"
#include "core/formats/recovery.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QAbstractButton>
#include <QAction>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QPointer>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

namespace
{

constexpr size_t Pages = 4;

void check(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::_Exit(1); // at once: the threads still run
    }
}

// Enough on each page that they are still being drawn when the window closes.
QInkDoc::Document denseDocument()
{
    QInkDoc::Document document;
    document.pages.clear();
    QRandomGenerator random(1234);
    for (int p = 0; p < int(Pages); ++p) {
        QInkDoc::Page page;
        for (int s = 0; s < 1500; ++s) {
            QInkDoc::Stroke stroke;
            stroke.penWidth = 1.5;
            stroke.color = Qt::black;
            QPointF at(random.bounded(page.width()), random.bounded(page.height()));
            for (int i = 0; i < 40; ++i) {
                at += QPointF(random.bounded(6.0) - 3.0, random.bounded(6.0) - 3.0);
                stroke.points.append(at);
                stroke.pressures.append(0.3 + random.bounded(0.7));
            }
            page.appendElement(stroke.clone());
        }
        document.pages.push_back(std::move(page));
    }
    return document;
}

// Runs step as soon as ready is true; the test fails if it never is.
void when(const char *what, std::function<bool()> ready, std::function<void()> step)
{
    auto *timer = new QTimer(qApp);
    QElapsedTimer waited;
    waited.start();
    QObject::connect(timer, &QTimer::timeout, qApp, [=]() {
        if (ready()) {
            timer->stop();
            timer->deleteLater();
            step();
        } else {
            check(waited.elapsed() < 20000, what);
        }
    });
    timer->start(5);
}

// A second window, once open.
QPointer<MainWindow> secondWindow(TabletApplication &app)
{
    for (QAction *action : app.windows().front()->findChildren<QAction *>()) {
        if (action->text() == QStringLiteral("New &Window")) {
            action->trigger();
        }
    }
    check(app.windows().size() == 2, "a second window opens");
    return app.windows().back();
}

void closeWindows(TabletApplication &app)
{
    const QPointer<MainWindow> second = secondWindow(app);
    second->close();
    check(app.windows().size() == 1, "a closed window is no longer one of the application's");
    when(
        "a closed window is deleted while QInk runs on",
        [second]() {
            return second.isNull();
        },
        [&app]() {
            // The system can close a window under its own dialog, whose function then goes on.
            const QPointer<MainWindow> asking = secondWindow(app);
            QTimer::singleShot(0, qApp, [asking]() {
                asking->close();
            });
            QTimer::singleShot(700, qApp, []() {
                if (QWidget *box = QApplication::activeModalWidget()) {
                    box->close();
                }
            });
            {
                QMessageBox box(asking);
                box.setText(QStringLiteral("?"));
                QElapsedTimer open;
                open.start();
                while (open.elapsed() < 600) {
                    box.exec(); // again if closing the window ended it: the loop is what counts
                }
                check(!asking.isNull(), "a window is kept while a dialog's event loop runs");
            }
            when(
                "a window closed under its dialog is deleted after it",
                [asking]() {
                    return asking.isNull();
                },
                [&app]() {
                    app.windows().front()->close();
                });
        });
}

// Answers the message boxes that show next, in this order.
void answer(QList<QMessageBox::StandardButton> buttons)
{
    auto *timer = new QTimer(qApp);
    const QPointer<QWidget> none;
    auto last = std::make_shared<QPointer<QWidget>>(none);
    auto left = std::make_shared<QList<QMessageBox::StandardButton>>(std::move(buttons));
    QObject::connect(timer, &QTimer::timeout, qApp, [timer, last, left]() {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || box == *last) {
            return;
        }
        *last = box;
        const QMessageBox::StandardButton button = left->takeFirst();
        if (left->isEmpty()) {
            timer->stop();
            timer->deleteLater();
        }
        box->button(button)->click();
    });
    timer->start(5);
}

void quitAsking(TabletApplication &app)
{
    secondWindow(app);
    for (MainWindow *window : app.windows()) {
        window->findChild<Widget *>()->pageAddEnd();
    }
    const auto unchanged = [&app](const char *what) {
        check(app.windows().size() == 2, what);
        for (MainWindow *window : app.windows()) {
            check(window->isVisible() && window->findChild<Widget *>()->editor().isModified(), what);
        }
    };
    answer({QMessageBox::Discard, QMessageBox::Cancel});
    app.exit();
    unchanged("with Cancel in the last window asked, every window stays");
    // The system's own Quit, as macOS sends it.
    answer({QMessageBox::Discard, QMessageBox::Cancel});
    QEvent quit(QEvent::Quit);
    QCoreApplication::sendEvent(&app, &quit);
    check(!quit.isAccepted(), "the system is told that QInk does not quit");
    unchanged("so they do when the system asks QInk to quit");
    // An answer given before is not kept.
    answer({QMessageBox::Cancel});
    app.windows().back()->close();
    unchanged("a window asked before asks again");
    answer({QMessageBox::Discard, QMessageBox::Discard});
    app.exit();
    check(app.windows().empty(), "all close once each may");
}

}

int main(int argc, char *argv[])
{
    // Before the application reads its settings: never the user's.
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir dir;
    QInkDoc::Recovery::setDefaultFolder(dir.filePath(QStringLiteral("recovery")));
    const QByteArray mode = argc > 1 ? QByteArray(argv[1]) : QByteArray();

    TabletApplication app(argc, argv);
    QStringList files;
    if (mode == "drawing") {
        files << dir.filePath(QStringLiteral("dense.qink"));
        check(denseDocument().saveQInk(files.first()), "the document can be written");
        const auto canvas = [&app]() {
            return app.windows().front()->findChild<Widget *>();
        };
        when(
            "the document opens",
            [canvas]() {
                // Its own pages, not the blank one shown while it is read.
                return canvas()->editor().document().pages.size() == Pages;
            },
            [&app, canvas]() {
                when(
                    "pages are drawn on worker threads",
                    [canvas]() {
                        // Drawn already between two looks, on a fast machine: drawn once more.
                        if (canvas()->drawQueue().unfinished() == 0) {
                            canvas()->updateAllPageBuffers(true);
                        }
                        // Looked at without a pause: a page drawn in less time than there is between
                        // two looks would never be seen being drawn.
                        QElapsedTimer looking;
                        looking.start();
                        while (canvas()->drawQueue().running() == 0 && looking.elapsed() < 50) {
                            QThread::yieldCurrentThread();
                        }
                        return canvas()->drawQueue().running() > 0;
                    },
                    [&app]() {
                        app.windows().front()->close();
                        check(app.windows().empty(), "the window closes");
                    });
            });
    } else if (mode == "files") {
        for (const char *name : {"one.qink", "two.qink"}) {
            files << dir.filePath(QString::fromLatin1(name));
            check(QInkDoc::Document().saveQInk(files.last()), "the document can be written");
        }
        files.insert(1, dir.filePath(QStringLiteral("missing.qink")));
        when(
            "the missing file is told",
            []() {
                const auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                return box && box->text().contains(QStringLiteral("missing.qink"));
            },
            [&app]() {
                QApplication::activeModalWidget()->close();
                when(
                    "each other file has a window",
                    [&app]() {
                        const std::vector<MainWindow *> windows = app.windows();
                        return windows.size() == 2 && windows[0]->windowTitle().contains(QStringLiteral("one"))
                            && windows[1]->windowTitle().contains(QStringLiteral("two"));
                    },
                    [&app]() {
                        app.exit();
                        check(app.windows().empty(), "the windows close");
                    });
            });
    } else if (mode == "asking") {
        QTimer::singleShot(0, &app, [&app]() {
            quitAsking(app);
        });
    } else {
        check(mode == "windows", "a mode is given");
        QTimer::singleShot(0, &app, [&app]() {
            closeWindows(app);
        });
    }
    return app.run(files);
}
