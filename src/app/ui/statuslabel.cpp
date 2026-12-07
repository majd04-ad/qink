// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ui/statuslabel.h"

#include <QPainter>
#include <QStyle>

#include <algorithm>

StatusLabel::StatusLabel(Width width, QWidget *parent)
    : QLabel(parent)
    , m_width(width)
{
}

void StatusLabel::reserveFor(const QStringList &texts)
{
    m_reserved = texts;
    updateGeometry();
}

QSize StatusLabel::sizeHint() const
{
    QSize size = QLabel::sizeHint();
    if (m_width == Width::Widest) {
        m_widest = std::max(m_widest, size.width());
    }
    // In the font it has now: the status bar's, once it is in it.
    const int frame = size.width() - fontMetrics().horizontalAdvance(text());
    for (const QString &reserved : m_reserved) {
        size.setWidth(std::max(size.width(), fontMetrics().horizontalAdvance(reserved) + frame));
    }
    size.setWidth(std::max(size.width(), m_widest));
    return size;
}

QSize StatusLabel::minimumSizeHint() const
{
    // Room for "…" and a letter or two.
    QSize size = QLabel::minimumSizeHint();
    size.setWidth(std::min(size.width(), fontMetrics().horizontalAdvance(QStringLiteral("M…"))));
    return size;
}

void StatusLabel::paintEvent(QPaintEvent *event)
{
    const QRect room = contentsRect().adjusted(margin(), margin(), -margin(), -margin());
    if (fontMetrics().horizontalAdvance(text()) <= room.width()) {
        QLabel::paintEvent(event);
        return;
    }
    QPainter painter(this);
    const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, room.width());
    style()->drawItemText(&painter, room, QStyle::visualAlignment(layoutDirection(), alignment()), palette(), isEnabled(), shown, foregroundRole());
}
