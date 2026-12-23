// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/plaintext.h"

#include <QLabel>

MessageBox::MessageBox(Icon icon, const QString &title, const QString &text, StandardButtons buttons, QWidget *parent)
    : QMessageBox(icon, title, QString(), buttons, parent)
{
    setTextFormat(Qt::PlainText);
    setText(text);
}

QMessageBox::StandardButton
MessageBox::warning(QWidget *parent, const QString &title, const QString &text, StandardButtons buttons, StandardButton defaultButton)
{
    MessageBox box(Warning, title, text, buttons, parent);
    box.setDefaultButton(defaultButton);
    return static_cast<StandardButton>(box.exec());
}

QMessageBox::StandardButton MessageBox::information(QWidget *parent, const QString &title, const QString &text)
{
    MessageBox box(Information, title, text, Ok, parent);
    return static_cast<StandardButton>(box.exec());
}

void showPlainText(QDialog &dialog)
{
    for (QLabel *label : dialog.findChildren<QLabel *>()) {
        label->setTextFormat(Qt::PlainText);
    }
}
