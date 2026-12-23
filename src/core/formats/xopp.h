// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef XOPP_H
#define XOPP_H

#include "core/formats/pdfreader.h"
#include "core/model/document.h"

#include <QString>

#include <set>

// Xournal++ documents (.xopp): gzipped XML, as Xournal++ 1.3 reads and writes it. There is no
// published specification; Xournal++'s SaveHandler.cpp and LoadHandler.cpp are the reference.

namespace QInkDoc
{

// What a Xournal++ document and a QInk document cannot share. Importing and exporting collect the
// kinds they met, so that the user can be told once.
enum class XoppLoss {
    PdfBackground, // import: pages drawn on a PDF not found, which come in blank
    ImageBackground, // import: pages with a picture as their background, which come in blank
    MergedLayers, // import: pages with several layers, merged into one
    Audio, // import: recordings linked to strokes or text, left out
    LatexPicture, // import: LaTeX formulas, which come in as pictures (their LaTeX is left out)
    LatexLeftOut, // import: LaTeX formulas stored in a form QInk cannot show, left out
    ImageLeftOut, // import: images stored in a form QInk cannot read, such as zip attachments; export: placeholders, and those there is no memory for
    UprightText, // export: rotated or stretched text, saved upright: Xournal++ 1.3 cannot turn text
    PdfAsPicture, // export: pages of a second PDF, saved as pictures: Xournal++ shows one PDF a document
    ControlCharacters, // import: characters XML cannot hold, left out or made line breaks (XmlText)
    PdfUnreadable, // import: pages drawn on a PDF found but damaged, or on a page it lacks, which come in blank; export: such pages of a second PDF
    PdfNotTaken, // import: pages drawn on a PDF in another folder the user did not want taken, which come in blank
    ImageMadeSmaller, // import: images larger than a document holds (Image::MaxPixels)
    TextStyle, // export: underlined, struck out or stretched text, and weights Pango has no word for
    SeeThroughColor, // export: Xournal++ has one see-through, its highlighter's
    Repaired, // import: numbers that cannot be used, and page sizes past Page::MaxSide, put right or left out
};
using XoppLosses = std::set<XoppLoss>;

// Reads a Xournal++ document into document, merging each page's layers into one; see-through
// highlighter strokes stay see-through. Returns false, leaving document as it was, if the file
// cannot be read or is not a Xournal++ document. The document gets no name: it was imported.
// A PDF the pages are drawn on is looked for where the file names it, then beside the file; one
// outside the file's folder is taken only if progress's askToUsePdf says so. Its password, if it has one, is asked of prompt; cancelled, nothing is imported
// (false).
bool loadXopp(Document &document, const QString &fileName, XoppLosses &losses, const Pdf::PasswordPrompt &prompt = {}, LoadProgress *progress = nullptr);

// Writes document as a Xournal++ document. Images that are rotated, flipped or stretched are saved
// as pictures of how they look; see-through strokes are saved as highlighter strokes. The first
// PDF the pages show is written beside the file as Xournal++ attaches one (<fileName>.bg.pdf);
// pages of any other are saved as pictures of the PDF page under their notes.
// If progress is given its measured is set, as importing the file would measure it (SizeLimit);
// with its stopIfTooLargeToOpen, a file this machine would not import is not written (false,
// stoppedForSize).
bool saveXopp(Document &document, const QString &fileName, XoppLosses &losses, LoadProgress *progress = nullptr);

}

#endif // XOPP_H
