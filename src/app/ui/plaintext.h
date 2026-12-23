// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PLAINTEXT_H
#define PLAINTEXT_H

#include <QMessageBox>

// What QInk's dialogs say holds names of files and documents, which may look like HTML: Qt would
// show <b> as bold and load <img>. In these it is shown as it is.

class MessageBox : public QMessageBox
{
    Q_OBJECT
public:
    MessageBox(Icon icon, const QString &title, const QString &text, StandardButtons buttons, QWidget *parent);

    static StandardButton
    warning(QWidget *parent, const QString &title, const QString &text, StandardButtons buttons = Ok, StandardButton defaultButton = NoButton);
    static StandardButton information(QWidget *parent, const QString &title, const QString &text);
};

// The labels a dialog of Qt's made for itself, as a progress dialog does.
void showPlainText(QDialog &dialog);

#endif // PLAINTEXT_H
