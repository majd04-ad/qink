// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/document.h"
#include "core/logging.h"

#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/readthreads.h"
#include "core/formats/sizelimit.h"
#include "core/formats/xmlpieces.h"
#include "core/formats/xmltext.h"
#include "version.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QXmlStreamReader>

#include <atomic>
#include <iterator>
#include <memory>
#include <optional>
#include <utility>

// static members

namespace QInkDoc
{

Document::Document()
{
    for (int i = 0; i < 1; ++i) {
        Page nextPage;
        pages.push_back(nextPage);
    }
    setDocumentChanged(false);
}

namespace
{

// The XML of a QInk or Xournal file, unpacked if it is gzipped and counted against the size
// limits (SizeLimit); nothing if it cannot be read or is not to be opened.
std::optional<QByteArray> readXml(const QString &fileName, LoadProgress *progress)
{
    SizeLimit::Gate gate(progress);
    const std::optional<QByteArray> content = readFileCounted(fileName, gate);
    return content ? readXmlCounted(*content, gate) : std::nullopt;
}

bool isStart(const QXmlStreamReader &reader, QStringView name)
{
    return reader.tokenType() == QXmlStreamReader::StartElement && reader.name() == name;
}

// A page with the size of the page element the reader is at.
Page pageOf(const QXmlStreamReader &reader)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    Page page;
    page.setWidth(attributes.value("", "width").toDouble());
    page.setHeight(attributes.value("", "height").toDouble());
    return page;
}

}

// A PDF a .qink file names but keeps beside it, if it is the one named (pdfs/<its SHA-256>.pdf).
static std::optional<QByteArray> pdfBeside(const QString &fileName, const QString &entryName)
{
    const QString file = QFileInfo(entryName).fileName();
    if (entryName != QStringLiteral("pdfs/") + file) {
        return std::nullopt; // not a PDF entry, or one in a folder of its own
    }
    QFile pdf(Document::pdfFolderOf(fileName) + QLatin1Char('/') + file);
    if (!pdf.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QByteArray data = pdf.readAll();
    if (pdfEntryName(data) != entryName) {
        qCWarning(lcDocument) << pdf.fileName() << "is not the PDF" << fileName << "names";
        return std::nullopt;
    }
    return data;
}

// What the PDFs in a file's <name>.pdfs/ folder take, from the folder's listing.
static qint64 besidePdfsSize(const QString &fileName)
{
    qint64 total = 0;
    QDirIterator pdfs(Document::pdfFolderOf(fileName), {QStringLiteral("*.pdf")}, QDir::Files);
    while (pdfs.hasNext()) {
        total += pdfs.nextFileInfo().size();
    }
    return total;
}

QString Document::pdfFolderOf(const QString &fileName)
{
    const QFileInfo info(fileName);
    return info.path() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".pdfs");
}

namespace
{

// Reading or writing a file, reported through progress if there is one; true when it is to stop.
bool reportAndCheck(LoadProgress *progress, qreal fraction)
{
    if (!progress) {
        return false;
    }
    progress->report(fraction);
    return progress->cancelled();
}

// How far a reader has come through its XML, 0-1.
qreal readThrough(const QXmlStreamReader &reader, const QByteArray &xml)
{
    return xml.isEmpty() ? 1.0 : static_cast<qreal>(reader.characterOffset()) / static_cast<qreal>(xml.size());
}

}

