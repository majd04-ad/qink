// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RULERLAYER_H
#define RULERLAYER_H

#include <QWidget>

class Widget;

// The ruler over the view. The pages lie on a desk, and the ruler lies on both: whole even where it
// reaches past a page's edge onto the grey around it. A see-through widget over the canvas in the
// scroll area's viewport, as large as the ruler and no larger, so that it takes part only in the
// repaints that meet the ruler. The pen, the mouse and fingers go through it to what lies under it.
class RulerLayer : public QWidget
{
public:
    explicit RulerLayer(Widget *canvas);

    // Places the layer over the ruler where it lies now, or hides it while the ruler is put away:
    // after the ruler moved or turned, the pages zoomed or scrolled, or the colours changed.
    void place();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Widget *m_canvas;
};

#endif // RULERLAYER_H
