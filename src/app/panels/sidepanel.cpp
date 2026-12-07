// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/sidepanel.h"

#include <QScrollArea>
#include <QTabWidget>

SidePanel::SidePanel(QWidget *parent)
    : QDockWidget(tr("Side Panel"), parent)
    , m_tabs(new QTabWidget(this))
{
    setObjectName(QStringLiteral("sidePanel")); // for the window's state
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    // Never floating: a window of its own, which Wayland places where it likes, would put drags
    // and menus elsewhere than the pen.
    setFeatures(DockWidgetClosable | DockWidgetMovable);
    m_tabs->setDocumentMode(true);
    setWidget(m_tabs);
    hide();
}

QScrollArea *SidePanel::addTab(QWidget *list, const QString &title)
{
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidget(list);
    m_tabs->addTab(area, title);
    return area;
}

QTabWidget *SidePanel::tabs() const
{
    return m_tabs;
}