bool Document::loadXOJ(QString fileName, LoadProgress *progress)
{
    std::optional<QByteArray> xml = readXml(fileName, progress);
    if (!xml) {
        return false;
    }
    XmlText::clean(*xml); // a control character in a text, which QInk does not import, refuses no file
    // Through a device: given the bytes whole, the reader would first make a UTF-16 copy of them all.
    QBuffer device;
    device.setData(*xml);
    device.open(QIODevice::ReadOnly);
    QXmlStreamReader reader(&device);

    // Read whole before the document changes: a file QInk cannot read leaves it as it was.
    std::vector<Page> loaded;
    int strokeCount = 0;

    while (!reader.atEnd()) {
        reader.readNext();
        if (isStart(reader, u"page")) {
            if (reportAndCheck(progress, readThrough(reader, *xml))) {
                return false;
            }
            loaded.push_back(pageOf(reader));
            continue;
        }
        const bool background = isStart(reader, u"background");
        const bool stroke = isStart(reader, u"stroke");
        if ((background || stroke) && loaded.empty()) {
            return false; // outside a page: not a Xournal document
        }
        if (background) {
            loaded.back().setBackgroundColor(QInkDoc::stringToColor(reader.attributes().value("", "color").toString()));
        }
        if (stroke) {
            QXmlStreamAttributes attributes = reader.attributes();
            QStringView tool = attributes.value("", "tool");
            if (tool == u"pen") {
                Stroke newStroke;
                newStroke.pattern = QInkDoc::solidLinePattern;
                QStringView color = attributes.value("", "color");
                newStroke.color = QInkDoc::stringToColor(color.toString());
                QStringView strokeWidth = attributes.value("", "width");
                QStringList strokeWidthList = strokeWidth.toString().split(" ");
                newStroke.penWidth = strokeWidthList.at(0).toDouble();
                newStroke.pressures.append(newStroke.penWidth / strokeWidthList.at(0).toDouble());
                for (int i = 1; i < strokeWidthList.size(); ++i) {
                    newStroke.pressures.append(2 * strokeWidthList.at(i).toDouble() / newStroke.penWidth - newStroke.pressures.at(i - 1));
                }
                QString elementText = reader.readElementText();
                QStringList elementTextList = elementText.split(" ");
                for (int i = 0; i + 1 < elementTextList.size(); i = i + 2) {
                    newStroke.points.append(QPointF(elementTextList.at(i).toDouble(), elementTextList.at(i + 1).toDouble()));
                }
                while (newStroke.points.size() > newStroke.pressures.size()) {
                    newStroke.pressures.append(1.0);
                }
                loaded.back().appendElement(std::make_unique<Stroke>(std::move(newStroke)));
                strokeCount++;
            }
        }
    }

    if (reader.hasError() || loaded.empty()) {
        qCDebug(lcDocument) << "Could not import" << fileName << reader.errorString();
        return false;
    }
    if (reportAndCheck(progress, 1.0)) {
        return false;
    }
    qCDebug(lcDocument) << "Loaded" << loaded.size() << "pages and" << strokeCount << "strokes from" << fileName;

    for (auto &page : loaded) {
        page.clearDirtyRect();
    }
    pages = PageList(std::move(loaded));
    setDocumentChanged(true);
    return true;
}

bool Document::loadQInk(QString fileName, const Pdf::PasswordPrompt &prompt, LoadProgress *progress)
{
    // Parts of the work, for progress: reading the file, unpacking its XML, and reading that.
    if (progress) {
        progress->setPart(0.0, 0.05);
    }
    // One gate for the whole file: it asks once at most.
    SizeLimit::Gate gate(progress);
    std::optional<QByteArray> read = readFileCounted(fileName, gate);
    if (!read) {
        return false;
    }
    QByteArray content = std::move(*read);
    if (reportAndCheck(progress, 1.0)) {
        return false;
    }
    if (progress) {
        progress->setPart(0.05, 0.10);
    }
    if (Container::isZip(content)) {
        std::unique_ptr<Container::Reader> reader = Container::Reader::open(std::move(content));
        if (!reader) {
            return false;
        }
        // Decided before anything is unpacked, from the sizes the archive lists (held to while
        // unpacking) and the PDFs beside it, as recovery copies keep them: one question at most.
        SizeLimit::Size size = reader->listedSize();
        size.other += besidePdfsSize(fileName);
        if (!gate.allow(size)) {
            return false;
        }
        // Not needed, as another tool may leave it out; but if present, it names QInk's documents.
        if (reader->contains(QStringLiteral("mimetype")) && reader->read(QStringLiteral("mimetype")) != QByteArray(Container::MimeType)) {
            qCDebug(lcDocument) << fileName << "is a ZIP archive but not a QInk document";
            return false;
        }
        // The other entries copied out, and the archive's bytes freed before the long reading of
        // the pages: on a large document they are half a gigabyte. One that is damaged is missing.
        QHash<QString, std::optional<QByteArray>> others;
        for (const QString &name : reader->names()) {
            if (name != u"document.xml" && name != u"mimetype") {
                others.insert(name, reader->read(name));
            }
        }
        const std::optional<QByteArray> xml = reader->read(QStringLiteral("document.xml"));
        reader.reset();
        if (reportAndCheck(progress, 1.0)) {
            return false;
        }
        if (progress) {
            progress->setPart(0.10, 1.0);
        }
        if (!xml
            || !fromQInkXml(
                *xml,
                fileName,
                [&others, &fileName](const QString &name) {
                    return others.contains(name) ? others.value(name) : pdfBeside(fileName, name);
                },
                prompt,
                {},
                progress)) {
            return false;
        }
    } else {
        const std::optional<QByteArray> xml = readXmlCounted(content, gate);
        if (reportAndCheck(progress, 1.0)) {
            return false;
        }
        if (progress) {
            progress->setPart(0.10, 1.0);
        }
        if (!xml || !fromQInkXml(*xml, fileName, {}, {}, {}, progress)) {
            return false;
        }
    }
    setFileName(fileName);
    return true;
}

