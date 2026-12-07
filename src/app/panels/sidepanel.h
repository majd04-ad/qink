// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SIDEPANEL_H
#define SIDEPANEL_H

#include <QDockWidget>

class QScrollArea;
class QTabWidget;

// The dock beside the pages: its tabs (Pages, Saved) each show a list in a scroll area. Hidden until
// opened; where it is and whether it is open are kept with the window's state.
class SidePanel : public QDockWidget
{
    Q_OBJECT
public:
    explicit SidePanel(QWidget *parent = nullptr);

    // Adds a tab showing list in a scroll area of its own, which only scrolls up and down.
    QScrollArea *addTab(QWidget *list, const QString &title);
    QTabWidget *tabs() const;

private:
    QTabWidget *m_tabs;
};

#endif // SIDEPANEL_H
