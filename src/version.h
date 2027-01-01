// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// idea from http://stackoverflow.com/a/13341571/1580081

#ifndef VERSION_H
#define VERSION_H

#define PRODUCT_NAME "QInk"
#define PRODUCT_URL "https://github.com/majd04-ad/qink"

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define PATCH_VERSION 1
// A pre-release's label, such as "-beta.1", or "" for a release. Shown after the version;
// documents record the version without it.
#define VERSION_SUFFIX ""

#define QINK_STRINGIFY_(x) #x
#define QINK_STRINGIFY(x) QINK_STRINGIFY_(x)
// The version as shown to users, such as "0.1.0-beta.1".
#define DISPLAY_VERSION QINK_STRINGIFY(MAJOR_VERSION) "." QINK_STRINGIFY(MINOR_VERSION) "." QINK_STRINGIFY(PATCH_VERSION) VERSION_SUFFIX

// The version of QInk's format (.qink, called .moj while this project was MrWriter), saved as the
// docversion attribute. Raise it when the format changes, so that this and later builds warn when
// they open a file saved by a newer one.
// 0 and 1: upstream MrWriter (1 in 2015, 0 from 2016 on, the same format), root element MrWriter.
// 2: QInk, the same format with the root element named QInk. Both root names load.
// 3: text point sizes are page units (1 point is 1 unit, as in a PDF). Before, text was drawn with
//    the screen's DPI, so loading an older file multiplies its text sizes by 96/72, the size they
//    had on Linux and Windows screens.
// 4: a stroke may have capStyle (butt or square; round when left out) and fill (0 to 255; none
//    when left out), as in Xournal++. Older files have neither.
// 5: a page's background has Xournal++'s paper: its style (plain, ruled, lined, staves, graph,
//    dotted, isodotted, isograph) and config (its settings, "k=v,k=v", left out when empty)
//    attributes. Older files wrote style="plain" and are plain.
// 6: the file is a ZIP container (mimetype, document.xml, images/); a picture is an entry in images/,
//    named by <image src>, its matrix as before. Older files are gzipped XML with pictures inline.
// 7: a page may show a PDF page under its elements: its <background> has pdf (the PDF's entry in
//    pdfs/, named by its SHA-256, as it came) and pdfpage (counted from 0). Older builds ignore both
//    and show the paper.
// 8: a text's font is in attributes of its own (family, size, weight, slant, stretch, underline,
//    strikeout, face) in place of font, Qt's own string; a stroke's style may be custom, its lengths
//    in dashes; the root has readversion, the lowest version a reader must know to open the file;
//    title and the background's type, which meant nothing, are gone. Read as a tree: what a reader
//    does not know is passed over with all it holds. docs/file-format.md describes it whole.
// 9: a stroke may have angle, how far it was turned since it was drawn; not turned when left out.
#define DOC_VERSION 9
// Written as readversion: the lowest DOC_VERSION that reads what this version writes without losing
// what matters. Raise it only for content an older QInk must not open without; it says so then.
#define DOC_READ_VERSION 8

#endif // VERSION_H