namespace
{

// What reading a document's pages shares, between the threads reading them when there are several.
struct PageReading {
    PageReading(const QString &source, const EntryLookup &entries, const Pdf::PasswordPrompt &prompt, const PdfLookup &known)
        : source(source)
        , entries(entries)
        , prompt(prompt)
        , known(known)
    {
    }
    const QString &source;
    const EntryLookup &entries;
    const Pdf::PasswordPrompt &prompt;
    const PdfLookup &known;
    // Files without a docversion are upstream MrWriter's, which wrote 0 or 1.
    int docVersion = 0;
    // The pictures named so far (<image src>), by name.
    QMutex picturesLock;
    QHash<QString, Image> decoded;
    // The PDFs named so far (<background pdf>), by name, with their page counts. Locked while one is
    // opened, so that each is opened and its password asked once.
    QMutex pdfsLock;
    QHash<QString, std::pair<PdfRef, int>> pdfs;
    // The PDFs that could not be opened (missing, damaged, or their password not given): not tried
    // again by the other threads.
    QSet<QString> refused;
    // PDFs written in the XML (<pdf name>), as on the clipboard: read on one thread only.
    QHash<QString, QByteArray> inlinePdfs;
};

// Reads the element the reader is at, if it is part of a page, onto the last of loaded, whose
// first page is the document's page firstPage. False if the document cannot be read.
bool readPagePart(QXmlStreamReader &reader,
                  PageReading &reading,
                  std::vector<Page> &loaded,
                  qsizetype firstPage,
                  int &strokeCount,
                  const std::atomic_bool *stop = nullptr)
{
    const bool background = isStart(reader, u"background");
    const bool stroke = isStart(reader, u"stroke");
    const bool image = isStart(reader, u"image");
    const bool text = isStart(reader, u"text");
    if ((background || stroke || image || text) && loaded.empty()) {
        return false; // outside a page: not a QInk document
    }
    const QString &source = reading.source;
    if (background) {
        const QXmlStreamAttributes attributes = reader.attributes();
        loaded.back().setBackgroundColor(QInkDoc::stringToColor(attributes.value("", "color").toString()));
        // Xournal++'s paper, since docversion 5; plain before.
        loaded.back().setBackground(PageBackground::fromXournal(attributes.value("", "style"), attributes.value("", "config")));
        // A PDF page under the page, since docversion 7.
        if (attributes.hasAttribute(QStringLiteral("pdf"))) {
            const QString name = attributes.value(QStringLiteral("pdf")).toString();
            const QMutexLocker lock(&reading.pdfsLock);
            auto it = reading.pdfs.find(name);
            if (it == reading.pdfs.end()) {
                // One the reader has open already: neither read again nor asked about.
                if (const PdfRef open = reading.known ? reading.known(name) : nullptr) {
                    // Its page count as it was opened with; read again only if not known.
                    const int pageCount = open->pageCount > 0 ? open->pageCount : static_cast<int>(Pdf::inspect(open->data, open->password).pageSizes.size());
                    if (pageCount > 0) {
                        it = reading.pdfs.insert(name, {open, pageCount});
                    }
                }
            }
            if (it == reading.pdfs.end() && reading.refused.contains(name)) {
                return false;
            }
            // Reading stopped (another piece failed, or Cancel): no password is asked for nothing.
            if (it == reading.pdfs.end() && stop && *stop) {
                return false;
            }
            if (it == reading.pdfs.end()) {
                std::optional<QByteArray> data = reading.entries ? reading.entries(name) : std::nullopt;
                if (!data && reading.inlinePdfs.contains(name)) {
                    data = reading.inlinePdfs.value(name);
                }
                if (!data) {
                    qCDebug(lcDocument) << "Could not open" << source << "because its PDF" << name << "is missing";
                    reading.refused.insert(name);
                    return false;
                }
                // Named by the page it lies under: a document may hold several, and its file
                // name is the same for all (a recovery copy's own, when restoring).
                const QString pdfName = QCoreApplication::translate("Document", "the PDF under page %1").arg(firstPage + static_cast<qsizetype>(loaded.size()));
                const Pdf::OpenedFile opened = Pdf::open(*data, pdfName, reading.prompt);
                if (!opened.source) {
                    qCDebug(lcDocument) << "Could not open" << source << "because its PDF" << name << "is damaged or locked";
                    reading.refused.insert(name);
                    return false;
                }
                // Where it came from before is not known.
                const int pageCount = static_cast<int>(opened.pageSizes.size());
                it = reading.pdfs.insert(name, {makePdfSource(opened.source->data, QString(), opened.source->password, pageCount), pageCount});
            }
            bool ok = false;
            const int pageIndex = attributes.value(QStringLiteral("pdfpage")).toInt(&ok);
            if (!ok || pageIndex < 0 || pageIndex >= it->second) {
                qCDebug(lcDocument) << "Could not open" << source << "because it names page" << pageIndex << "of" << name;
                return false;
            }
            loaded.back().setPdf(it->first, pageIndex);
        }
    }
    if (stroke && reader.attributes().value("", "tool") == u"pen") {
        Stroke newStroke;
        newStroke.fromXml(reader);
        if (newStroke.pressures.size() != newStroke.points.size()) {
            return false;
        }
        loaded.back().appendElement(std::make_unique<Stroke>(std::move(newStroke)));
        strokeCount++;
    }
    if (image) {
        Image newImage(QPointF(0, 0));
        const QXmlStreamAttributes attributes = reader.attributes();
        if (attributes.hasAttribute(QStringLiteral("src"))) {
            // In an entry of the container, since docversion 6.
            // Decoded once however often it is named: the copies share its pixels and data, so
            // that a small file naming one picture many times cannot fill the memory. Decoded
            // outside the lock; a thread that decoded it too keeps the first one's.
            const QString name = attributes.value(QStringLiteral("src")).toString();
            std::optional<Image> known;
            {
                const QMutexLocker lock(&reading.picturesLock);
                if (const auto it = reading.decoded.constFind(name); it != reading.decoded.constEnd()) {
                    known = *it;
                }
            }
            if (!known) {
                const std::optional<QByteArray> data = reading.entries ? reading.entries(name) : std::nullopt;
                if (!data || !newImage.loadFromData(*data)) {
                    qCDebug(lcDocument) << "Could not open" << source << "because its picture" << name << "is missing or damaged";
                    return false;
                }
                const QMutexLocker lock(&reading.picturesLock);
                const auto it = reading.decoded.constFind(name); // decoded by another thread meanwhile
                known = it != reading.decoded.constEnd() ? *it : *reading.decoded.insert(name, newImage);
            }
            newImage.m_image = known->m_image;
            newImage.m_data = known->m_data;
            newImage.readPlacement(attributes);
        } else {
            newImage.fromXml(reader);
        }
        loaded.back().appendElement(newImage.clone());
    }
    if (text) {
        Text newText;
        newText.fromXml(reader);
        // Before docversion 3, text was drawn with the screen's DPI: a font of 12 points was
        // 16 units high on Linux and Windows. It keeps that size now that points are units.
        if (reading.docVersion < 3 && newText.m_font.pointSizeF() > 0) {
            newText.m_font.setPointSizeF(newText.m_font.pointSizeF() * 96.0 / 72.0);
        }
        loaded.back().appendElement(newText.clone());
    }
    return true;
}

// Reads one piece of pages; false if it cannot be read or reading is to stop.
bool readPiece(const XmlPieces::Piece &piece,
               PageReading &reading,
               std::vector<Page> &loaded,
               int &strokeCount,
               const QXmlStreamNamespaceDeclarations &namespaces,
               const std::atomic_bool &stop,
               std::atomic<qint64> &done)
{
    const QByteArray xml = XmlPieces::document(piece, namespaces);
    QXmlStreamReader reader(xml);
    qint64 counted = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (isStart(reader, u"page")) {
            if (stop) {
                return false;
            }
            const qint64 offset = std::min<qint64>(reader.characterOffset(), piece.bytes.size());
            done += offset - counted;
            counted = offset;
            loaded.push_back(pageOf(reader));
            continue;
        }
        if (isStart(reader, u"pdf") || !readPagePart(reader, reading, loaded, piece.firstPage, strokeCount, &stop)) {
            return false;
        }
    }
    done += piece.bytes.size() - counted;
    if (reader.hasError()) {
        qCDebug(lcDocument) << "Could not open" << reading.source << reader.errorString() << "in its page" << piece.firstPage + 1 << "or after";
        return false;
    }
    return true;
}

