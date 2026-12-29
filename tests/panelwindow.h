// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// A main window with its side panel open, and a drawing to save in it.

#ifndef PANELWINDOW_H
#define PANELWINDOW_H

#include "app/canvas/widget.h"
#include "app/panels/pagelist.h"
#include "app/panels/sidepanel.h"
#include "app/ui/mainwindow.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"

#include <QTest>

// A main window shown with its side panel open on a document of pages of the given heights.
struct PanelWindow {
    MainWindow window;
    Widget *canvas;
    SidePanel *panel;
    PageList *list;

    explicit PanelWindow(const QList<qreal> &heights)
        : canvas(window.findChild<Widget *>())
        , panel(window.findChild<SidePanel *>())
        , list(window.findChild<PageList *>())
    {
        QInkDoc::Document document;
        document.pages.clear();
        for (qreal height : heights) {
            QInkDoc::Page page;
            page.setHeight(height);
            document.pages.push_back(page);
        }
        canvas->setDocument(document);
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        panel->show();
        QTRY_VERIFY(list->isVisible());
    }

    // The list's part in sight, in the list.
    QRect sight() const
    {
        return list->visibleRegion().boundingRect();
    }
};

// A selection of one stroke of the given colour, 50 by 40.
inline QInkDoc::Selection savedStroke(QColor color)
{
    QInkDoc::Stroke stroke;
    stroke.points = QPolygonF({QPointF(0, 0), QPointF(50, 40)});
    stroke.pressures = {1.0, 1.0};
    stroke.penWidth = 2;
    stroke.color = color;
    QInkDoc::Selection selection;
    selection.appendElement(stroke.clone());
    selection.finalize();
    return selection;
}

#endif // PANELWINDOW_H
