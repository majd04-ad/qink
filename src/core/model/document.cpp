// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/document.h"
#include "core/logging.h"

#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include "core/formats/container.h"
#include "core/formats/gzip.h"
#include "core/formats/numbertext.h"
#include "core/formats/readthreads.h"
#include "core/formats/safewrite.h"
#include "core/formats/sizelimit.h"
#include "core/formats/strokepoints.h"
#include "core/formats/xmlbounds.h"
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
std::optional<QByteArray> readXml(const QString &fileName, SizeLimit::Gate &gate)
{
    const std::optional<QByteArray> content = readFileCounted(fileName, gate);
    return content ? readXmlCounted(*content, gate) : std::nullopt;
}

bool isStart(const QXmlStreamReader &reader, QStringView name)
{
    return reader.tokenType() == QXmlStreamReader::StartElement && reader.name() == name;
}

// Gives page the size of the page element the reader is at. False if it could not be taken as it is.
bool readSize(const QXmlStreamReader &reader, Page &page)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    return page.setSizeFrom(attributes.value(QLatin1String("width")), attributes.value(QLatin1String("height")));
}

// The stroke of a .xoj the reader is at, up to its end; sound is made false if something in it had to
// be put right.
Stroke readXojStroke(QXmlStreamReader &reader, bool &sound)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    Stroke stroke;
    stroke.pattern = QInkDoc::solidLinePattern;
    stroke.color = QInkDoc::stringToColor(attributes.value(QLatin1String("color")).toString());
    // The pen's width, then that of each line between two points.
    bool first = true;
    bool usableWidth = false;
    NumberText::forEach(attributes.value(QLatin1String("width")), [&](std::optional<double> number) {
        if (first) {
            const std::optional<qreal> width = StrokePoints::usableWidth(number);
            usableWidth = width && *width > 0.0;
            stroke.penWidth = usableWidth ? *width : StrokePoints::UsualWidth;
            stroke.pressures.append(StrokePoints::UsualPressure);
            first = false;
        } else {
            // A line is as wide as the mean of its two points' pressures.
            stroke.pressures.append(std::max(0.0, 2 * number.value_or(qQNaN()) / stroke.penWidth - stroke.pressures.last()));
        }
    });
    if (first) {
        stroke.penWidth = StrokePoints::UsualWidth;
    }
    const StrokePoints::Points read = StrokePoints::readPoints(reader.readElementText(QXmlStreamReader::SkipChildElements));
    stroke.points = read.points;
    if (stroke.pressures.size() == 1) {
        stroke.pressures.clear(); // of one width all along: one a point is made up
    }
    const bool pressuresSound = StrokePoints::fitPressures(stroke.pressures, read);
    sound = sound && usableWidth && read.sound && pressuresSound;
    return stroke;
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
    SizeLimit::Gate gate(progress);
    std::optional<QByteArray> xml = readXml(fileName, gate);
    if (!xml || !XmlBounds::accepts(*xml)) {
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
    bool sound = true;
    SizeLimit::ObjectCount count(gate);

    while (!reader.atEnd()) {
        reader.readNext();
        if (isStart(reader, u"page")) {
            if (reportAndCheck(progress, readThrough(reader, *xml))) {
                return false;
            }
            if (!count.addOne()) {
                return false;
            }
            sound &= readSize(reader, loaded.emplace_back());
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
        if (stroke && reader.attributes().value(QLatin1String("tool")) == u"pen") {
            Stroke newStroke = readXojStroke(reader, sound);
            if (!count.addOne()) {
                return false;
            }
            if (!newStroke.points.isEmpty()) {
                loaded.back().appendElement(std::make_unique<Stroke>(std::move(newStroke)));
                strokeCount++;
            }
        }
    }

    if (!count.flush()) {
        return false;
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
    m_fromNewerVersion = false;
    m_hasDamagedPicture = false;
    m_repaired = !sound;
    setDocumentChanged(true);
    return true;
}

bool Document::loadQInk(QString fileName, const Pdf::PasswordPrompt &prompt, LoadProgress *progress)
{
    m_needsNewerVersion = false;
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
        if (reader->contains(QStringLiteral("mimetype")) && reader->read(QStringLiteral("mimetype")).value_or(QByteArray()).trimmed() != Container::MimeType) {
            qCDebug(lcDocument) << fileName << "is a ZIP archive but not a QInk document";
            return false;
        }
        // The other entries copied out, and the archive's bytes freed before the long reading of
        // the pages: on a large document they are half a gigabyte. One that is damaged is missing.
        // Those of a later version are left packed: a save drops them, so the document is known as
        // one that lost something.
        QHash<QString, std::optional<QByteArray>> others;
        bool unknownEntries = false;
        bool damagedPicture = false;
        for (const QString &name : reader->names()) {
            if (!Container::isKnown(name)) {
                qCWarning(lcDocument) << fileName << "has an entry this version does not know:" << name;
                unknownEntries = true;
            } else if (name != u"document.xml" && name != u"mimetype") {
                std::optional<QByteArray> data = reader->read(name);
                damagedPicture |= !data && name.startsWith(u"images/") && !name.endsWith(u'/');
                others.insert(name, std::move(data));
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
                progress,
                &gate)) {
            return false;
        }
        m_fromNewerVersion |= unknownEntries;
        m_hasDamagedPicture = damagedPicture;
    } else {
        const std::optional<QByteArray> xml = readXmlCounted(content, gate);
        if (reportAndCheck(progress, 1.0)) {
            return false;
        }
        if (progress) {
            progress->setPart(0.10, 1.0);
        }
        if (!xml || !fromQInkXml(*xml, fileName, {}, {}, {}, progress, &gate)) {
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
    PageReading(const QString &newSource,
                const EntryLookup &newEntries,
                const Pdf::PasswordPrompt &newPrompt,
                const PdfLookup &newKnown,
                SizeLimit::Gate &newGate)
        : source(newSource)
        , entries(newEntries)
        , prompt(newPrompt)
        , known(newKnown)
        , gate(newGate)
    {
    }
    const QString &source;
    const EntryLookup &entries;
    const Pdf::PasswordPrompt &prompt;
    const PdfLookup &known;
    SizeLimit::Gate &gate; // the pictures' pixels are counted as they are met
    // The root's (readRoot), the same for every thread.
    int docVersion = 0;
    QString namespaceUri; // its elements', and so those of all that is read
    bool fromNewerVersion = false;
    bool needsNewerVersion = false;
    // An element this version does not know was passed over.
    std::atomic_bool passedOver = false;
    // Something could not be used and was put right or left out.
    std::atomic_bool repaired = false;
    // A piece met a PDF written in the XML, which the pages of the others may show.
    std::atomic_bool needsOneThread = false;
    // The pictures named so far (<image src>), by name.
    QMutex picturesLock;
    QHash<QString, Image> decoded;
    QSet<QString> counted; // those whose pixels the gate knows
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

// Whether the reader is at an element of QInk's own of this name: one in the root's namespace.
bool isOwn(const QXmlStreamReader &reader, const PageReading &reading, QStringView name)
{
    return reader.name() == name && reader.namespaceUri() == reading.namespaceUri;
}

// Leaves out the element the reader is at, with all it holds: a later version's, or another
// program's. What it holds is not the document's, however it is named.
void passOver(QXmlStreamReader &reader, PageReading &reading)
{
    if (!reading.passedOver.exchange(true)) {
        qCWarning(lcDocument) << reading.source << "has an element this version does not know:" << reader.qualifiedName();
    }
    reader.skipCurrentElement();
}

// Passes over an element of the root's that is no page.
void readOther(QXmlStreamReader &reader, PageReading &reading)
{
    if (isOwn(reader, reading, u"title")) {
        reader.skipCurrentElement(); // written before docversion 8, always the same words
    } else {
        passOver(reader, reading);
    }
}

// Reads the root's start tag, which the reader is at. False if it is no QInk document's, or one
// that asks for a reader of a higher version.
bool readRoot(const QXmlStreamReader &reader, PageReading &reading)
{
    const bool mrWriter = reader.name() == u"MrWriter"; // before the project was renamed
    if (!mrWriter && reader.name() != u"QInk") {
        qCDebug(lcDocument) << "Could not open" << reading.source << "as its root is" << reader.qualifiedName();
        return false;
    }
    reading.namespaceUri = reader.namespaceUri().toString();
    const QXmlStreamAttributes attributes = reader.attributes();
    // A version that is no whole number is one this version does not know; only MrWriter's files may
    // have none, and are its first.
    const auto version = [&attributes](QLatin1StringView name) -> std::optional<int> {
        bool ok = false;
        const int number = attributes.value(name).toInt(&ok);
        return ok && number >= 0 ? std::optional(number) : std::nullopt;
    };
    const std::optional<int> written = version(QLatin1StringView("docversion"));
    if (written) {
        reading.docVersion = *written;
    } else {
        reading.docVersion = mrWriter && !attributes.hasAttribute(QLatin1StringView("docversion")) ? 0 : DOC_VERSION + 1;
    }
    if (reading.docVersion > DOC_VERSION) {
        reading.fromNewerVersion = true;
        qCWarning(lcDocument) << reading.source << "has document version" << attributes.value(QLatin1StringView("docversion")) << "but this build knows"
                              << DOC_VERSION;
    }
    if (attributes.hasAttribute(QLatin1StringView("readversion")) && version(QLatin1StringView("readversion")).value_or(DOC_VERSION + 1) > DOC_VERSION) {
        reading.needsNewerVersion = true;
        qCWarning(lcDocument) << reading.source << "needs a reader of document version" << attributes.value(QLatin1StringView("readversion"))
                              << "but this build knows" << DOC_VERSION;
        return false;
    }
    return true;
}

// Reads the background the reader is at, up to its end, into page, the document's page
// pageNumber (from 1). False if its PDF cannot be shown.
bool readBackground(QXmlStreamReader &reader, PageReading &reading, Page &page, qsizetype pageNumber, const std::atomic_bool *stop)
{
    const QString &source = reading.source;
    const QXmlStreamAttributes attributes = reader.attributes();
    page.setBackgroundColor(QInkDoc::stringToColor(attributes.value("", "color").toString()));
    // Xournal++'s paper, since docversion 5; plain before.
    page.setBackground(PageBackground::fromXournal(attributes.value("", "style"), attributes.value("", "config")));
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
            const QString pdfName = QCoreApplication::translate("Document", "the PDF under page %1").arg(pageNumber);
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
        page.setPdf(it->first, pageIndex);
    }
    reader.skipCurrentElement();
    return true;
}

// Reads a picture's data into picture, a placeholder if this version cannot show it. False if its
// pixels are more than the user, or the machine, allows; counted is false for data counted already.
bool readPicture(const QByteArray &data, Image &picture, PageReading &reading, bool counted = true)
{
    if (counted && !reading.gate.add({0, 0, Image::pixelBytes(data)})) {
        return false;
    }
    if (!picture.loadFromData(data)) {
        qCWarning(lcDocument) << "A picture of" << data.size() << "bytes in" << reading.source << "cannot be shown";
        picture.keepUnreadable(data);
    }
    return true;
}

// Reads the picture the reader is at, up to its end, onto page. False if reading is to stop.
bool readImage(QXmlStreamReader &reader, PageReading &reading, Page &page)
{
    Image newImage(QPointF(0, 0));
    const QXmlStreamAttributes attributes = reader.attributes();
    if (attributes.hasAttribute(QStringLiteral("src"))) {
        // In an entry of the container, since docversion 6.
        // Decoded once however often it is named: the copies share its pixels and data, so
        // that a small file naming one picture many times cannot fill the memory. Decoded
        // outside the lock; a thread that decoded it too keeps the first one's.
        const QString name = attributes.value(QStringLiteral("src")).toString();
        std::optional<Image> known;
        bool first = false;
        {
            const QMutexLocker lock(&reading.picturesLock);
            if (const auto it = reading.decoded.constFind(name); it != reading.decoded.constEnd()) {
                known = *it;
            } else if (!reading.counted.contains(name)) {
                reading.counted.insert(name);
                first = true;
            }
        }
        if (!known) {
            if (const std::optional<QByteArray> data = reading.entries ? reading.entries(name) : std::nullopt) {
                if (!readPicture(*data, newImage, reading, first)) {
                    return false;
                }
            } else {
                qCWarning(lcDocument) << "The picture" << name << "of" << reading.source << "is missing or damaged";
                newImage.keepMissing(name);
            }
            const QMutexLocker lock(&reading.picturesLock);
            const auto it = reading.decoded.constFind(name); // decoded by another thread meanwhile
            known = it != reading.decoded.constEnd() ? *it : *reading.decoded.insert(name, newImage);
        }
        newImage = *known;
        reader.skipCurrentElement();
    } else {
        // In the XML, before docversion 6 and on the clipboard.
        const QByteArray data = QByteArray::fromBase64(reader.readElementText(QXmlStreamReader::SkipChildElements).toLatin1());
        if (data.isEmpty()) {
            return true; // nothing that could be shown or kept
        }
        if (!readPicture(data, newImage, reading)) {
            return false;
        }
    }
    if (!newImage.readPlacement(attributes)) {
        reading.repaired = true;
    }
    page.appendElement(newImage.clone());
    return true;
}

// Reads the element the reader is at, up to its end, onto page. False if the document cannot be
// read.
bool readElement(QXmlStreamReader &reader, PageReading &reading, Page &page, int &strokeCount, SizeLimit::ObjectCount &count)
{
    if (!count.addOne()) {
        return false;
    }
    if (isOwn(reader, reading, u"stroke")) {
        const QStringView tool = reader.attributes().value(QLatin1String("tool"));
        if (!tool.isEmpty() && tool != u"pen") {
            passOver(reader, reading); // a later version's, which may be no line at all
            return true;
        }
        Stroke newStroke;
        if (!newStroke.fromXml(reader)) {
            reading.repaired = true;
        }
        if (newStroke.points.isEmpty()) {
            return true; // nothing to see or to choose
        }
        page.appendElement(std::make_unique<Stroke>(std::move(newStroke)));
        ++strokeCount;
        return true;
    }
    if (isOwn(reader, reading, u"image")) {
        return readImage(reader, reading, page);
    }
    if (isOwn(reader, reading, u"text")) {
        Text newText;
        if (!newText.fromXml(reader)) {
            reading.repaired = true;
        }
        if (newText.m_text.isEmpty()) {
            return true;
        }
        // Before docversion 3, text was drawn with the screen's DPI: a font of 12 points was
        // 16 units high on Linux and Windows. It keeps that size now that points are units.
        if (reading.docVersion < 3 && newText.m_font.pointSizeF() > 0) {
            newText.m_font.setPointSizeF(newText.m_font.pointSizeF() * 96.0 / 72.0);
        }
        page.appendElement(newText.clone());
        return true;
    }
    passOver(reader, reading);
    return true;
}

// Reads the page the reader is at, up to its end: the document's page pageNumber (from 1). False if
// the document cannot be read.
bool readPage(QXmlStreamReader &reader,
              PageReading &reading,
              std::vector<Page> &loaded,
              qsizetype pageNumber,
              int &strokeCount,
              const std::atomic_bool *stop = nullptr)
{
    Page &page = loaded.emplace_back();
    if (!readSize(reader, page)) {
        reading.repaired = true;
    }
    SizeLimit::ObjectCount count(reading.gate);
    if (!count.addOne()) {
        return false;
    }
    while (reader.readNextStartElement()) {
        if (isOwn(reader, reading, u"background")) {
            if (!readBackground(reader, reading, page, pageNumber, stop)) {
                return false;
            }
        } else if (isOwn(reader, reading, u"layer")) {
            // One a page is written; the elements of several lie over one another in their order.
            while (reader.readNextStartElement()) {
                if (!readElement(reader, reading, page, strokeCount, count)) {
                    return false;
                }
            }
        } else if (!readElement(reader, reading, page, strokeCount, count)) { // or straight in the page
            return false;
        }
    }
    return count.flush();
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
    // Through a device: given the bytes whole, the reader would first make a UTF-16 copy of them all,
    // for every piece read at once.
    QBuffer device;
    device.setData(XmlPieces::document(piece, namespaces));
    device.open(QIODevice::ReadOnly);
    QXmlStreamReader reader(&device);
    qint64 counted = 0;
    reader.readNextStartElement(); // the piece's own root
    while (reader.readNextStartElement()) {
        if (isOwn(reader, reading, u"page")) {
            if (stop) {
                return false;
            }
            const qint64 offset = std::min<qint64>(reader.characterOffset(), piece.bytes.size());
            done += offset - counted;
            counted = offset;
            if (!readPage(reader, reading, loaded, piece.firstPage + static_cast<qsizetype>(loaded.size()) + 1, strokeCount, &stop)) {
                return false;
            }
        } else if (isOwn(reader, reading, u"pdf")) {
            reading.needsOneThread = true;
            return false;
        } else {
            readOther(reader, reading);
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
std::optional<bool> readOnThreads(const QByteArray &xml, PageReading &reading, std::vector<Page> &loaded, int &strokeCount, LoadProgress *progress)
{
    // PDFs written in the XML (the clipboard's) and PDFs a window has open are for one thread.
    if (!ReadThreads::enabled() || reading.known || xml.contains("<pdf")) {
        return std::nullopt;
    }
    const XmlPieces::Cut cut = XmlPieces::cut(xml, "page", ReadThreads::pieceBytes());
    if (cut.pieces.size() < 2) {
        return std::nullopt;
    }
    // Before the pages the XML declaration, in UTF-8, the root's start tag and elements read as on one
    // thread, but no PDF; after them only the root's end tag. Anything else is left to the reader on
    // one thread.
    QXmlStreamReader head(cut.head.toByteArray());
    if (!head.readNextStartElement() || (!head.documentEncoding().isEmpty() && head.documentEncoding().compare(u"UTF-8", Qt::CaseInsensitive) != 0)) {
        return std::nullopt;
    }
    if (!readRoot(head, reading)) {
        return false;
    }
    const QByteArray root = head.qualifiedName().toUtf8();
    const QXmlStreamNamespaceDeclarations namespaces = head.namespaceDeclarations();
    while (head.readNextStartElement()) {
        if (isOwn(head, reading, u"pdf")) {
            return std::nullopt;
        }
        readOther(head, reading);
    }
    if (head.error() != QXmlStreamReader::PrematureEndOfDocumentError || cut.tail.trimmed() != QByteArray("</" + root + '>')) {
        return std::nullopt;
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
    if (reading.needsOneThread) {
        reading.refused.clear(); // perhaps for want of the PDF in the XML
        return std::nullopt;
    }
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
                           LoadProgress *progress,
                           SizeLimit::Gate *gate)
{
    // Not from a file, whose size was decided on as it was read: the XML is all there is.
    std::optional<SizeLimit::Gate> own;
    if (!gate) {
        gate = &own.emplace(progress);
        if (!gate->allow({xml.size(), 0})) {
            return false;
        }
    }
    // Read whole before the document changes: a file QInk cannot read leaves it as it was.
    std::vector<Page> loaded;
    int strokeCount = 0;
    m_needsNewerVersion = false;
    if (!XmlBounds::accepts(xml)) {
        return false;
    }
    PageReading reading(source, entries, prompt, known, *gate);

    if (const std::optional<bool> threaded = readOnThreads(xml, reading, loaded, strokeCount, progress)) {
        if (!*threaded) {
            m_needsNewerVersion = reading.needsNewerVersion;
            return false;
        }
    } else {
        // Through a device: given the bytes whole, the reader would first make a UTF-16 copy of
        // them all.
        QBuffer device;
        device.setData(xml);
        device.open(QIODevice::ReadOnly);
        QXmlStreamReader reader(&device);
        if (reader.readNextStartElement() && !readRoot(reader, reading)) {
            m_needsNewerVersion = reading.needsNewerVersion;
            return false;
        }
        while (reader.readNextStartElement()) {
            if (isOwn(reader, reading, u"page")) {
                if (reportAndCheck(progress, readThrough(reader, xml))
                    || !readPage(reader, reading, loaded, static_cast<qsizetype>(loaded.size()) + 1, strokeCount)) {
                    return false;
                }
            } else if (isOwn(reader, reading, u"pdf")) {
                const QString name = reader.attributes().value(QStringLiteral("name")).toString();
                const PdfRef open = known ? known(name) : nullptr;
                if (open && open->pageCount > 0) {
                    reader.skipCurrentElement(); // open already, and counted: its bytes are not needed
                } else {
                    reading.inlinePdfs.insert(name, QByteArray::fromBase64(reader.readElementText(QXmlStreamReader::SkipChildElements).toLatin1()));
                }
            } else {
                readOther(reader, reading);
            }
        }
        while (!reader.atEnd()) {
            reader.readNext(); // nothing else may follow the root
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
    m_fromNewerVersion = reading.fromNewerVersion || reading.passedOver;
    m_hasDamagedPicture = false;
    m_repaired = reading.repaired;
    return true;
}

namespace
{

// The document's XML in pieces, a page each, so that it need never be held whole.
class XmlMaker
{
public:
    // entries: pictures and PDFs are entries of an archive, only named here; otherwise within.
    XmlMaker(const Document &document, bool entries, LoadProgress *progress)
        : m_document(document)
        , m_entries(entries)
        , m_progress(progress)
    {
        m_buffer.open(QIODevice::WriteOnly);
        m_writer.setDevice(&m_buffer);
        writeHead();
    }

    // The next piece, none after the last; std::nullopt if it failed or was cancelled.
    std::optional<QByteArray> next()
    {
        const size_t count = m_document.pages.size();
        if (m_ended) {
            return QByteArray();
        }
        if (reportAndCheck(m_progress, count == 0 ? 1.0 : static_cast<qreal>(m_page) / static_cast<qreal>(count))) {
            return std::nullopt;
        }
        if (m_page < count) {
            if (!writePage(m_document.pages[m_page++])) {
                return std::nullopt;
            }
        } else {
            m_writer.writeEndDocument();
            m_ended = true;
        }
        if (m_writer.hasError()) {
            return std::nullopt;
        }
        m_buffer.seek(0);
        QByteArray piece = std::exchange(m_buffer.buffer(), {});
        m_size += piece.size();
        return piece;
    }

    bool ended() const
    {
        return m_ended;
    }

    qint64 size() const // of the pieces so far
    {
        return m_size;
    }

private:
    void writeHead()
    {
        m_writer.setAutoFormatting(true);

        m_writer.writeStartDocument("1.0", false);
        m_writer.writeStartElement(QStringLiteral("QInk"));
        const QString version = QStringLiteral("%1.%2.%3").arg(MAJOR_VERSION).arg(MINOR_VERSION).arg(PATCH_VERSION);
        m_writer.writeAttribute(QXmlStreamAttribute("version", version));
        QString docVersion = QString::number(DOC_VERSION);
        m_writer.writeAttribute(QXmlStreamAttribute("docversion", docVersion));
        m_writer.writeAttribute(QStringLiteral("readversion"), QString::number(DOC_READ_VERSION));

        // Without entries to name, each PDF is written here once, before the pages naming it.
        if (!m_entries) {
            PdfEntries written;
            for (const Page &page : m_document.pages) {
                if (page.hasPdf() && written.try_emplace(page.pdf()->entryName, page.pdf()).second) {
                    m_writer.writeStartElement(QStringLiteral("pdf"));
                    m_writer.writeAttribute(QStringLiteral("name"), page.pdf()->entryName);
                    m_writer.writeCharacters(QString::fromLatin1(page.pdf()->data.toBase64()));
                    m_writer.writeEndElement();
                }
            }
        }
    }

    bool writePage(const Page &page)
    {
        m_writer.writeStartElement("page");
        m_writer.writeAttribute(QXmlStreamAttribute("width", QString::number(page.width())));
        m_writer.writeAttribute(QXmlStreamAttribute("height", QString::number(page.height())));
        m_writer.writeEmptyElement("background");
        m_writer.writeAttribute(QXmlStreamAttribute("color", QInkDoc::toRGBA(page.backgroundColor().name(QColor::HexArgb))));
        // The paper, with Xournal++'s attributes.
        const PageBackground &paper = page.background();
        m_writer.writeAttribute(QXmlStreamAttribute("style", paper.styleName()));
        if (const QString config = paper.configString(); !config.isEmpty()) {
            m_writer.writeAttribute(QXmlStreamAttribute("config", config));
        }
        if (const PdfRef &pdf = page.pdf()) {
            m_writer.writeAttribute(QStringLiteral("pdf"), pdf->entryName);
            m_writer.writeAttribute(QStringLiteral("pdfpage"), QString::number(page.pdfPage()));
        }
        m_writer.writeStartElement("layer");

        for (const auto &element : page.elements()) {
            if (const auto *image = dynamic_cast<const Image *>(element.get())) {
                const QString name = image->entryName();
                if (name.isEmpty()) {
                    if (!image->m_image.isNull()) {
                        qCWarning(lcDocument) << "A picture could not be encoded: nothing is written";
                        return false;
                    }
                    continue; // nothing in it
                }
                if (m_entries) {
                    image->toXml(m_writer, name);
                    continue;
                }
            } else if (const auto *stroke = dynamic_cast<const Stroke *>(element.get()); stroke && stroke->points.isEmpty()) {
                continue; // nothing in it, as in a picture above
            }
            element->toXml(m_writer);
        }

        m_writer.writeEndElement(); // closing "layer"
        m_writer.writeEndElement(); // closing "page"
        return true;
    }

    const Document &m_document;
    const bool m_entries;
    LoadProgress *m_progress;
    QBuffer m_buffer;
    QXmlStreamWriter m_writer;
    size_t m_page = 0;
    qint64 m_size = 0;
    bool m_ended = false;
};

}

bool Document::entries(PictureEntries &pictures, PdfEntries &pdfs, qint64 &pixels, LoadProgress *progress) const
{
    size_t at = 0;
    for (const Page &page : pages) {
        if (reportAndCheck(progress, static_cast<qreal>(at++) / static_cast<qreal>(pages.size()))) {
            return false;
        }
        if (page.hasPdf()) {
            pdfs.try_emplace(page.pdf()->entryName, page.pdf());
        }
        for (const auto &element : page.elements()) {
            const auto *image = dynamic_cast<const Image *>(element.get());
            if (!image) {
                continue;
            }
            const QString name = image->entryName();
            if (name.isEmpty() && !image->m_image.isNull()) {
                qCWarning(lcDocument) << "A picture could not be encoded: nothing is written";
                return false;
            }
            // A missing one is only named, as it was: there is no data of it.
            if (const QByteArray data = image->fileData(); !name.isEmpty() && !data.isEmpty() && pictures.try_emplace(name, data).second) {
                pixels += image->m_image.sizeInBytes();
            }
        }
    }
    return true;
}

bool Document::writeQInkFile(QIODevice &out, PdfStorage storage, PdfEntries *beside, LoadProgress *progress) const
{
    PictureEntries pictures;
    PdfEntries pdfs;
    qint64 pixels = 0;
    if (progress) {
        progress->setPart(0.0, 0.05);
    }
    if (!entries(pictures, pdfs, pixels, progress)) {
        return false;
    }
    // Pictures and PDFs only named, as opening will measure them (SizeLimit): PDFs beside it too.
    SizeLimit::Size size{0, qint64(sizeof(Container::MimeType) - 1), pixels, objectBytes()};
    for (const auto &[name, data] : pictures) {
        size.other += data.size();
    }
    for (const auto &[name, pdf] : pdfs) {
        size.other += pdf->data.size();
    }
    if (progress) {
        progress->setPart(0.05, 0.9);
    }
    // Made as the archive is written, and compressed a page at a time: whole, the XML of a long
    // document takes hundreds of megabytes.
    XmlMaker xml(*this, true, progress);
    const auto next = [&]() -> std::optional<QByteArray> {
        std::optional<QByteArray> piece = xml.next();
        if (piece && progress) {
            // It only grows: once it is too large, the rest need not be made to say so.
            size.xml = xml.size();
            progress->measured = size;
            if (progress->stopIfTooLargeToOpen && SizeLimit::verdict(size) == SizeLimit::Verdict::Stop) {
                progress->stoppedForSize = true;
                return std::nullopt;
            }
            if (xml.ended()) {
                progress->setPart(0.9, 1.0);
            }
        }
        return piece;
    };
    // The mimetype first and stored, so that the file's type shows in its first bytes; pictures
    // stored, as they are compressed already.
    std::vector<Container::Entry> entries{{QStringLiteral("mimetype"), QByteArray(Container::MimeType), false},
                                          {QStringLiteral("document.xml"), {}, true, next}};
    for (const auto &[name, data] : pictures) {
        entries.push_back({name, data, false});
    }
    if (storage == PdfStorage::Beside) {
        if (beside) {
            *beside = std::move(pdfs);
        }
    } else {
        // PDFs as they came, stored: they are compressed already.
        for (const auto &[name, pdf] : pdfs) {
            entries.push_back({name, pdf->data, false});
        }
    }
    return Container::write(out, entries, progress);
}

bool Document::saveQInk(QString fileName)
{
    SafeFile file(fileName);
    if (!file.open() || !writeQInkFile(file.device()) || !file.commit()) {
        return false;
    }
    setDocumentChanged(false);
    setFileName(fileName);
    return true;
}

QByteArray Document::toQInkXml() const
{
    XmlMaker pieces(*this, false, nullptr);
    QByteArray xml;
    while (!pieces.ended()) {
        const std::optional<QByteArray> piece = pieces.next();
        if (!piece) {
            return {};
        }
        xml += *piece;
    }
    return xml;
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

void Document::setFromNewerVersion(bool fromNewer)
{
    m_fromNewerVersion = fromNewer;
}

std::vector<size_t> Document::pagesWithUnreadablePictures() const
{
    std::vector<size_t> numbers;
    for (size_t i = 0; i < pages.size(); ++i) {
        const ElementList elements = pages[i].elements();
        if (std::any_of(elements.begin(), elements.end(), [](const auto &element) {
                const auto *image = dynamic_cast<const Image *>(element.get());
                return image && image->isPlaceholder();
            })) {
            numbers.push_back(i + 1);
        }
    }
    return numbers;
}

bool Document::hasDamagedPicture() const
{
    return m_hasDamagedPicture;
}

bool Document::wasRepaired() const
{
    return m_repaired;
}

bool Document::wouldLoseBySaving() const
{
    return m_fromNewerVersion || m_hasDamagedPicture || m_repaired;
}

qint64 Document::objectBytes() const
{
    size_t objects = pages.size();
    for (size_t i = 0; i < pages.size(); ++i) {
        objects += pages[i].elements().size();
    }
    return static_cast<qint64>(objects) * SizeLimit::ObjectBytes;
}

void Document::savedAsOwn()
{
    m_fromNewerVersion = false;
    m_hasDamagedPicture = false;
    m_repaired = false;
}

bool Document::needsNewerVersion() const
{
    return m_needsNewerVersion;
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