// The pages of xml read on threads, a piece of pages each: true or false as read, std::nullopt
// where the XML is to be read on one thread (small, or anything a piece cannot be read without).
std::optional<bool>
readOnThreads(const QByteArray &xml, PageReading &reading, std::vector<Page> &loaded, int &strokeCount, bool &fromNewerVersion, LoadProgress *progress)
{
    // PDFs written in the XML (the clipboard's) and PDFs a window has open are for one thread.
    if (!ReadThreads::enabled() || reading.known || xml.contains("<pdf")) {
        return std::nullopt;
    }
    const XmlPieces::Cut cut = XmlPieces::cut(xml, "page", ReadThreads::pieceBytes());
    if (cut.pieces.size() < 2) {
        return std::nullopt;
    }
    // Before the pages the XML declaration, in UTF-8, the root's start tag and elements the reader
    // passes over (its title); after them only the root's end tag. Anything else is left to the
    // reader on one thread.
    QXmlStreamReader head(cut.head.toByteArray());
    QString root;
    QXmlStreamNamespaceDeclarations namespaces;
    while (!head.atEnd()) {
        head.readNext();
        if (head.isStartDocument() && !head.documentEncoding().isEmpty() && head.documentEncoding().compare(u"UTF-8", Qt::CaseInsensitive) != 0) {
            return std::nullopt;
        }
        if (head.isStartElement()) {
            if (root.isEmpty()) {
                if (head.name() != u"QInk" && head.name() != u"MrWriter") {
                    return std::nullopt;
                }
                root = head.name().toString();
                namespaces = head.namespaceDeclarations();
                reading.docVersion = head.attributes().value("docversion").toInt();
            } else if (head.name() == u"background" || head.name() == u"stroke" || head.name() == u"image" || head.name() == u"text") {
                return std::nullopt;
            }
        }
    }
    if (root.isEmpty() || head.error() != QXmlStreamReader::PrematureEndOfDocumentError || cut.tail.trimmed() != QByteArray("</" + root.toLatin1() + '>')) {
        return std::nullopt;
    }
    if (reading.docVersion > DOC_VERSION) {
        fromNewerVersion = true;
        qCWarning(lcDocument) << reading.source << "has document version" << reading.docVersion << "but this build knows" << DOC_VERSION;
    }

    const size_t count = cut.pieces.size();
    std::vector<std::vector<Page>> pages(count);
    std::vector<int> strokes(count, 0);
    std::atomic<qint64> done = 0;
    const qreal total = static_cast<qreal>(xml.size());
    const bool read = ReadThreads::run(
        count,
        [&](size_t i, const std::atomic_bool &stop) {
            return readPiece(cut.pieces[i], reading, pages[i], strokes[i], namespaces, stop, done);
        },
        [&] {
            return static_cast<qreal>(done.load()) / total;
        },
        progress);
    if (!read) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        std::move(pages[i].begin(), pages[i].end(), std::back_inserter(loaded));
        strokeCount += strokes[i];
    }
    return true;
}

}

