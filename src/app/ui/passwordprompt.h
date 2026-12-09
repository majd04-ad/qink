// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PASSWORDPROMPT_H
#define PASSWORDPROMPT_H

#include "core/formats/pdfreader.h"

class QWidget;

// Asks for a PDF's password in a dialog over parent, naming the PDF, and says when the last one was
// wrong. The password is handed on and kept nowhere.
QInkDoc::Pdf::PasswordPrompt askPdfPassword(QWidget *parent);

#endif // PASSWORDPROMPT_H
