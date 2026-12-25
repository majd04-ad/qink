// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/rulerlayer.h"
#include "app/canvas/widget.h"

#include <QPaintEvent>
#include <QPainter>

RulerLayer::RulerLayer(Widget *canvas)
    : QWidget(canvas->scrollArea()->viewport())
    , m_canvas(canvas)
{
    setAttribute(Qt::WA_TransparentForMouseEvents); // tablet, mouse, touch and drops alike
    hide();
}

void RulerLayer::place()
{
    if (!m_canvas->rulerShown()) {
        hide();
        return;
    }
    // The canvas and the layer are both in the viewport.
    setGeometry(m_canvas->rulerRect().translated(m_canvas->canvasRect().topLeft()));
    raise();
    show();
    update();
}

void RulerLayer::paintEvent(QPaintEvent *event)
{
    // The ruler paints in canvas coordinates.
    const QPoint canvasOrigin = m_canvas->canvasRect().topLeft() - pos();
    QPainter painter(this);
    painter.translate(canvasOrigin);
    m_canvas->ruler().paint(painter, m_canvas->palette(), QRectF(event->rect().translated(-canvasOrigin)));
}