bool Document::fromQInkXml(const QByteArray &xml,
                           const QString &source,
                           const EntryLookup &entries,
                           const Pdf::PasswordPrompt &prompt,
                           const PdfLookup &known,
                           LoadProgress *progress)
{
    // Read whole before the document changes: a file QInk cannot read leaves it as it was.
    std::vector<Page> loaded;
    int strokeCount = 0;
    bool fromNewerVersion = false;
    PageReading reading(source, entries, prompt, known);

    if (const std::optional<bool> threaded = readOnThreads(xml, reading, loaded, strokeCount, fromNewerVersion, progress)) {
        if (!*threaded) {
            return false;
        }
    } else {
        // Through a device: given the bytes whole, the reader would first make a UTF-16 copy of
        // them all.
        QBuffer device;
        device.setData(xml);
        device.open(QIODevice::ReadOnly);
        QXmlStreamReader reader(&device);
        while (!reader.atEnd()) {
            reader.readNext();
            // The root element: QInk, or MrWriter in files saved before the rename.
            if (isStart(reader, u"QInk") || isStart(reader, u"MrWriter")) {
                QXmlStreamAttributes attributes = reader.attributes();
                reading.docVersion = attributes.value("docversion").toInt();
                if (reading.docVersion > DOC_VERSION) {
                    fromNewerVersion = true;
                    qCWarning(lcDocument) << source << "has document version" << reading.docVersion << "but this build knows" << DOC_VERSION;
                }
                continue;
            }
            if (isStart(reader, u"page")) {
                if (reportAndCheck(progress, readThrough(reader, xml))) {
                    return false;
                }
                loaded.push_back(pageOf(reader));
                continue;
            }
            if (isStart(reader, u"pdf")) {
                const QString name = reader.attributes().value(QStringLiteral("name")).toString();
                const PdfRef open = known ? known(name) : nullptr;
                if (open && open->pageCount > 0) {
                    reader.skipCurrentElement(); // open already, and counted: its bytes are not needed
                } else {
                    reading.inlinePdfs.insert(name, QByteArray::fromBase64(reader.readElementText().toLatin1()));
                }
                continue;
            }
            if (!readPagePart(reader, reading, loaded, 0, strokeCount)) {
                return false;
            }
        }
        if (reader.hasError()) {
            qCDebug(lcDocument) << "Could not open" << source << reader.errorString();
            return false;
        }
    }

    if (loaded.empty()) {
        qCDebug(lcDocument) << "Could not open" << source << "as it has no pages";
        return false;
    }
    if (reportAndCheck(progress, 1.0)) {
        return false;
    }
    qCDebug(lcDocument) << "Loaded" << loaded.size() << "pages and" << strokeCount << "strokes from" << source;

    for (auto &page : loaded) {
        page.clearDirtyRect();
    }
    pages = PageList(std::move(loaded));
    m_fromNewerVersion = fromNewerVersion;
    return true;
}

