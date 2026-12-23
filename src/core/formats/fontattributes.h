// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FONTATTRIBUTES_H
#define FONTATTRIBUTES_H

#include <QFont>
#include <QStringView>

#include <optional>

class QXmlStreamAttributes;
class QXmlStreamWriter;

// A text's font as a .qink file keeps it: attributes of the format's own since docversion 8 (ADR
// 0045), and before that the string QFont::toString() gave, which differs from one Qt to another.
namespace QInkDoc::FontAttributes
{

// Writes the font as attributes of the element the writer has started: family, size (in page
// units), weight (400 is normal, 700 bold), and what is not as usual of slant, stretch, underline,
// strikeout and face (the name of its style in its family).
void write(QXmlStreamWriter &writer, const QFont &font);
// The font an element's attributes give: its own ones, or the font attribute of older files.
QFont read(const QXmlStreamAttributes &attributes);
// Whether a file's font may be this large, in points; read() passes over other sizes.
bool isUsableSize(std::optional<double> size);
// The font a string of QFont::toString() describes, as any Qt wrote it: 10 or 11 fields by Qt 5, 16
// or 17 by Qt 6, more since Qt 6.11. QFont::fromString() of an older Qt refuses a newer one's. What
// QInk has no use for is passed over: only what write() writes is taken.
QFont fromQtString(QStringView text);

} // namespace QInkDoc::FontAttributes

#endif // FONTATTRIBUTES_H
