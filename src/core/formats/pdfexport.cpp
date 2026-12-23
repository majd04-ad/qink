// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/pdfexport.h"
#include "core/formats/loadprogress.h"
#include "core/formats/pdfexport_p.h"
#include "core/formats/readthreads.h"
#include "core/formats/safewrite.h"
#include "core/logging.h"
#include "core/model/document.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTemporaryFile>

#include <qpdf/Buffer.hh>
#include <qpdf/Pipeline.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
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
std::atomic<size_t> chosenPagesPerPiece = 0;

// The notes are drawn in pieces of this many pages, each on a thread of its own.
constexpr size_t DefaultPagesPerPiece = 200;

// Thrown out of qpdf's writing when the export is cancelled.
struct Cancelled { };

// qpdf's progress in writing, passed on; a cancel stops it.
class WritingProgress : public QPDFWriter::ProgressReporter
{
public:
    explicit WritingProgress(LoadProgress &progress)
        : m_progress(progress)
    {
    }
    void reportProgress(int percent) override
    {
        m_progress.report(percent / 100.0);
        if (m_progress.cancelled()) {
            throw Cancelled();
        }
    }

private:
    LoadProgress &m_progress;
};

// What qpdf writes, into the file as it comes.
class FilePipeline : public Pipeline
{
public:
    explicit FilePipeline(QIODevice &file)
        : Pipeline("QInk export", nullptr)
        , m_file(file)
    {
    }
    void write(unsigned char const *data, size_t length) override
    {
        if (m_file.write(reinterpret_cast<const char *>(data), qint64(length)) != qint64(length)) {
            throw std::runtime_error(m_file.errorString().toStdString());
        }
    }
    void finish() override
    {
    }

private:
    QIODevice &m_file;
};

// The notes of pages first to last (not included); std::nullopt if they cannot be drawn or stop
// is set. done counts the pages drawn.
std::optional<QByteArray> notesOf(const Document &document, size_t first, size_t last, const std::atomic_bool *stop, std::atomic<size_t> *done)
{
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly)) {
        return std::nullopt;
    }
    {
        QPdfWriter pdfWriter(&buffer);
        pdfWriter.setResolution(72);
        pdfWriter.setPageMargins(QMarginsF(0, 0, 0, 0));
        pdfWriter.setPageSize(pdfPageSize(document.pages.at(first)));

        QPainter painter;
        if (!painter.begin(&pdfWriter)) {
            return std::nullopt;
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        for (size_t pageNum = first; pageNum < last; ++pageNum) {
            if (stop && *stop) {
                return std::nullopt;
            }
            const Page &page = document.pages[pageNum];
            // The paper; nothing for plain white, as the PDF page is white.
            if (!page.hasPdf() && (page.background().style != PageBackground::Style::Plain || page.backgroundColor() != QColor("white"))) {
                QRectF pageRect = pdfWriter.pageLayout().fullRect(QPageLayout::Point);
                pageRect.translate(-pageRect.topLeft());
                painter.fillRect(pageRect, page.backgroundColor()); // to the PDF page's edge, in whole points
                page.paintBackground(painter, 1.0);
            }
            page.paint(painter, 1.0, QRect(0, 0, 0, 0));

            if (pageNum + 1 < last) {
                pdfWriter.setPageSize(pdfPageSize(document.pages[pageNum + 1]));
                pdfWriter.newPage();
            }
            if (done) {
                ++*done;
            }
        }
        if (!painter.end()) {
            return std::nullopt;
        }
    }
    return buffer.data();
}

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

