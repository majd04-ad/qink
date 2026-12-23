// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef XMLTEXT_H
#define XMLTEXT_H

#include <QByteArray>
#include <QString>

// Text as XML 1.0 can hold it. Of the characters below a space it knows only tab, line feed and
// carriage return, not even as a reference (&#11;), and neither U+FFFE, U+FFFF nor half a surrogate
// pair: Qt's writer fails the whole document for one, and its reader refuses the whole file. Texts
// copied from other programs do hold them: PowerPoint breaks a line with a vertical tab.
namespace QInkDoc::XmlText
{

// text without the characters XML cannot hold: vertical tabs, form feeds and carriage returns
// become line feeds (a Windows line end one line feed), the others are left out.
QString cleaned(const QString &text);

// The same for the bytes of an XML document, in UTF-8 or an encoding like it, and for references to
// such characters; carriage returns stay, which XML allows. Returns whether anything was changed. A
// document in UTF-16 or UTF-32, whose bytes are often zero, is left as it is.
bool clean(QByteArray &xml);

} // namespace QInkDoc::XmlText

#endif // XMLTEXT_H
