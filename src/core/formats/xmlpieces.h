// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef XMLPIECES_H
#define XMLPIECES_H

#include <QByteArrayView>

#include <vector>

// A document's XML cut before its pages, so that pieces of pages can be read on threads of their own.
namespace QInkDoc::XmlPieces
{

struct Piece {
    QByteArrayView bytes; // from the start of its first page to the start of the next piece
    qsizetype firstPage; // counted from 0 in the whole document
    qsizetype pageCount;
};

struct Cut {
    QByteArrayView head; // up to the first page
    std::vector<Piece> pieces;
    QByteArrayView tail; // from the end of the last page
};

// Cuts xml before the elements named pageName, into pieces of at least pieceBytes (the last may be
// smaller). No pieces when the XML holds a comment, CDATA, a DOCTYPE or a processing instruction
// (but the XML declaration), in which a page's name may stand for something else, or no page: such
// files are read on one thread.
Cut cut(QByteArrayView xml, QByteArrayView pageName, qsizetype pieceBytes);

// How many bytes a piece holds by default.
inline constexpr qsizetype DefaultPieceBytes = 4 << 20;

} // namespace QInkDoc::XmlPieces

#endif // XMLPIECES_H
