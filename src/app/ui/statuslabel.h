// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef STATUSLABEL_H
#define STATUSLABEL_H

#include <QLabel>
#include <QStringList>

// A part of the status bar. In a narrow window it gives way, its text cut short with "…". It can
// keep the widest it has been, or be as wide as the longest of some words, so that the parts left
// of it do not move as its text changes.
class StatusLabel : public QLabel
{
    Q_OBJECT

public:
    enum class Width {
        AsText, // as wide as its text
        Widest, // as wide as its widest text so far
    };
    explicit StatusLabel(Width width = Width::AsText, QWidget *parent = nullptr);

    // At least as wide as the longest of these.
    void reserveFor(const QStringList &texts);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Width m_width;
    QStringList m_reserved;
    mutable int m_widest = 0;
};

#endif // STATUSLABEL_H
