// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/dropdownbutton.h"

#include <QHoverEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QToolBar>

DropDownButton::DropDownButton(QWidget *parent)
    : QToolButton(parent)
{
    setPopupMode(QToolButton::MenuButtonPopup);
    setToolButtonStyle(Qt::ToolButtonIconOnly);
    setAttribute(Qt::WA_Hover); // to light up the part under the pointer
    followToolBar();
}

bool DropDownButton::arrowBelow() const
{
    const auto bar = qobject_cast<const QToolBar *>(parentWidget());
    return bar && bar->orientation() == Qt::Vertical;
}

QSize DropDownButton::plainSize() const
{
    // As QToolButton::sizeHint() measures a button that shows its icon only and has no list.
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.features &= ~(QStyleOptionToolButton::MenuButtonPopup | QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::PopupDelay);
    option.rect.setSize(option.iconSize);
    return style()->sizeFromContents(QStyle::CT_ToolButton, &option, option.iconSize, this);
}

int DropDownButton::arrowThickness() const
{
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.rect.setSize(option.iconSize);
    return style()->pixelMetric(QStyle::PM_MenuButtonIndicator, &option, this);
}

QSize DropDownButton::sizeHint() const
{
    const QSize plain = plainSize();
    const int arrow = arrowThickness();
    return arrowBelow() ? QSize(plain.width(), plain.height() + arrow) : QSize(plain.width() + arrow, plain.height());
}

QSize DropDownButton::minimumSizeHint() const
{
    return sizeHint();
}

QRect DropDownButton::arrowRect() const
{
    const int arrow = arrowThickness();
    return arrowBelow() ? QRect(0, height() - arrow, width(), arrow) : QRect(width() - arrow, 0, arrow, height());
}

QRect DropDownButton::iconRect() const
{
    const int arrow = arrowThickness();
    return arrowBelow() ? QRect(0, 0, width(), height() - arrow) : QRect(0, 0, width() - arrow, height());
}

DropDownButton::Part DropDownButton::partAt(QPoint pos) const
{
    if (arrowRect().contains(pos)) {
        return Part::Arrow;
    }
    return iconRect().contains(pos) ? Part::Icon : Part::None;
}

void DropDownButton::followToolBar()
{
    disconnect(m_orientationConnection);
    if (auto bar = qobject_cast<QToolBar *>(parentWidget())) {
        m_orientationConnection = connect(bar, &QToolBar::orientationChanged, this, [this] {
            updateGeometry();
            update();
        });
    }
    updateGeometry();
}

bool DropDownButton::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::HoverEnter:
    case QEvent::HoverMove:
        if (const Part part = partAt(static_cast<QHoverEvent *>(event)->position().toPoint()); part != m_hovered) {
            m_hovered = part;
            update();
        }
        break;
    case QEvent::HoverLeave:
        m_hovered = Part::None;
        update();
        break;
    default:
        break;
    }
    return QToolButton::event(event);
}

void DropDownButton::changeEvent(QEvent *event)
{
    QToolButton::changeEvent(event);
    if (event->type() == QEvent::ParentChange) {
        followToolBar();
    }
}

void DropDownButton::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && partAt(event->position().toPoint()) == Part::Arrow) {
        // The list stays open until a choice is made or it is closed; the button may be gone then.
        QPointer<DropDownButton> self(this);
        m_listOpen = true;
        update();
        showMenu();
        if (self) {
            // The list took the pointer, so no hover event says where it is now: unlit until the
            // pointer moves over the button again.
            m_listOpen = false;
            m_hovered = Part::None;
            update();
        }
        return;
    }
    // Not QToolButton's own, which looks for the arrow on the right whatever the orientation.
    QAbstractButton::mousePressEvent(event);
}

void DropDownButton::paintEvent(QPaintEvent *)
{
    QStylePainter painter(this);
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.features &= ~(QStyleOptionToolButton::MenuButtonPopup | QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::PopupDelay);
    option.subControls = QStyle::SC_ToolButton;
    option.activeSubControls = QStyle::SC_None; // not QToolButton's own idea of the part under the pointer
    option.state &= ~(QStyle::State_MouseOver | QStyle::State_Sunken | QStyle::State_Raised);

    // Each part is drawn as a button of its own: lit up while the pointer is on it, pressed while
    // it is down. Only the icon shows whether the button is checked.
    QStyleOptionToolButton icon = option;
    icon.rect = iconRect();
    if (m_hovered == Part::Icon) {
        icon.state |= QStyle::State_MouseOver;
    }
    if (isDown()) {
        icon.state |= QStyle::State_Sunken;
        icon.activeSubControls = QStyle::SC_ToolButton;
    } else if (!isChecked()) {
        icon.state |= QStyle::State_Raised;
    }
    painter.drawComplexControl(QStyle::CC_ToolButton, icon);

    QStyleOptionToolButton arrow = option;
    arrow.rect = arrowRect();
    arrow.icon = QIcon();
    arrow.text.clear();
    arrow.state &= ~QStyle::State_On;
    if (m_hovered == Part::Arrow) {
        arrow.state |= QStyle::State_MouseOver;
    }
    if (m_listOpen) {
        arrow.state |= QStyle::State_Sunken;
        arrow.activeSubControls = QStyle::SC_ToolButton;
    } else {
        arrow.state |= QStyle::State_Raised;
    }
    // Without the widget: styles such as Breeze keep one hover animation per widget, which the
    // icon's state drives as on every other toolbar button; the arrow's would light the icon too.
    style()->drawComplexControl(QStyle::CC_ToolButton, &arrow, &painter, nullptr);
    style()->drawPrimitive(QStyle::PE_IndicatorArrowDown, &arrow, &painter, nullptr);
}