// Pictures stored once. Each piece of the notes stores the pictures its pages show, so a picture
// shown in several pieces comes as several copies of the same bytes: the first stands for all.
class SamePictures
{
public:
    // Points the pictures in resources (of notes copied into the export) at their stand-ins.
    void merge(QPDFObjectHandle resources)
    {
        QPDFObjectHandle xobjects = resources.isDictionary() ? resources.getKey("/XObject") : QPDFObjectHandle::newNull();
        if (!xobjects.isDictionary()) {
            return;
        }
        for (const std::string &name : xobjects.getKeys()) {
            const QPDFObjectHandle picture = xobjects.getKey(name);
            if (!picture.isIndirect() || !picture.isStream() || !picture.getDict().getKey("/Subtype").isNameAndEquals("/Image")) {
                continue;
            }
            const QPDFObjectHandle standIn = standInFor(picture);
            if (standIn.getObjGen() != picture.getObjGen()) {
                xobjects.replaceKey(name, standIn);
            }
        }
    }

private:
    QPDFObjectHandle standInFor(QPDFObjectHandle picture)
    {
        const auto known = m_standIns.find(picture.getObjGen());
        if (known != m_standIns.end()) {
            return known->second;
        }
        const auto [same, added] = m_byContent.try_emplace(contentOf(picture), picture);
        m_standIns.emplace(picture.getObjGen(), same->second);
        return same->second;
    }

    // What a stream holds: its bytes as stored and its dictionary, a stream in it (a picture's
    // transparency) by what it holds. Equal only for streams that draw the same.
    static QByteArray contentOf(QPDFObjectHandle stream)
    {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        const std::shared_ptr<Buffer> bytes = stream.getRawStreamData();
        hash.addData(QByteArrayView(bytes->getBuffer(), qsizetype(bytes->getSize())));
        const QPDFObjectHandle dict = stream.getDict();
        for (const std::string &key : dict.getKeys()) {
            const QPDFObjectHandle value = dict.getKey(key);
            hash.addData(QByteArrayView(key.data(), qsizetype(key.size())));
            const std::string text = value.isStream() ? contentOf(value).toStdString() : value.unparse();
            hash.addData(QByteArrayView(text.data(), qsizetype(text.size())));
        }
        return hash.result();
    }

    std::map<QPDFObjGen, QPDFObjectHandle> m_standIns;
    std::map<QByteArray, QPDFObjectHandle> m_byContent;
};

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
    return document.pages.empty() ? std::nullopt : notesOf(document, 0, document.pages.size(), nullptr, nullptr);
}

void setRawNotesForTests(bool raw)
{
    rawNotes = raw;
}

void setPagesPerPieceForTests(size_t pages)
{
    chosenPagesPerPiece = pages;
}

