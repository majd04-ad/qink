// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/pdfexport.h"
#include "core/formats/gzip.h"
#include "core/formats/pdfexport_p.h"
#include "core/logging.h"
#include "core/model/document.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>

#include <qpdf/Buffer.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace QInkDoc::PdfExport
{

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("PdfExport", text);
}

// The PDF page size of a document page: its size in points, without snapping to a standard
// size that is close to it. Qt writes PDF page sizes in whole points, rounding fractions.
QPageSize pdfPageSize(const Page &page)
{
    return QPageSize(QSizeF(page.width(), page.height()), QPageSize::Point, QString(), QPageSize::ExactMatch);
}

// A PDF the document shows, opened by qpdf once however many pages show it.
struct Source {
    QPDF pdf;
    std::vector<QPDFPageObjectHelper> pages;
    std::unique_ptr<QPDFAcroFormDocumentHelper> forms;
};

Source &sourceOf(std::map<QString, std::unique_ptr<Source>> &sources, const PdfRef &pdf)
{
    std::unique_ptr<Source> &source = sources[pdf->entryName];
    if (!source) {
        source = std::make_unique<Source>();
        source->pdf.setSuppressWarnings(true);
        // Read where it lies, in the document: its bytes outlive the export.
        source->pdf.processMemoryFile(qPrintable(pdf->entryName),
                                      pdf->data.constData(),
                                      size_t(pdf->data.size()),
                                      pdf->password.isEmpty() ? nullptr : pdf->password.constData());
        source->pages = QPDFPageDocumentHelper(source->pdf).getAllPages();
        source->forms = std::make_unique<QPDFAcroFormDocumentHelper>(source->pdf);
    }
    return *source;
}

std::atomic_bool rawNotes = true;

// The notes of notesPage as a form XObject in out. Its stream is the page's content stream as Qt
// compressed it, copied as it is: decoded and compressed again by qpdf, it would cost a third of
// the export. A page of several content streams (Qt writes one) is made a form by qpdf.
QPDFObjectHandle notesForm(QPDF &out, QPDFPageObjectHelper notesPage)
{
    QPDFObjectHandle page = notesPage.getObjectHandle();
    QPDFObjectHandle contents = page.getKey("/Contents");
    if (contents.isArray() && contents.getArrayNItems() == 1) {
        contents = contents.getArrayItem(0);
    }
    if (!rawNotes || !contents.isStream()) {
        return out.copyForeignObject(notesPage.getFormXObjectForPage());
    }
    QPDFObjectHandle form = QPDFObjectHandle::newStream(page.getOwningQPDF());
    const QPDFObjectHandle streamDict = contents.getDict();
    form.replaceStreamData(contents.getRawStreamData(), streamDict.getKey("/Filter"), streamDict.getKey("/DecodeParms"));
    QPDFObjectHandle dict = form.getDict();
    dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Form"));
    dict.replaceKey("/BBox", notesPage.getMediaBox().shallowCopy());
    const QPDFObjectHandle resources = notesPage.getAttribute("/Resources", false);
    dict.replaceKey("/Resources", resources.isDictionary() ? resources : QPDFObjectHandle::newDictionary());
    if (const QPDFObjectHandle group = page.getKey("/Group"); group.isDictionary()) {
        dict.replaceKey("/Group", group);
    }
    return out.copyForeignObject(form);
}

// Lays the form XObject notes over page, on what the page shows (its crop box), upright however
// the page is turned. The page gets resources of its own, so that a PDF page shown twice gets
// each page's notes.
void overlay(QPDF &out, QPDFPageObjectHelper page, QPDFObjectHandle notes, int &suffix)
{
    QPDFObjectHandle resources = page.getAttribute("/Resources", true);
    resources = resources.isDictionary() ? resources.shallowCopy() : QPDFObjectHandle::newDictionary();
    page.getObjectHandle().replaceKey("/Resources", resources);
    QPDFObjectHandle xobjects = resources.getKey("/XObject");
    xobjects = xobjects.isDictionary() ? xobjects.shallowCopy() : QPDFObjectHandle::newDictionary();
    resources.replaceKey("/XObject", xobjects);
    const std::string name = resources.getUniqueResourceName("/QInkNotes", suffix);
    xobjects.replaceKey(name, notes);
    // What the page shows: its crop box within its media box, as PDF readers clip it.
    const QPDFObjectHandle::Rectangle crop = page.getCropBox().getArrayAsRectangle();
    const QPDFObjectHandle::Rectangle media = page.getMediaBox().getArrayAsRectangle();
    const QPDFObjectHandle::Rectangle shown(std::max(crop.llx, media.llx),
                                            std::max(crop.lly, media.lly),
                                            std::min(crop.urx, media.urx),
                                            std::min(crop.ury, media.ury));
    // Notes as big as the page: they fill it, in whatever direction a fraction of a point is off.
    const std::string place = page.placeFormXObject(notes, name, shown, true, true, true);
    // The page's own drawing in a state of its own, so that what it leaves set does not touch the
    // notes.
    page.addPageContents(out.newStream(std::string("q\n")), true);
    page.addPageContents(out.newStream("\nQ\n" + place), false);
}

}