std::optional<QByteArray> Document::qinkFileData(PdfStorage storage, PdfEntries *beside, LoadProgress *progress) const
{
    PictureEntries pictures;
    PdfEntries pdfs;
    // About as long to write the XML as to compress it.
    if (progress) {
        progress->setPart(0.0, 0.6);
    }
    const QByteArray xml = toQInkXml(&pictures, &pdfs, progress);
    if (xml.isEmpty()) {
        return std::nullopt;
    }
    if (progress) {
        progress->setPart(0.6, 1.0);
    }
    // The mimetype first and stored, so that the file's type shows in its first bytes; pictures
    // stored, as they are compressed already.
    std::vector<Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray(Container::MimeType), false}, {QStringLiteral("document.xml"), xml, true}};
    for (const auto &[name, data] : pictures) {
        entries.push_back({name, data, false});
    }
    // Measured as opening will measure it (SizeLimit): every entry, PDFs beside it too.
    if (progress) {
        SizeLimit::Size size{xml.size(), 0};
        for (const Container::Entry &entry : entries) {
            if (entry.name != u"document.xml") {
                size.other += entry.data.size();
            }
        }
        for (const auto &[name, pdf] : pdfs) {
            size.other += pdf->data.size();
        }
        progress->measured = size;
        if (progress->stopIfTooLargeToOpen && SizeLimit::verdict(size) == SizeLimit::Verdict::Stop) {
            progress->stoppedForSize = true;
            return std::nullopt;
        }
    }
    if (storage == PdfStorage::Beside) {
        if (beside) {
            *beside = std::move(pdfs);
        }
        return Container::build(entries, progress);
    }
    // PDFs as they came, stored: they are compressed already.
    for (const auto &[name, pdf] : pdfs) {
        entries.push_back({name, pdf->data, false});
    }
    return Container::build(entries, progress);
}

bool Document::saveQInk(QString fileName)
{
    const std::optional<QByteArray> archive = qinkFileData();
    if (!archive || !writeFileSafely(fileName, *archive)) {
        return false;
    }
    setDocumentChanged(false);
    setFileName(fileName);
    return true;
}

