// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NUMBERTEXT_H
#define NUMBERTEXT_H

#include <QByteArray>

// Numbers as the files hold them: the same characters as QString::number(value, 'g', precision),
// always with a point whatever the system's language, and without making a QString for each.
namespace QInkDoc::NumberText
{

// The most characters write() writes, for a precision up to 17.
constexpr int MaxLength = 32;

// Writes the number's text at to, which has room for MaxLength characters; returns its end.
char *write(char *to, double value, int precision);
// Adds the number's text to the end of out, for any precision.
void append(QByteArray &out, double value, int precision);
// The number's text.
QByteArray of(double value, int precision);

} // namespace QInkDoc::NumberText

#endif // NUMBERTEXT_H