bool write(const Document &document, const QString &fileName, QString *error, LoadProgress *progress)
{
    const auto fail = [error](const QString &message) {
        qCWarning(lcDocument) << message;
        if (error) {
            *error = message;
        }
        return false;
    };
    const auto cancelled = [error] {
        if (error) {
            *error = tr("The export was cancelled.");
        }
        return false;
    };
    if (document.pages.empty()) {
        return fail(tr("The document has no pages."));
    }

    // The notes, drawn in pieces of pages on threads: most of the work. Then qpdf lays them over
    // the PDF pages and writes the export.
    const size_t pageCount = document.pages.size();
    // Without threads (tests and the benchmark compare), one piece.
    const size_t perPiece = !ReadThreads::enabled() ? pageCount : chosenPagesPerPiece > 0 ? chosenPagesPerPiece.load() : DefaultPagesPerPiece;
    const size_t pieceCount = (pageCount + perPiece - 1) / perPiece;
    std::vector<std::optional<QByteArray>> notes(pieceCount);
    std::atomic<size_t> drawn = 0;
    if (progress) {
        progress->setPart(0.0, 0.6);
    }
    const bool allDrawn = ReadThreads::run(
        pieceCount,
        [&](size_t i, const std::atomic_bool &stop) {
            notes[i] = notesOf(document, i * perPiece, std::min(pageCount, (i + 1) * perPiece), &stop, &drawn);
            return notes[i].has_value();
        },
        [&] {
            return static_cast<qreal>(drawn.load()) / static_cast<qreal>(pageCount);
        },
        progress);
    if (progress && progress->cancelled()) {
        return cancelled();
    }
    if (!allDrawn) {
        return fail(tr("The notes could not be drawn."));
    }

    // Written as qpdf makes it, to a file beside fileName that takes its place once complete; on
    // a failure or cancel it is removed. Where no file can be made beside it, as in a folder
    // that is read-only for all but this file, it is written to a temporary file, and from there
    // into the file in place.
    QSaveFile file(fileName);
    QTemporaryFile elsewhere;
    const auto notWritten = [&fail, &fileName](const QString &why) {
        return fail(tr("%1 could not be written: %2").arg(QDir::toNativeSeparators(fileName), why));
    };
    try {
        std::vector<std::unique_ptr<QPDF>> notesPdfs;
        std::vector<QPDFPageObjectHelper> notesPages;
        notesPages.reserve(pageCount);
        for (const std::optional<QByteArray> &piece : notes) {
            auto &notesPdf = notesPdfs.emplace_back(std::make_unique<QPDF>());
            notesPdf->setSuppressWarnings(true);
            notesPdf->processMemoryFile("notes", piece->constData(), size_t(piece->size()));
            const std::vector<QPDFPageObjectHelper> pages = QPDFPageDocumentHelper(*notesPdf).getAllPages();
            notesPages.insert(notesPages.end(), pages.begin(), pages.end());
        }
        if (notesPages.size() != pageCount) {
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
        SamePictures pictures;
        if (progress) {
            progress->setPart(0.6, 0.7);
        }
        for (size_t i = 0; i < pageCount; ++i) {
            if (progress && i % 64 == 0) {
                progress->report(static_cast<qreal>(i) / static_cast<qreal>(pageCount));
                if (progress->cancelled()) {
                    return cancelled();
                }
            }
            const Page &page = document.pages[i];
            if (!page.hasPdf()) {
                outPages.addPage(notesPages[i], false);
                // The page as added: its resources are the export's own.
                pictures.merge(out.getAllPages().back().getKey("/Resources"));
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
            const QPDFObjectHandle form = notesForm(out, notesPages[i]);
            pictures.merge(form.getDict().getKey("/Resources"));
            overlay(out, added, form, suffix);
        }

        if (!file.open(QIODevice::WriteOnly)) {
            if (!canReplaceInPlace(fileName)) {
                return notWritten(file.errorString());
            }
            if (!elsewhere.open()) {
                return notWritten(elsewhere.errorString());
            }
        }
        QPDFWriter writer(out);
        FilePipeline pipeline(elsewhere.isOpen() ? static_cast<QIODevice &>(elsewhere) : file);
        writer.setOutputPipeline(&pipeline);
        for (const std::unique_ptr<QPDF> &notesPdf : notesPdfs) {
            writer.setMinimumPDFVersion(notesPdf->getPDFVersion(), notesPdf->getExtensionLevel());
        }
        for (const auto &[name, source] : sources) {
            writer.setMinimumPDFVersion(source->pdf.getPDFVersion(), source->pdf.getExtensionLevel());
        }
        if (protectedSource) {
            writer.copyEncryptionParameters(*protectedSource);
        }
        if (progress) {
            progress->setPart(0.7, 0.97); // the last of it once the file is complete
            writer.registerProgressReporter(std::make_shared<WritingProgress>(*progress));
        }
        writer.write();
    } catch (const Cancelled &) {
        return cancelled();
    } catch (const std::bad_alloc &) {
        throw; // told apart by who asked for the export
    } catch (const std::exception &e) {
        return fail(tr("The PDF could not be made: %1").arg(QString::fromLocal8Bit(e.what())));
    }

    if (progress && progress->cancelled()) {
        return cancelled();
    }
    if (elsewhere.isOpen()) {
        QString why;
        if (!elsewhere.flush()) {
            return notWritten(elsewhere.errorString());
        }
        if (!replaceInPlace(fileName, elsewhere, &why)) {
            return notWritten(why);
        }
    } else if (!file.commit()) {
        return notWritten(file.errorString());
    }
    if (progress) {
        progress->setPart(0.97, 1.0);
        progress->report(1.0);
    }
    return true;
}

}
