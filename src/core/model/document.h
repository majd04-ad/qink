// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DOCUMENT_H
#define DOCUMENT_H

#include "core/formats/loadprogress.h"
#include "core/formats/pdfreader.h"
#include "core/model/page.h"
#include "core/model/pagelist.h"

#include <functional>
#include <map>
#include <optional>

class QIODevice;

namespace QInkDoc
{

// The pictures of a .qink container, by entry name (images/...), sorted.
using PictureEntries = std::map<QString, QByteArray>;
// The PDFs of a .qink container, by entry name (pdfs/...), sorted.
using PdfEntries = std::map<QString, PdfRef>;
// A PDF the reader already has open, by entry name, or nullptr.
using PdfLookup = std::function<PdfRef(const QString &entryName)>;
// Where a .qink file keeps its PDFs: inside it, as saved documents do, or beside it in
// <name>.pdfs/, as recovery copies do so as to write each PDF once.
enum class PdfStorage {
    Inside,
    Beside
};
// An entry of a .qink container by name, or std::nullopt.
using EntryLookup = std::function<std::optional<QByteArray>(const QString &name)>;

class Document
{
public:
    Document();
    Document(const Document &doc) = default;
    Document &operator=(const Document &doc) = default;
    Document(Document &&doc) noexcept = default;
    Document &operator=(Document &&doc) noexcept = default;

    // Imports a Xournal document (.xoj): its pages and pen strokes. QInk exports Xournal++
    // documents instead (xopp.h).
    bool loadXOJ(QString fileName, LoadProgress *progress = nullptr);

    // Opens a QInk document (.qink, or .moj from MrWriter): a ZIP container since docversion 6,
    // gzipped or plain XML before.
    // Both loaders return false, leaving the document as it was, for a file that cannot be read or
    // that they could not have written: one without pages, or of another root element. A PDF
    // that needs a password asks prompt for it, once however many pages show it; without a
    // prompt, or cancelled, the file is not opened. A PDF not inside the file is looked for beside
    // it (pdfFolderOf(fileName)), and taken only if it is the very one named (its SHA-256).
    bool loadQInk(QString fileName, const Pdf::PasswordPrompt &prompt = {}, LoadProgress *progress = nullptr);
    // The folder beside a .qink file where it keeps its PDFs when not inside: <name>.pdfs/.
    static QString pdfFolderOf(const QString &fileName);
    // True after loadQInk read a file that holds, or may hold, what this version does not know,
    // does not show and would drop when saving: its docversion is higher than DOC_VERSION or no
    // number, or an element or entry was passed over. Until it is saved as a file of this version.
    bool isFromNewerVersion() const;
    void setFromNewerVersion(bool fromNewer);
    // The pages, from 1, with a picture that could not be read: placeholders are shown.
    std::vector<size_t> pagesWithUnreadablePictures() const;
    // True after loadQInk read a file with the data of a picture in it that is damaged, so that not
    // even the data can be kept.
    bool hasDamagedPicture() const;
    // True after a file was read in which something could not be used, such as a coordinate that is
    // no number, and was put right or left out.
    bool wasRepaired() const;
    // Saving over the file it was read from would lose something the file holds: what this version
    // does not know, a damaged picture, or what was repaired. Until it is saved as a file of its own (savedAsOwn()).
    bool wouldLoseBySaving() const;
    void savedAsOwn();
    // What its pages and elements count for in SizeLimit::Size::objects.
    qint64 objectBytes() const;
    // True after loadQInk refused a file that asks for a reader of a higher version (readversion).
    bool needsNewerVersion() const;
    // Saves it as a ZIP container: mimetype, document.xml, each picture once in images/ and each
    // PDF a page shows once in pdfs/, as it came.
    bool saveQInk(QString fileName);
    // The bytes saveQInk writes, or std::nullopt; the document stays as it is. With Beside, the
    // PDFs are left out and put in beside (if given), for the caller to write beside the file.
    // Reported through progress, if given; std::nullopt once it is cancelled.
    std::optional<QByteArray> qinkFileData(PdfStorage storage = PdfStorage::Inside, PdfEntries *beside = nullptr, LoadProgress *progress = nullptr) const;

    // The same, written to a device that can seek as it is made, so that little of it is in memory at
    // once; false if it failed or was cancelled, with part of it written.
    bool writeQInkFile(QIODevice &out, PdfStorage storage = PdfStorage::Inside, PdfEntries *beside = nullptr, LoadProgress *progress = nullptr) const;

    // The XML of a QInk document whole, as on the clipboard: pictures are written in it (base64), and
    // each PDF once (<pdf name="pdfs/...">, base64), before the pages. Empty if it could not be
    // written, as when a picture cannot be encoded. In a .qink file's document.xml both are only
    // named, and lie in entries of their own.
    QByteArray toQInkXml() const;
    // Reading it replaces the pages (not the name or path), or, for XML QInk cannot read, changes
    // nothing and returns false. A named picture (<image src="images/...">) is read through entries;
    // one that is missing or cannot be shown is kept as a placeholder (Image::isPlaceholder()).
    // source names it in messages. A page showing a PDF names its entry (pdfs/...) and page in its
    // <background>. Each PDF named is opened once, through entries, asking prompt for a password it
    // needs; a PDF missing, damaged, without the page named or whose password is not given makes
    // reading fail. A PDF known already (known) is used as it is, neither read nor asked about. How
    // large a document is read is decided by gate, which knows the XML's size already; without one,
    // by progress (SizeLimit).
    bool fromQInkXml(const QByteArray &xml,
                     const QString &source = QString(),
                     const EntryLookup &entries = {},
                     const Pdf::PasswordPrompt &prompt = {},
                     const PdfLookup &known = {},
                     LoadProgress *progress = nullptr,
                     SizeLimit::Gate *gate = nullptr);

    // The document's name, as shown: its file's name without the last suffix; empty for a document
    // never saved.
    QString docName() const;

    // The folder of its file; empty for a document never saved.
    QString path() const;
    // The file it was opened from or saved as, whole; empty for a document never saved.
    QString fileName() const;
    void setFileName(const QString &fileName);
    // Makes it a document never saved, whose folder is still where file dialogs start.
    void forgetFileName();

    // Changed outside of its undo history: imported, or read from a file QInk saves differently,
    // and not saved since. Edits are tracked by the undo stack (Editor::isModified()).
    bool documentChanged() const;
    void setDocumentChanged(bool changed);

    PageList pages;

private:
    // The pictures and PDFs of the pages, each once, and what the pictures' pixels take; false if a
    // picture cannot be encoded.
    bool entries(PictureEntries &pictures, PdfEntries &pdfs, qint64 &pixels) const;
    bool m_documentChanged = false;
    bool m_fromNewerVersion = false;
    bool m_needsNewerVersion = false;
    bool m_hasDamagedPicture = false;
    bool m_repaired = false;

    QString m_path;
    QString m_file; // its name in that folder
};
}

#endif // DOCUMENT_H
