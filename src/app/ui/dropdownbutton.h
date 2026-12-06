// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DROPDOWNBUTTON_H
#define DROPDOWNBUTTON_H

#include <QToolButton>

// A toolbar button with a list: a click on its icon does what the icon shows (its default action,
// or its clicked() signal), a click on its arrow opens the list. The arrow lies to the right of the
// icon in a horizontal toolbar and below it in a vertical one, so that the button is as thick as a
// plain button either way: a vertical toolbar is as wide as a horizontal one is high. It shows its
// icon only.
class DropDownButton : public QToolButton
{
    Q_OBJECT

public:
    explicit DropDownButton(QWidget *parent = nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    // Where the arrow and the icon lie, in the button's coordinates.
    QRect arrowRect() const;
    QRect iconRect() const;

protected:
    bool event(QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    enum class Part {
        None,
        Icon,
        Arrow
    };

    bool arrowBelow() const;
    // The size of a toolbar button without a list, and the thickness of the arrow's strip.
    QSize plainSize() const;
    int arrowThickness() const;
    Part partAt(QPoint pos) const;
    void followToolBar();

    Part m_hovered = Part::None;
    bool m_listOpen = false;
    QMetaObject::Connection m_orientationConnection;
};

#endif
