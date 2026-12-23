// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/tabletapplication.h"
#include "app/appsettings.h"
#include "app/ui/mainwindow.h"
#include "core/logging.h"
#include "version.h"
#include <QFileOpenEvent>
#include <QThread>

#include <algorithm>

TabletApplication::TabletApplication(int &argc, char **argv)
    : QApplication(argc, argv)
{
    // No organization name, so that QInk's folders are named after it alone (for example
    // ~/.config/QInk). Settings go through AppSettings.
    QCoreApplication::setApplicationName(QStringLiteral("QInk"));
    // Names the desktop entry (artwork/io.github.majd04_ad.QInk.desktop), which Wayland uses as the
    // app ID to match windows to QInk's name and icon.
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.majd04_ad.QInk"));
    QCoreApplication::setApplicationVersion(QStringLiteral(DISPLAY_VERSION));
    AppSettings::migrateFromMrWriter();
    m_deleteTimer.setSingleShot(true);
    connect(&m_deleteTimer, &QTimer::timeout, this, &TabletApplication::deleteClosed);
}

TabletApplication::~TabletApplication()
{
    m_deleteTimer.stop();
    // Taken out first: a window deleted may still ask for the list.
    const std::vector<MainWindow *> open = std::exchange(m_windows, {});
    const std::vector<QPointer<MainWindow>> closed = std::exchange(m_closed, {});
    qDeleteAll(open);
    qDeleteAll(closed);
}

int TabletApplication::run(const QStringList &files)
{
    auto *window = new MainWindow();
    addWindow(window);
    // Shown first, so that what opening a file asks has a window to belong to.
    window->show();
    MainWindow::openFiles(window, files);
    window->updateGUI();
    if (!m_windows.empty()) {
        MainWindow::offerRecovery(window);
    }
    if (m_windows.empty()) {
        return 0; // closed while it asked something: nothing would end the event loop
    }
    m_running = true;
    const int result = exec();
    m_running = false;
    return result;
}

void TabletApplication::addWindow(MainWindow *window)
{
    if (std::find(m_closed.cbegin(), m_closed.cend(), window) == m_closed.cend()) {
        m_windows.push_back(window);
    }
}

void TabletApplication::windowClosed(MainWindow *window)
{
    std::erase(m_windows, window);
    if (std::find(m_closed.cbegin(), m_closed.cend(), window) == m_closed.cend()) {
        m_closed.emplace_back(window);
    }
    m_deleteTimer.start(0);
    if (m_windows.empty()) {
        QGuiApplication::exit(0); // fix for calling closeEvent twice, see https://bugreports.qt.io/browse/QTBUG-43344
    }
}

std::vector<MainWindow *> TabletApplication::windows() const
{
    return m_windows;
}

void TabletApplication::deleteClosed()
{
    if (!m_running || QThread::currentThread()->loopLevel() > 1) {
        m_deleteTimer.start(DeleteAgainMilliseconds);
        return;
    }
    const std::vector<QPointer<MainWindow>> closed = std::exchange(m_closed, {});
    qDeleteAll(closed);
}

bool TabletApplication::event(QEvent *event)
{
    if (event->type() == QEvent::FileOpen) {
        MainWindow::openFromSystem(static_cast<QFileOpenEvent *>(event)->file());
    }
    if (event->type() == QEvent::Quit && !m_windows.empty()) {
        // The system's own Quit, as in the menu of the Dock: as QInk's, not Qt's, which would close
        // one window after another as each is asked.
        exit();
        if (!m_windows.empty()) {
            event->ignore();
            return true;
        }
    }

    return QApplication::event(event);
}

void TabletApplication::exit()
{
    qCDebug(lcUi) << "Exit requested with" << m_windows.size() << "windows open";

    // All are asked before any closes: with Cancel in one, every window stays as it was. The newest
    // first. A window can go while another asks: the system closes them as it likes.
    std::vector<QPointer<MainWindow>> asked;
    for (MainWindow *window : m_windows) {
        asked.emplace(asked.begin(), window);
    }
    const auto open = [this](const QPointer<MainWindow> &window) {
        return window && std::find(m_windows.cbegin(), m_windows.cend(), window) != m_windows.cend();
    };
    for (const QPointer<MainWindow> &window : asked) {
        if (open(window) && !window->askToQuit()) {
            for (const QPointer<MainWindow> &other : asked) {
                if (open(other)) {
                    other->stayOpen();
                }
            }
            return;
        }
    }
    for (const QPointer<MainWindow> &window : asked) {
        if (open(window)) {
            window->close();
        }
    }
}
