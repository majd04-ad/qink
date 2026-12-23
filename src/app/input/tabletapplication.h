// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TABLETAPPLICATION_H
#define TABLETAPPLICATION_H

#include <QApplication>

#include <QPointer>
#include <QStringList>
#include <QTimer>

#include <vector>

class MainWindow;

class TabletApplication : public QApplication
{
public:
    TabletApplication(int &argc, char **argv);
    // Deletes the windows left: the threads drawing their pages end while there still is an
    // application.
    ~TabletApplication() override;

    // Shows the first window, with the files given, each further one in a window of its own, offers the copies of unsaved work, and
    // runs until the last window closed. The program's exit status.
    int run(const QStringList &files);

    // A main window made with new, or let go of by its unique_ptr: kept until it closes, then
    // deleted. Added closed already, as the system can close all windows while one opens its file,
    // it is deleted likewise.
    void addWindow(MainWindow *window);
    // Called by a window that closes. Deleted later: not while an event loop runs inside the main
    // one, as one of a dialog's does, for the function waiting there may be the window's own.
    void windowClosed(MainWindow *window);
    // The windows open, in the order they were added.
    std::vector<MainWindow *> windows() const;

public slots:
    void exit();

protected:
    bool event(QEvent *event) override;

private:
    void deleteClosed();

    // How long until closed windows are looked at again while a dialog runs an event loop.
    static constexpr int DeleteAgainMilliseconds = 250;
    std::vector<MainWindow *> m_windows; // open
    std::vector<QPointer<MainWindow>> m_closed; // to be deleted
    QTimer m_deleteTimer;
    bool m_running = false; // the main event loop runs
};

#endif // TABLETAPPLICATION_H
