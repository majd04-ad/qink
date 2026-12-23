// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/passwordprompt.h"
#include "app/ui/plaintext.h"

#include <QCoreApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QPointer>

QInkDoc::Pdf::PasswordPrompt askPdfPassword(QWidget *parent)
{
    return [window = QPointer<QWidget>(parent)](const QString &pdfName, bool retry) -> std::optional<QByteArray> {
        const QString question = retry ? QCoreApplication::translate("PasswordPrompt", "Wrong password, try again. The password of %1:")
                                       : QCoreApplication::translate("PasswordPrompt", "A password protects %1. Its password:");
        QInputDialog dialog(window);
        dialog.setWindowTitle(QCoreApplication::translate("PasswordPrompt", "PDF Password"));
        dialog.setLabelText(question.arg(pdfName));
        dialog.setTextEchoMode(QLineEdit::Password);
        showPlainText(dialog);
        if (dialog.exec() != QDialog::Accepted) {
            return std::nullopt;
        }
        return dialog.textValue().toUtf8();
    };
}