QByteArray Document::toQInkXml(PictureEntries *pictures, PdfEntries *pdfs, LoadProgress *progress) const
{
    QByteArray uncompressedData;

    QXmlStreamWriter writer(&uncompressedData);

    writer.setAutoFormatting(true);

    writer.writeStartDocument("1.0", false);
    writer.writeStartElement(QStringLiteral("QInk"));
    const QString version = QStringLiteral("%1.%2.%3").arg(MAJOR_VERSION).arg(MINOR_VERSION).arg(PATCH_VERSION);
    writer.writeAttribute(QXmlStreamAttribute("version", version));
    QString docVersion = QString::number(DOC_VERSION);
    writer.writeAttribute(QXmlStreamAttribute("docversion", docVersion));

    writer.writeStartElement("title");
    writer.writeCharacters(QStringLiteral(PRODUCT_NAME " document - see " PRODUCT_URL));
    writer.writeEndElement();

    // Without entries to name, each PDF is written here once, before the pages naming it.
    if (!pdfs) {
        PdfEntries written;
        for (const Page &page : pages) {
            if (page.hasPdf() && written.try_emplace(page.pdf()->entryName, page.pdf()).second) {
                writer.writeStartElement(QStringLiteral("pdf"));
                writer.writeAttribute(QStringLiteral("name"), page.pdf()->entryName);
                writer.writeCharacters(QString::fromLatin1(page.pdf()->data.toBase64()));
                writer.writeEndElement();
            }
        }
    }

    for (size_t i = 0; i < pages.size(); ++i) {
        if (reportAndCheck(progress, static_cast<qreal>(i) / static_cast<qreal>(pages.size()))) {
            return {};
        }
        writer.writeStartElement("page");
        writer.writeAttribute(QXmlStreamAttribute("width", QString::number(pages[i].width())));
        writer.writeAttribute(QXmlStreamAttribute("height", QString::number(pages[i].height())));
        writer.writeEmptyElement("background");
        writer.writeAttribute(QXmlStreamAttribute("type", "solid"));
        writer.writeAttribute(QXmlStreamAttribute("color", QInkDoc::toRGBA(pages[i].backgroundColor().name(QColor::HexArgb))));
        // The paper, with Xournal++'s attributes.
        const PageBackground &paper = pages[i].background();
        writer.writeAttribute(QXmlStreamAttribute("style", paper.styleName()));
        if (const QString config = paper.configString(); !config.isEmpty()) {
            writer.writeAttribute(QXmlStreamAttribute("config", config));
        }
        if (const PdfRef &pdf = pages[i].pdf()) {
            writer.writeAttribute(QStringLiteral("pdf"), pdf->entryName);
            writer.writeAttribute(QStringLiteral("pdfpage"), QString::number(pages[i].pdfPage()));
            if (pdfs) {
                pdfs->try_emplace(pdf->entryName, pdf);
            }
        }
        writer.writeStartElement("layer");

        for (const auto &element : pages[i].elements()) {
            if (const auto *image = dynamic_cast<const Image *>(element.get())) {
                const QString name = image->entryName();
                if (name.isEmpty()) {
                    qCWarning(lcDocument) << "A picture with no pixels is left out";
                    continue;
                }
                if (pictures) {
                    pictures->try_emplace(name, image->fileData());
                    image->toXml(writer, name);
                    continue;
                }
            }
            element->toXml(writer);
        }

        writer.writeEndElement(); // closing "layer"
        writer.writeEndElement(); // closing "page"
    }

    writer.writeEndDocument();

    if (writer.hasError() || reportAndCheck(progress, 1.0)) {
        return QByteArray();
    }
    return uncompressedData;
}

QString Document::docName() const
{
    return QFileInfo(m_file).completeBaseName();
}

QString Document::fileName() const
{
    return m_file.isEmpty() ? QString() : QDir(m_path).filePath(m_file);
}

void Document::setFileName(const QString &fileName)
{
    if (fileName.isEmpty()) {
        m_path.clear();
        m_file.clear();
        return;
    }
    const QFileInfo fileInfo(fileName);
    m_path = fileInfo.absolutePath();
    m_file = fileInfo.fileName();
}

void Document::forgetFileName()
{
    m_file.clear();
}

QString Document::path() const
{
    return m_path;
}

bool Document::isFromNewerVersion() const
{
    return m_fromNewerVersion;
}

bool Document::documentChanged() const
{
    return m_documentChanged;
}

void Document::setDocumentChanged(bool changed)
{
    m_documentChanged = changed;
}

}
