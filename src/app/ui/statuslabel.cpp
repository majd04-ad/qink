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
    // Measured as QLabel measures its text: by its box, which in some fonts is a pixel or two off
    // how far the text advances, by another amount for each word.
    const auto widthOf = [this](const QString &word) {
        return fontMetrics().boundingRect(QRect(0, 0, QWIDGETSIZE_MAX, QWIDGETSIZE_MAX), static_cast<int>(alignment()), word).width();
    };
    const int frame = size.width() - widthOf(text());
    for (const QString &reserved : m_reserved) {
        size.setWidth(std::max(size.width(), widthOf(reserved) + frame));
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
