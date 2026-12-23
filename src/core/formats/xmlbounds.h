// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef XMLBOUNDS_H
#define XMLBOUNDS_H

#include <QByteArrayView>

// Whether a file's XML is of a shape that is read in a time that goes with its size. Qt's reader
// compares each attribute of a tag with all before it, looks through every namespace declared for
// each element, and calls itself for each element inside a text: a small crafted file could keep it
// busy for hours, out of reach of a Cancel, or end the program.
namespace QInkDoc::XmlBounds
{

// Far more than any program writes: QInk's own tags have ten attributes, no namespace, and lie five
// deep. Part of the file format (docs/file-format.md).
inline constexpr int MostAttributes = 64; // on one tag, namespace declarations among them
inline constexpr int MostNamespaces = 16; // declared in the whole document
inline constexpr int Deepest = 64; // elements inside one another

// False for XML past these bounds, with a document type declaration (whose entities and default
// attributes would be another way past them), or in an encoding in which its tags cannot be told
// (anything but UTF-8, UTF-16, UTF-32, ASCII and the ISO 8859 and Windows ones). XML that is not
// well formed may pass: the reader refuses it.
bool accepts(QByteArrayView xml);

} // namespace QInkDoc::XmlBounds

#endif // XMLBOUNDS_H