std::optional<QByteArray> notesOf(const Document &document)
{
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly)) {
        return std::nullopt;
    }
    {
        QPdfWriter pdfWriter(&buffer);
        pdfWriter.setResolution(72);
        pdfWriter.setPageMargins(QMarginsF(0, 0, 0, 0));
        pdfWriter.setPageSize(pdfPageSize(document.pages.at(0)));

        QPainter painter;
        if (!painter.begin(&pdfWriter)) {
            return std::nullopt;
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        for (size_t pageNum = 0; pageNum < document.pages.size(); ++pageNum) {
            const Page &page = document.pages[pageNum];
            // The paper; nothing for plain white, as the PDF page is white.
            if (!page.hasPdf() && (page.background().style != PageBackground::Style::Plain || page.backgroundColor() != QColor("white"))) {
                QRectF pageRect = pdfWriter.pageLayout().fullRect(QPageLayout::Point);
                pageRect.translate(-pageRect.topLeft());
                painter.fillRect(pageRect, page.backgroundColor()); // to the PDF page's edge, in whole points
                page.paintBackground(painter, 1.0);
            }
            page.paint(painter, 1.0, QRect(0, 0, 0, 0));

            if (pageNum + 1 < document.pages.size()) {
                pdfWriter.setPageSize(pdfPageSize(document.pages[pageNum + 1]));
                pdfWriter.newPage();
            }
        }
        if (!painter.end()) {
            return std::nullopt;
        }
    }
    return buffer.data();
}

void setRawNotesForTests(bool raw)
{
    rawNotes = raw;
}

bool write(const Document &document, const QString &fileName, QString *error)
{
    const auto fail = [error](const QString &message) {
        qCWarning(lcDocument) << message;
        if (error) {
            *error = message;
        }
        return false;
    };
    if (document.pages.empty()) {
        return fail(tr("The document has no pages."));
    }
    const std::optional<QByteArray> notes = notesOf(document);
    if (!notes) {
        return fail(tr("The notes could not be drawn."));
    }

    QByteArray exported;
    try {
        QPDF notesPdf;
        notesPdf.setSuppressWarnings(true);
        notesPdf.processMemoryFile("notes", notes->constData(), size_t(notes->size()));
        const std::vector<QPDFPageObjectHelper> notesPages = QPDFPageDocumentHelper(notesPdf).getAllPages();
        if (notesPages.size() != document.pages.size()) {
            throw std::runtime_error("the notes have a page count of their own");
        }

        QPDF out;
        out.emptyPDF();
        out.setSuppressWarnings(true);
        QPDFPageDocumentHelper outPages(out);
        QPDFAcroFormDocumentHelper outForms(out);
        std::map<QString, std::unique_ptr<Source>> sources;
        QPDF *protectedSource = nullptr; // the first protected PDF, whose protection the export takes
        int suffix = 1;
        for (size_t i = 0; i < document.pages.size(); ++i) {
            const Page &page = document.pages[i];
            if (!page.hasPdf()) {
                outPages.addPage(notesPages[i], false);
                continue;
            }
            Source &source = sourceOf(sources, page.pdf());
            if (!protectedSource && source.pdf.isEncrypted()) {
                protectedSource = &source.pdf;
            }
            const QPDFPageObjectHelper &from = source.pages.at(size_t(page.pdfPage()));
            outPages.addPage(from, false);
            QPDFPageObjectHelper added(out.getAllPages().back());
            // Annotations and form fields of its own, as copying the page leaves them shared.
            outForms.fixCopiedAnnotations(added.getObjectHandle(), from.getObjectHandle(), *source.forms);
            overlay(out, added, notesForm(out, notesPages[i]), suffix);
        }

        QPDFWriter writer(out);
        writer.setOutputMemory();
        writer.setMinimumPDFVersion(notesPdf.getPDFVersion(), notesPdf.getExtensionLevel());
        for (const auto &[name, source] : sources) {
            writer.setMinimumPDFVersion(source->pdf.getPDFVersion(), source->pdf.getExtensionLevel());
        }
        if (protectedSource) {
            writer.copyEncryptionParameters(*protectedSource);
        }
        writer.write();
        const std::shared_ptr<Buffer> buffer = writer.getBufferSharedPointer();
        exported = QByteArray(reinterpret_cast<const char *>(buffer->getBuffer()), qsizetype(buffer->getSize()));
    } catch (const std::exception &e) {
        return fail(tr("The PDF could not be made: %1").arg(QString::fromLocal8Bit(e.what())));
    }

    if (!writeFileSafely(fileName, exported)) {
        return fail(tr("%1 could not be written.").arg(QDir::toNativeSeparators(fileName)));
    }
    return true;
}

}
