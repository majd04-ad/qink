// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/dragpicture.h"

#include <QPainter>

#include <cmath>

DragPicture::DragPicture(QWidget *window)
    : QWidget(window)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    hide();
}

void DragPicture::showAt(const QPixmap &picture, QPoint windowPos)
{
    m_picture = picture;
    const QSizeF size = picture.deviceIndependentSize();
    resize(qCeil(size.width()), qCeil(size.height()));
    moveTo(windowPos);
    show();
    raise();
    update();
}

void DragPicture::moveTo(QPoint windowPos)
{
    move(windowPos - rect().center());
}

void DragPicture::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setOpacity(0.7);
    painter.drawPixmap(QPointF(), m_picture);
}
