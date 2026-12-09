// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/passwordprompt.h"

#include <QCoreApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QPointer>

QInkDoc::Pdf::PasswordPrompt askPdfPassword(QWidget *parent)
{
    return [window = QPointer<QWidget>(parent)](const QString &pdfName, bool retry) -> std::optional<QByteArray> {
        const QString question = retry ? QCoreApplication::translate("PasswordPrompt", "Wrong password, try again. The password of %1:")
                                       : QCoreApplication::translate("PasswordPrompt", "%1 is protected by a password. Its password:");
        bool ok = false;
        const QString password = QInputDialog::getText(window,
                                                       QCoreApplication::translate("PasswordPrompt", "PDF Password"),
                                                       question.arg(pdfName),
                                                       QLineEdit::Password,
                                                       QString(),
                                                       &ok);
        if (!ok) {
            return std::nullopt;
        }
        return password.toUtf8();
    };
}
