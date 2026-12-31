// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MENUBUTTON_H
#define MENUBUTTON_H

#include <QToolBar>

class QMainWindow;
class QMenuBar;

// The button that opens the window's menus while its menu bar is not in the window (ADR 0060): the
// desktop shows it elsewhere, as Plasma's Global Menu does, or it is hidden, as in full screen. It
// is a toolbar of its own, which takes the room left in its row and has the button at the far end,
// and which cannot be moved: so it stays in sight however narrow the window is.
class MenuButton : public QToolBar
{
    Q_OBJECT

public:
    // Opens the menus the window's menu bar has now.
    explicit MenuButton(QMainWindow &window);

    // Puts it at the end of the window's top row, whatever layout the window was given: a layout
    // kept by a QInk without the button leaves it in the last row. It is hidden then, until
    // setAllowed says again whether it may show.
    void goToTopRow();

    // Whether the button may show: it goes away with the other toolbars.
    void setAllowed(bool allowed);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool menuBarInWindow() const;
    void updateShown();

    QMainWindow &m_window;
    QMenuBar *m_menuBar; // the window's, which may not be asked for it while it goes
    bool m_allowed = true;
};

#endif // MENUBUTTON_H
