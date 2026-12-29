// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// A main window that writes its recovery copies soon after a change, and what it leaves in files
// and in the folder of the copies.

#ifndef SAVINGWINDOW_H
#define SAVINGWINDOW_H

#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/mainwindow.h"
#include "canvasview.h"
#include "core/formats/container.h"
#include "core/formats/recovery.h"
#include "testcanvas.h"

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

// The recovery folder of this run, emptied.
inline QString emptyRecoveryFolder()
{
    const QString folder = QInkDoc::Recovery::defaultFolder();
    QDir(folder).removeRecursively();
    QDir().mkpath(folder);
    return folder;
}

inline QStringList recoveryCopies(const QString &folder)
{
    return QDir(folder).entryList({QStringLiteral("*.qink")}, QDir::Files);
}

inline size_t elementsInCopy(const QString &folder)
{
    const QStringList copies = recoveryCopies(folder);
    QInkDoc::Document copy;
    if (copies.size() != 1 || !copy.loadQInk(QDir(folder).filePath(copies.first()))) {
        return 0;
    }
    return copy.pages.at(0).elements().size();
}

// A main window shown with the pen, writing copies 50 ms after a change (or 500 ms into changes).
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
        QMouseEvent event(type, onWidget(*widget, pos), widget->toGlobal(pos), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    }

    // The elements in the window's copy, once every copy asked for is written.
    size_t elementsInCopy(const QString &folder)
    {
        window.autosave().finish();
        return ::elementsInCopy(folder);
    }

    void draw(qreal y)
    {
        pen(QEvent::MouseButtonPress, QPointF(100, y));
        pen(QEvent::MouseMove, QPointF(150, y + 10));
        pen(QEvent::MouseMove, QPointF(200, y + 20));
        pen(QEvent::MouseButtonRelease, QPointF(200, y + 20));
    }
};

inline QInkDoc::Document documentWith(int strokes)
{
    QInkDoc::Document document;
    for (int i = 0; i < strokes; ++i) {
        document.pages.edit(0).appendElement(strokeAt(20, 20 + 30 * i));
    }
    return document;
}

// A copy left by a window gone, of a document with strokes, for a file (or none).
inline QInkDoc::Recovery::Leftover
leftover(const QString &folder, const QString &docName, const QString &original, int strokes, const QDateTime &written = QDateTime::currentDateTimeUtc())
{
    QString path;
    {
        QInkDoc::Recovery::Copy copy(folder, docName, QDateTime::currentDateTime());
        QInkDoc::Recovery::Info info{docName, original, QInkDoc::Recovery::fingerprint(original), written};
        if (!copy.write(documentWith(strokes), info)) {
            qFatal("cannot write a copy");
        }
        path = copy.path();
    }
    const auto all = QInkDoc::Recovery::leftovers(folder);
    const auto found = std::find_if(all.begin(), all.end(), [&path](const QInkDoc::Recovery::Leftover &one) {
        return one.copyPath == path;
    });
    if (found == all.end()) {
        qFatal("no leftover");
    }
    return *found;
}

// Holds a writer's thread until released, so that work can be queued behind it. A test that fails
// while it holds lets go when it ends, so that the window's thread can stop.
struct Blocker {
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

inline size_t elementsInFile(const QString &fileName)
{
    QInkDoc::Document saved;
    return saved.loadQInk(fileName) ? saved.pages.at(0).elements().size() : 0;
}

inline QByteArray bytesOf(const QString &fileName)
{
    QFile file(fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A path in dir that no folder can be made at, as a file is there.
inline QString notAFolder(const QTemporaryDir &dir)
{
    QFile file(dir.filePath(QStringLiteral("file")));
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("cannot make a file");
    }
    return file.fileName();
}

inline QList<MainWindow *> otherWindows(const QList<QWidget *> &before)
{
    QList<MainWindow *> windows;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto window = qobject_cast<MainWindow *>(widget); window && !before.contains(widget)) {
            windows << window;
        }
    }
    return windows;
}

inline QAction *actionNamed(const MainWindow &window, QStringView text)
{
    for (QAction *action : window.findChildren<QAction *>()) {
        if (action->text() == text) {
            return action;
        }
    }
    return nullptr;
}

#endif // SAVINGWINDOW_H
