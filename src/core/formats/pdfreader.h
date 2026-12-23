// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PDFREADER_H
#define PDFREADER_H

#include "core/formats/loadprogress.h"
#include "core/model/pdfsource.h"

#include <QImage>
#include <QSize>
#include <QSizeF>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QBuffer;

namespace Poppler
{
class Document;
}

// Reading PDFs with poppler: their pages' sizes, and pictures of their pages. QInk never changes a
// PDF.
namespace QInkDoc::Pdf
{

enum class OpenStatus {
    Ok,
    NeedsPassword,
    WrongPassword,
    Damaged
};

struct Opened {
    OpenStatus status = OpenStatus::Damaged;
    // The size each page shows at, in points: its crop box, turned by its rotation. Empty unless
    // Ok.
    std::vector<QSizeF> pageSizes;
};

// poppler's version, as "24.02.0": the one in use, not the one QInk was built with.
QString libraryVersion();

// Reads the page count and sizes only; draws nothing. A PDF without pages is damaged.
Opened inspect(const QByteArray &data, const QByteArray &password = {}, LoadProgress *progress = nullptr);

// Asks for the password of the PDF named; std::nullopt when the user cancels. retry: the last one
// given was wrong.
using PasswordPrompt = std::function<std::optional<QByteArray>(const QString &pdfName, bool retry)>;

struct OpenedFile {
    PdfRef source; // null when the PDF could not be opened
    std::vector<QSizeF> pageSizes;
    bool cancelled = false; // the user cancelled the password: nothing to tell them
};

// Opens a PDF for a document, asking for its password until it is right or the prompt cancels; a
// missing prompt cancels. name names it in the prompt and becomes its originalName.
OpenedFile open(QByteArray data, const QString &name, const PasswordPrompt &prompt, LoadProgress *progress = nullptr);
// The same for a file.
OpenedFile openFile(const QString &fileName, const PasswordPrompt &prompt, LoadProgress *progress = nullptr);

// Draws the pages of one PDF. Opens its own poppler document when first asked, so each thread
// drawing has a reader of its own.
class Reader
{
public:
    explicit Reader(PdfRef source);
    ~Reader();
    Reader(const Reader &) = delete;
    Reader &operator=(const Reader &) = delete;

    const PdfRef &source() const;
    // The page drawn to exactly size pixels, on white, with the PDF's own annotations; a null image
    // if it cannot be drawn, or if abort turns true meanwhile.
    QImage render(int pageIndex, QSize size, const std::atomic<bool> *abort = nullptr);

private:
    PdfRef m_source;
    std::unique_ptr<QBuffer> m_buffer; // what m_document reads, from m_source's bytes
    std::unique_ptr<Poppler::Document> m_document;
    bool m_opened = false;
};

}

#endif // PDFREADER_H
