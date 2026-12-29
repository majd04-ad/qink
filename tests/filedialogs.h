// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Answers to the dialogs that ask for a file, and when progress dialogs show.

#ifndef FILEDIALOGS_H
#define FILEDIALOGS_H

#include "app/ui/mainwindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QDialog>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QLineEdit>
#include <QProgressDialog>
#include <QSignalBlocker>
#include <QTest>

#include <functional>
#include <utility>

// Gives an open file dialog a name and accepts it.
inline std::function<void(QWidget *)> chooseFile(const QString &path)
{
    return [path](QWidget *modal) {
        auto *edit = modal->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        QVERIFY2(edit, modal->metaObject()->className());
        // Not key by key: Qt selects the folders on the way in its list as they are typed and loaded,
        // and would take those for the answer, or complete the name by a file that is there.
        for (auto *view : modal->findChildren<QAbstractItemView *>()) {
            if (view->selectionModel()) {
                view->selectionModel()->clear();
            }
        }
        const QSignalBlocker noCompletion(edit);
        edit->setText(path);
        static_cast<QDialog *>(qobject_cast<QFileDialog *>(modal))->accept();
    };
}

// File › Open file, whose dialogs the test answers.
inline void openFile(MainWindow &window)
{
    for (QAction *action : window.actions()) {
        if (action->text() == QStringLiteral("&Open File…")) {
            action->trigger();
            return;
        }
    }
    qFatal("no Open file action");
}

// Gives the Save dialog a name and accepts it.
inline std::function<void(QWidget *)> typeFileName(const QString &path)
{
    return [path](QWidget *modal) {
        auto *edit = modal->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
        QVERIFY2(edit, modal->metaObject()->className());
        QCOMPARE(edit->selectedText(), edit->text()); // the first key replaces all of the name proposed, suffix too
        chooseFile(path)(modal);
    };
}

// When progress dialogs show and hide, from the moment it is made; not the one that says that a
// cancelled reading is stopping.
class ProgressWatch : public QObject
{
public:
    ProgressWatch()
    {
        clock.start();
        qApp->installEventFilter(this);
    }
    ~ProgressWatch() override
    {
        qApp->removeEventFilter(this);
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if ((event->type() == QEvent::Show || event->type() == QEvent::Hide) && qobject_cast<QProgressDialog *>(watched)
            && watched->objectName() != u"stopping") {
            events.append({event->type(), clock.elapsed()});
        }
        return false;
    }
    // How long the dialog showed the first time; -1 if it never did, or never hid.
    qint64 firstShownFor() const
    {
        for (qsizetype i = 0; i + 1 < events.size(); ++i) {
            if (events[i].first == QEvent::Show && events[i + 1].first == QEvent::Hide) {
                return events[i + 1].second - events[i].second;
            }
        }
        return -1;
    }
    QElapsedTimer clock;
    QList<std::pair<QEvent::Type, qint64>> events;
};

#endif // FILEDIALOGS_H
