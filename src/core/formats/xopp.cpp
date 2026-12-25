// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/xopp.h"

#include "core/formats/gzip.h"
#include "core/formats/numbertext.h"
#include "core/formats/readthreads.h"
#include "core/formats/safewrite.h"
#include "core/formats/sizelimit.h"
#include "core/formats/strokepoints.h"
#include "core/formats/xmlbounds.h"
#include "core/formats/xmlpieces.h"
#include "core/formats/xmltext.h"
#include "core/formats/xopppictures.h"
#include "core/logging.h"
#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "version.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace QInkDoc
{

namespace
{

// The alpha Xournal++ writes for highlighter strokes, which it draws see-through.
constexpr int highlighterAlpha = 0x7f;

// The file's XML, unpacked if it is gzipped as Xournal++ writes it, its pictures put into pictures
// on the way. Counted against gate as it comes: gzip lists no size to trust.
std::optional<QByteArray> readXml(const QString &fileName, LiftedPictures &pictures, SizeLimit::Gate &gate, LoadProgress *progress)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const qreal size = static_cast<qreal>(std::max<qint64>(file.size(), 1));
    PictureLifter lifter(pictures);
    const bool read = gunzipFile(file, [&](QByteArrayView chunk) {
        lifter.add(chunk);
        if (progress) {
            progress->report(std::min(1.0, static_cast<qreal>(file.pos()) / size));
        }
        return gate.allow({lifter.xmlBytes(), lifter.pictureBytes(), 0, SizeLimit::ObjectBytes * pictures.count()}) && !gate.cancelled();
    });
    return read ? std::optional(lifter.takeXml()) : std::nullopt;
}

// A number from the file; 0 if it is not there or cannot be used.
qreal number(QStringView text, XoppLosses &losses)
{
    const std::optional<double> read = NumberText::read(text);
    if (!read && !text.isEmpty()) {
        losses.insert(XoppLoss::Repaired);
    }
    return read.value_or(0.0);
}

// A color as Xournal++ reads it: #rrggbbaa or one of Xournal's names, always opaque (Xournal++
// keeps no alpha; highlighter strokes are see-through because of their tool).
QColor color(QStringView text)
{
    QColor result = stringToColor(text.toString());
    if (!result.isValid()) {
        result = Qt::black;
    }
    result.setAlpha(255);
    return result;
}

// Page background colors may also be named, with Xournal's paper colors for these names.
QColor backgroundColor(QStringView text)
{
    static const QHash<QString, QColor> paperColors = {
        {QStringLiteral("blue"), QColor(0xa0, 0xe8, 0xff)},
        {QStringLiteral("pink"), QColor(0xff, 0xc0, 0xd4)},
        {QStringLiteral("green"), QColor(0x80, 0xff, 0xc0)},
        {QStringLiteral("orange"), QColor(0xff, 0xc0, 0x80)},
        {QStringLiteral("yellow"), QColor(0xff, 0xff, 0x80)},
    };
    return paperColors.value(text.toString(), color(text));
}

// Xournal++'s named dash styles, in points: the numbers of QInk's named patterns, which are
// multiples of the pen width.
const std::array<std::pair<QLatin1StringView, const QVector<qreal> *>, 3> namedStyles = {{
    {QLatin1StringView("dash"), &dashLinePattern},
    {QLatin1StringView("dashdot"), &dashDotLinePattern},
    {QLatin1StringView("dot"), &dotLinePattern},
}};

// A pattern read from a .xopp is rounded to the millionth of the pen width.
constexpr qreal patternSteps = 1e6;

// Xournal++'s dash lengths are in points, named or not, while QInk's patterns are multiples of the
// pen width: they are divided by it, rounded so that QInk's own patterns, as saveXopp writes them,
// come back exactly.
QVector<qreal> linePattern(QStringView style, qreal penWidth)
{
    if (penWidth <= 0) {
        return solidLinePattern;
    }
    QVector<qreal> pattern;
    const auto add = [&pattern, penWidth](qreal length) {
        pattern.append(std::round(length / penWidth * patternSteps) / patternSteps);
    };
    for (const auto &[name, lengths] : namedStyles) {
        if (style == name) {
            std::for_each(lengths->cbegin(), lengths->cend(), add);
            return linePatternOf(pattern);
        }
    }
    if (style.startsWith(u"cust:")) {
        NumberText::forEach(style.mid(5), [&add](std::optional<double> length) {
            add(length.value_or(-1.0)); // no length: the line is solid
        });
        return linePatternOf(pattern);
    }
    return solidLinePattern;
}

// The words Pango has for weights, without their hyphens and in lower case, as it compares them.
// The first of a weight is the one written.
struct WeightName {
    const char *read;
    const char *written;
    int weight;
};
constexpr std::array<WeightName, 21> weightNames = {{
    {"thin", "Thin", 100},
    {"ultralight", "Ultra-Light", 200},
    {"extralight", nullptr, 200},
    {"light", "Light", 300},
    {"semilight", "Semi-Light", 350},
    {"demilight", nullptr, 350},
    {"book", "Book", 380},
    {"regular", "", 400},
    {"normal", nullptr, 400},
    {"medium", "Medium", 500},
    {"semibold", "Semi-Bold", 600},
    {"demibold", nullptr, 600},
    {"bold", "Bold", 700},
    {"ultrabold", "Ultra-Bold", 800},
    {"extrabold", nullptr, 800},
    {"heavy", "Heavy", 900},
    {"black", nullptr, 900},
    {"ultraheavy", "Ultra-Heavy", 1000},
    {"extraheavy", nullptr, 1000},
    {"ultrablack", nullptr, 1000},
    {"extrablack", nullptr, 1000},
}};

std::optional<int> weightNamed(const QString &word)
{
    const QString plain = QString(word).remove(u'-').toLower();
    const auto found = std::find_if(weightNames.begin(), weightNames.end(), [&plain](const WeightName &name) {
        return plain == QLatin1StringView(name.read);
    });
    return found == weightNames.end() ? std::nullopt : std::make_optional(found->weight);
}

bool isSlanted(const QString &word)
{
    return word.compare(u"Italic", Qt::CaseInsensitive) == 0 || word.compare(u"Oblique", Qt::CaseInsensitive) == 0;
}

// A Pango font name: the family, then style words such as "Bold Italic". A comma ends a family
// whose own last word could be taken for one of them.
QFont font(QStringView name, qreal size)
{
    QStringList words = name.toString().split(u' ', Qt::SkipEmptyParts);
    int weight = QFont::Normal;
    bool italic = false;
    while (words.size() > 1) {
        const QString &word = words.last();
        if (const std::optional<int> named = weightNamed(word)) {
            weight = *named == QFont::Normal ? weight : *named;
        } else if (isSlanted(word)) {
            italic = true;
        } else {
            break;
        }
        words.removeLast();
    }
    QFont result(words.isEmpty() ? QStringLiteral("Sans") : words.join(u' ')); // which drops the comma
    result.setPointSizeF(size > 0 ? size : 12.0);
    result.setWeight(static_cast<QFont::Weight>(weight));
    result.setItalic(italic);
    return result;
}

void readStroke(QXmlStreamReader &reader, Page &page, XoppLosses &losses)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    const bool highlighter = attributes.value(QLatin1String("tool")) == u"highlighter";
    if (!attributes.value(QLatin1String("fn")).isEmpty()) {
        losses.insert(XoppLoss::Audio);
    }

    QList<std::optional<double>> widths;
    NumberText::forEach(attributes.value(QLatin1String("width")), [&widths](std::optional<double> width) {
        widths.append(width);
    });
    const StrokePoints::Points read = StrokePoints::readPoints(reader.readElementText());
    // Xournal++ refuses strokes of fewer than two points.
    if (widths.isEmpty() || read.points.size() < 2) {
        if (!read.sound) {
            losses.insert(XoppLoss::Repaired);
        }
        return;
    }

    Stroke stroke;
    stroke.points = read.points;
    const std::optional<qreal> penWidth = StrokePoints::usableWidth(widths.first());
    stroke.penWidth = penWidth.value_or(StrokePoints::UsualWidth);
    stroke.color = color(attributes.value(QLatin1String("color")));
    if (highlighter) {
        stroke.color.setAlpha(highlighterAlpha);
    }
    const QStringView cap = attributes.value(QLatin1String("capStyle"));
    stroke.capStyle = cap == u"butt" ? Qt::FlatCap : cap == u"square" ? Qt::SquareCap : Qt::RoundCap;
    bool filled = false;
    const int fill = attributes.value(QLatin1String("fill")).toInt(&filled);
    if (filled && fill >= 0) {
        // A filled highlighter stroke is one shape, line and fill, as see-through as the fill.
        if (highlighter) {
            stroke.color.setAlpha(std::min(fill, 255));
            stroke.fill = 255;
        } else {
            stroke.fill = std::min(fill, 255);
        }
    }
    stroke.pattern = linePattern(attributes.value(QLatin1String("style")), stroke.penWidth);

    // With pressure, the pen width is followed by the width at every point but the last. QInk
    // keeps pressures relative to the pen width; the last point keeps the one before it. Xournal++
    // drops pressures that do not match the points.
    if (widths.size() == read.listed && stroke.penWidth > 0) {
        stroke.pressures.reserve(read.listed);
        for (qsizetype i = 1; i < read.listed; ++i) {
            stroke.pressures.append(widths.at(i).value_or(qQNaN()) / stroke.penWidth);
        }
        stroke.pressures.append(stroke.pressures.last());
    }
    const bool pressuresSound = StrokePoints::fitPressures(stroke.pressures, read);
    if (!penWidth || !read.sound || !pressuresSound) {
        losses.insert(XoppLoss::Repaired);
    }
    page.appendElement(stroke.clone());
}

void readText(QXmlStreamReader &reader, Page &page, XoppLosses &losses)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    if (!attributes.value(QLatin1String("fn")).isEmpty()) {
        losses.insert(XoppLoss::Audio);
    }
    Text text;
    text.m_font = font(attributes.value(QLatin1String("font")), number(attributes.value(QLatin1String("size")), losses));
    text.m_color = color(attributes.value(QLatin1String("color")));
    text.m_transform = QTransform::fromTranslate(number(attributes.value(QLatin1String("x")), losses), number(attributes.value(QLatin1String("y")), losses));
    text.m_text = reader.readElementText();
    // Xournal++ does not keep empty text either.
    if (!text.m_text.isEmpty()) {
        page.appendElement(text.clone());
    }
}

// An image, or a LaTeX formula stored as a picture, filling the box given by its attributes.
// False if its pixels are more than the user, or the machine, allows.
bool readImage(QXmlStreamReader &reader, Page &page, XoppLosses &losses, LiftedPictures &pictures, SizeLimit::Gate &gate, bool latex)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    const QRectF box(QPointF(number(attributes.value(QLatin1String("left")), losses), number(attributes.value(QLatin1String("top")), losses)),
                     QPointF(number(attributes.value(QLatin1String("right")), losses), number(attributes.value(QLatin1String("bottom")), losses)));
    const QString text = reader.readElementText();
    // A box without an area would make an image that can be neither seen nor chosen.
    const bool empty = box.width() == 0 || box.height() == 0;
    Image image(box.topLeft());
    Image::Loaded loaded = Image::Loaded::No;
    if (pictures.data(text)) {
        if (!empty) {
            const LiftedPictures::Shown *shown = pictures.shown(text, gate);
            if (!shown) {
                return false;
            }
            image = shown->image; // the same pixels for all its showings
            loaded = shown->loaded;
        }
    } else { // left in the XML by PictureLifter
        const QByteArray data = QByteArray::fromBase64(text.toLatin1());
        if (!gate.add({0, 0, Image::pixelBytes(data)})) {
            return false;
        }
        loaded = empty ? Image::Loaded::No : image.loadFitted(data);
    }
    if (loaded == Image::Loaded::No) {
        losses.insert(latex ? XoppLoss::LatexLeftOut : XoppLoss::ImageLeftOut);
        return true;
    }
    if (loaded == Image::Loaded::MadeSmaller) {
        losses.insert(XoppLoss::ImageMadeSmaller);
    }
    if (latex) {
        losses.insert(XoppLoss::LatexPicture);
    }
    const QImage &picture = image.m_image;
    image.m_transform = QTransform(box.width() / picture.width(), 0, 0, box.height() / picture.height(), box.left(), box.top());
    page.appendElement(image.clone());
    return true;
}

// The PDF a document's pages are drawn on: named by the first PDF page, as Xournal++ writes it.
struct PdfBackgrounds {
    QString domain; // absolute (a path) or attach (beside the file)
    QString fileName;
    bool named = false;
    std::vector<std::pair<size_t, int>> pages; // page, and its PDF page counted from 0
};

// A page number as Xournal++ reads it (strtol): its leading digits, as in "2ll".
int pageNumber(QStringView text)
{
    static const QRegularExpression leading(QStringLiteral(R"(^\s*([+-]?\d+))"));
    const QRegularExpressionMatch match = leading.matchView(text);
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

void readBackground(QXmlStreamReader &reader, Page &page, size_t pageIndex, XoppLosses &losses, PdfBackgrounds &pdfs)
{
    const QXmlStreamAttributes attributes = reader.attributes();
    const QStringView type = attributes.value(QLatin1String("type"));
    if (type == u"pdf") {
        if (!pdfs.named) {
            pdfs.named = true;
            pdfs.domain = attributes.value(QLatin1String("domain")).toString();
            pdfs.fileName = attributes.value(QLatin1String("filename")).toString();
        }
        pdfs.pages.emplace_back(pageIndex, pageNumber(attributes.value(QLatin1String("pageno"))) - 1);
    } else if (type == u"pixmap") {
        losses.insert(XoppLoss::ImageBackground);
    } else {
        page.setBackgroundColor(backgroundColor(attributes.value(QLatin1String("color"))));
        page.setBackground(PageBackground::fromXournal(attributes.value(QLatin1String("style")), attributes.value(QLatin1String("config"))));
    }
    reader.skipCurrentElement();
}

// Reads a page onto pages, whose first is the file's page firstPage (counted from 0); false if
// reading is to stop.
bool readPage(QXmlStreamReader &reader,
              std::vector<Page> &pages,
              size_t firstPage,
              XoppLosses &losses,
              PdfBackgrounds &pdfs,
              LiftedPictures &pictures,
              SizeLimit::Gate &gate)
{
    Page page;
    if (!page.setSizeFrom(reader.attributes().value(QLatin1String("width")), reader.attributes().value(QLatin1String("height")))) {
        losses.insert(XoppLoss::Repaired);
    }
    SizeLimit::ObjectCount count(gate);
    if (!count.addOne()) {
        return false;
    }

    int layersWithElements = 0;
    while (reader.readNextStartElement()) {
        if (reader.name() == u"background") {
            readBackground(reader, page, firstPage + pages.size(), losses, pdfs);
        } else if (reader.name() == u"layer") {
            // Layers are stacked bottom first; merged, their elements keep that order.
            const size_t before = page.elements().size();
            while (reader.readNextStartElement()) {
                if (!count.addOne()) {
                    return false;
                }
                if (reader.name() == u"stroke") {
                    readStroke(reader, page, losses);
                } else if (reader.name() == u"text") {
                    readText(reader, page, losses);
                } else if (reader.name() == u"image" || reader.name() == u"teximage") {
                    if (!readImage(reader, page, losses, pictures, gate, reader.name() == u"teximage")) {
                        return false;
                    }
                } else {
                    reader.skipCurrentElement();
                }
            }
            if (page.elements().size() > before) {
                ++layersWithElements;
            }
        } else {
            reader.skipCurrentElement();
        }
    }
    if (layersWithElements > 1) {
        losses.insert(XoppLoss::MergedLayers);
    }
    page.clearDirtyRect();
    pages.push_back(std::move(page));
    return count.flush();
}

// What one piece of pages holds.
struct XoppPiece {
    std::vector<Page> pages;
    XoppLosses losses;
    PdfBackgrounds pdfs;
};

// Reads one piece of pages; false if it cannot be read or reading is to stop.
// Its PDF pages are counted from its own first page.
bool readXoppPiece(const XmlPieces::Piece &piece,
                   const QXmlStreamNamespaceDeclarations &namespaces,
                   XoppPiece &read,
                   LiftedPictures &pictures,
                   SizeLimit::Gate &gate,
                   const std::atomic_bool &stop,
                   std::atomic<qint64> &done)
{
    // Through a device: given the bytes whole, the reader would first make a UTF-16 copy of them all,
    // for every piece read at once.
    QBuffer device;
    device.setData(XmlPieces::document(piece, namespaces));
    device.open(QIODevice::ReadOnly);
    QXmlStreamReader reader(&device);
    reader.readNextStartElement();
    qint64 counted = 0;
    while (reader.readNextStartElement()) {
        if (reader.name() != u"page") {
            reader.skipCurrentElement();
            continue;
        }
        if (stop) {
            return false;
        }
        const qint64 offset = std::min<qint64>(reader.characterOffset(), piece.bytes.size());
        done += offset - counted;
        counted = offset;
        if (!readPage(reader, read.pages, 0, read.losses, read.pdfs, pictures, gate)) {
            return false;
        }
    }
    done += piece.bytes.size() - counted;
    if (reader.hasError()) {
        qCDebug(lcDocument) << "Could not import a page from" << piece.firstPage + 1 << "on:" << reader.errorString();
        return false;
    }
    return true;
}

// The pages of xml read on threads, a piece of pages each, onto pages, losses and pdfs: true or
// false as read, std::nullopt where the XML is to be read on one thread (small, or unusual).
std::optional<bool> importOnThreads(const QByteArray &xml,
                                    std::vector<Page> &pages,
                                    XoppLosses &losses,
                                    PdfBackgrounds &pdfs,
                                    LiftedPictures &pictures,
                                    SizeLimit::Gate &gate,
                                    LoadProgress *progress)
{
    if (!ReadThreads::enabled()) {
        return std::nullopt;
    }
    const XmlPieces::Cut cut = XmlPieces::cut(xml, "page", pieceBytesWithoutPictures(ReadThreads::pieceBytes(), xml.size(), pictures.bytes()));
    if (cut.pieces.size() < 2) {
        return std::nullopt;
    }
    // Before the pages the XML declaration, in UTF-8, the root's start tag and what the reader
    // passes over (its title and preview); after them only the root's end tag. Anything else is
    // left to the reader on one thread.
    QXmlStreamReader head(cut.head.toByteArray());
    bool root = false;
    QXmlStreamNamespaceDeclarations namespaces;
    while (!head.atEnd()) {
        head.readNext();
        if (head.isStartDocument() && !head.documentEncoding().isEmpty() && head.documentEncoding().compare(u"UTF-8", Qt::CaseInsensitive) != 0) {
            return std::nullopt;
        }
        if (head.isStartElement() && !root) {
            if (head.name() != u"xournal") {
                return std::nullopt;
            }
            root = true;
            namespaces = head.namespaceDeclarations();
        }
    }
    if (!root || head.error() != QXmlStreamReader::PrematureEndOfDocumentError || cut.tail.trimmed() != QByteArrayView("</xournal>")) {
        return std::nullopt;
    }

    std::vector<XoppPiece> read(cut.pieces.size());
    std::atomic<qint64> done = 0;
    const qreal total = static_cast<qreal>(xml.size());
    const bool all = ReadThreads::run(
        read.size(),
        [&](size_t i, const std::atomic_bool &stop) {
            return readXoppPiece(cut.pieces[i], namespaces, read[i], pictures, gate, stop, done);
        },
        [&] {
            return static_cast<qreal>(done.load()) / total;
        },
        progress);
    if (!all) {
        return false;
    }
    // Joined in order: the PDF is the one the first PDF page names, as on one thread.
    for (XoppPiece &piece : read) {
        const size_t before = pages.size();
        for (const auto &[pageIndex, pdfPage] : piece.pdfs.pages) {
            pdfs.pages.emplace_back(before + pageIndex, pdfPage);
        }
        std::move(piece.pages.begin(), piece.pages.end(), std::back_inserter(pages));
        losses.insert(piece.losses.begin(), piece.losses.end());
        if (!pdfs.named && piece.pdfs.named) {
            pdfs.named = true;
            pdfs.domain = piece.pdfs.domain;
            pdfs.fileName = piece.pdfs.fileName;
        }
    }
    return true;
}

// A place the PDF of a .xopp may be.
struct PdfCandidate {
    QString path;
    bool elsewhere; // not in the .xopp's folder nor below it: only the user can say it may be taken
};

// Whether path is on another computer: only looking for it would send this one's name and login
// there, on Windows.
bool isOnNetwork(const QString &path)
{
    return path.startsWith(u"//") || path.startsWith(u"\\\\");
}

// Whether path is in folder or below it, links followed.
bool isWithin(const QString &path, const QString &folder)
{
    const QString file = QFileInfo(path).canonicalFilePath(); // empty if there is none
    QString inside = QFileInfo(folder).canonicalFilePath();
    if (!inside.endsWith(u'/')) {
        inside += u'/';
    }
    return !file.isEmpty() && file.startsWith(inside);
}

// Where to look for the PDF a .xopp names: where it names it (attached: beside it, as
// <file>.<name>), then beside it under the PDF's own name, as when both came from another computer.
QList<PdfCandidate> pdfCandidates(const QString &xopp, const PdfBackgrounds &pdfs)
{
    const QString folder = QFileInfo(xopp).absolutePath();
    const QString name = QDir::fromNativeSeparators(pdfs.fileName);
    const QString beside = folder + QLatin1Char('/') + QFileInfo(name).fileName();
    const QString named = pdfs.domain == u"attach" ? xopp + QLatin1Char('.') + name : QFileInfo(name).isRelative() ? folder + QLatin1Char('/') + name : name;
    QList<PdfCandidate> candidates;
    const QStringList paths = named == beside ? QStringList{named} : QStringList{named, beside};
    for (const QString &path : paths) {
        if (isOnNetwork(path) && !path.startsWith(folder + QLatin1Char('/'))) {
            candidates.append({path, true}); // not even looked for
        } else if (QFileInfo(path).isFile()) {
            const bool elsewhere = !isWithin(path, folder);
            candidates.append({elsewhere ? QFileInfo(path).canonicalFilePath() : path, elsewhere}); // the file itself, not a link to it
        }
    }
    return candidates;
}

// Puts the PDF under the pages drawn on it; pages whose PDF is not found, cannot be read or lacks
// their page stay blank (a loss of either kind). One outside the .xopp's folder is taken only if the
// user says so: it goes into the document, whole, and a file from somebody else may name any PDF of
// the user's. False if the user cancelled its password, or it is more than gate allows.
bool placePdf(Document &imported,
              const QString &xopp,
              const PdfBackgrounds &pdfs,
              XoppLosses &losses,
              const Pdf::PasswordPrompt &prompt,
              SizeLimit::Gate &gate,
              LoadProgress *progress)
{
    if (pdfs.pages.empty()) {
        return true;
    }
    Pdf::OpenedFile opened;
    bool found = false; // a file is where the PDF should be
    bool declined = false;
    if (pdfs.named && !pdfs.fileName.isEmpty()) {
        const QList<PdfCandidate> candidates = pdfCandidates(xopp, pdfs);
        for (const PdfCandidate &candidate : candidates) {
            if (candidate.elsewhere && !(progress && progress->askToUsePdf && progress->askToUsePdf(candidate.path))) {
                if (progress && progress->cancelled()) {
                    return false;
                }
                declined = true;
                continue;
            }
            const QFileInfo info(candidate.path);
            if (!info.isFile()) {
                continue;
            }
            found = true;
            // Where it is really opened: nothing the file says keeps it from being counted.
            if (!gate.add({0, info.size(), 0})) {
                return false;
            }
            opened = Pdf::openFile(candidate.path, prompt, progress);
            if (opened.cancelled) {
                return false;
            }
            if (opened.source) {
                break;
            }
        }
    }
    for (const auto &[pageIndex, pdfPage] : pdfs.pages) {
        Q_ASSERT(pageIndex < imported.pages.size());
        if (pageIndex >= imported.pages.size()) {
            continue;
        }
        if (opened.source && pdfPage >= 0 && pdfPage < int(opened.pageSizes.size())) {
            imported.pages.edit(pageIndex).setPdf(opened.source, pdfPage);
        } else {
            losses.insert(found ? XoppLoss::PdfUnreadable : declined ? XoppLoss::PdfNotTaken : XoppLoss::PdfBackground);
        }
    }
    return true;
}

// A number as Xournal++ reads it: a dot for decimals, no exponent for page coordinates.
QString decimal(qreal value)
{
    return QString::fromLatin1(NumberText::of(value, 10));
}

// Numbers as decimal() writes them, separated by spaces, for a list of at most count numbers.
class Numbers
{
public:
    explicit Numbers(qsizetype count)
    {
        m_text.resize(count * (NumberText::MaxLength + 1));
        m_end = m_text.data();
    }
    Numbers(const Numbers &) = delete; // m_end points into m_text
    Numbers &operator=(const Numbers &) = delete;
    void add(qreal value)
    {
        if (m_end != m_text.constData()) {
            *m_end++ = ' ';
        }
        m_end = NumberText::write(m_end, value, 10);
    }
    QLatin1StringView text() const
    {
        return QLatin1StringView(m_text.constData(), m_end - m_text.constData());
    }

private:
    QByteArray m_text;
    char *m_end;
};

// #rrggbbaa.
QString colorName(const QColor &color, int alpha)
{
    return color.name(QColor::HexRgb) + QStringLiteral("%1").arg(alpha, 2, 16, QLatin1Char('0'));
}

// QInk's patterns are multiples of the pen width, Xournal++'s dash lengths are in points: a pattern
// keeps its look as a custom style of its lengths, or as Xournal++'s named style of those lengths
// (QInk's named patterns with a pen of 1 point).
QString styleName(const QVector<qreal> &pattern, qreal penWidth)
{
    for (const auto &[name, lengths] : namedStyles) {
        // As far apart as rounding a pattern read brings them.
        if (std::equal(pattern.cbegin(), pattern.cend(), lengths->cbegin(), lengths->cend(), [penWidth](qreal dash, qreal length) {
                return std::abs(dash * penWidth - length) <= penWidth / patternSteps;
            })) {
            return name;
        }
    }
    QStringList dashes;
    for (const qreal dash : pattern) {
        dashes.append(decimal(dash * penWidth));
    }
    return QStringLiteral("cust: ") + dashes.join(u' ');
}

// A font as Pango names it, which font() reads. What it has no words for is told.
QString fontName(const QFont &font, XoppLosses &losses)
{
    QString name = font.family();
    const QString lastWord = name.section(u' ', -1);
    if (name.contains(u' ') && (weightNamed(lastWord) || isSlanted(lastWord) || lastWord.front().isDigit())) {
        name += u','; // the family's own: neither a style nor a size
    }
    const WeightName *nearest = nullptr;
    for (const WeightName &weight : weightNames) {
        if (weight.written && (!nearest || std::abs(weight.weight - font.weight()) < std::abs(nearest->weight - font.weight()))) {
            nearest = &weight;
        }
    }
    if (*nearest->written) {
        name += u' ' + QLatin1StringView(nearest->written);
    }
    if (font.italic()) {
        name += QStringLiteral(" Italic");
    }
    const bool stretched = font.stretch() != QFont::AnyStretch && font.stretch() != QFont::Unstretched;
    if (nearest->weight != font.weight() || font.underline() || font.strikeOut() || stretched) {
        losses.insert(XoppLoss::TextStyle);
    }
    return name;
}

void writeStroke(QXmlStreamWriter &writer, const Stroke &stroke, XoppLosses &losses)
{
    if (stroke.points.isEmpty()) {
        return;
    }
    // A see-through stroke is a highlighter stroke to Xournal++, which keeps no other see-through
    // colors.
    const bool seeThrough = stroke.color.alpha() < 255;
    // Filled, all of it is as see-through as its fill.
    if (seeThrough && (stroke.fill >= 0 ? stroke.fill != 255 : stroke.color.alpha() != highlighterAlpha)) {
        losses.insert(XoppLoss::SeeThroughColor);
    }
    QPolygonF points = stroke.points;
    QVector<qreal> pressures = stroke.pressures;
    pressures.resize(points.size(), pressures.isEmpty() ? 1.0 : pressures.last());
    // Xournal++ refuses strokes of fewer than two points: a dot is two points in one place.
    if (points.size() == 1) {
        points.append(points.first());
        pressures.append(pressures.first());
    }

    // The pen width, then, with pressure, the width at every point but the last. Xournal++ drops
    // points of width 0, as where the pen lands without pressure: they get a tiny width instead.
    const qreal minimumWidth = stroke.penWidth / 1000;
    const auto width = [&](qreal pressure) {
        return std::max(stroke.penWidth * pressure, minimumWidth);
    };
    Numbers widths(pressures.size());
    if (std::all_of(pressures.cbegin(), pressures.cend(), [&](qreal p) {
            return p == pressures.first();
        })) {
        widths.add(width(pressures.first()));
    } else {
        widths.add(stroke.penWidth);
        for (qsizetype i = 0; i + 1 < pressures.size(); ++i) {
            widths.add(width(pressures.at(i)));
        }
    }

    writer.writeStartElement(QStringLiteral("stroke"));
    writer.writeAttribute(QStringLiteral("tool"), seeThrough ? QStringLiteral("highlighter") : QStringLiteral("pen"));
    writer.writeAttribute(QStringLiteral("color"), colorName(stroke.color, seeThrough ? highlighterAlpha : 255));
    writer.writeAttribute(QStringLiteral("width"), widths.text());
    writer.writeAttribute(QStringLiteral("capStyle"),
                          stroke.capStyle == Qt::FlatCap         ? QStringLiteral("butt")
                              : stroke.capStyle == Qt::SquareCap ? QStringLiteral("square")
                                                                 : QStringLiteral("round"));
    // A filled highlighter stroke's fill is how see-through all of it is.
    if (stroke.fill >= 0) {
        const int fill = seeThrough ? qRound(stroke.color.alpha() * stroke.fill / 255.0) : stroke.fill;
        writer.writeAttribute(QStringLiteral("fill"), QString::number(fill));
    }
    if (!stroke.pattern.isEmpty() && stroke.pattern != solidLinePattern) {
        writer.writeAttribute(QStringLiteral("style"), styleName(stroke.pattern, stroke.penWidth));
    }
    Numbers coordinates(points.size() * 2);
    for (const QPointF &point : points) {
        coordinates.add(point.x());
        coordinates.add(point.y());
    }
    writer.writeCharacters(coordinates.text());
    writer.writeEndElement();
}

void writeText(QXmlStreamWriter &writer, const Text &text, XoppLosses &losses)
{
    const QString content = XmlText::cleaned(text.m_text);
    if (content.isEmpty()) {
        return;
    }
    // Xournal++ 1.3 places text upright at a point. Text that is only enlarged or shrunk keeps its
    // look as a larger or smaller font; turned or stretched text is saved upright.
    const QTransform &transform = text.m_transform;
    qreal scale = transform.m11();
    if (!(transform.m12() == 0 && transform.m21() == 0 && transform.m11() == transform.m22() && transform.m11() > 0)) {
        scale = std::sqrt(std::abs(transform.determinant()));
        losses.insert(XoppLoss::UprightText);
    }
    const QPointF position = transform.map(QPointF(0, 0));
    if (text.m_color.alpha() < 255) {
        losses.insert(XoppLoss::SeeThroughColor);
    }
    const qreal pointSize = text.m_font.pointSizeF() > 0 ? text.m_font.pointSizeF() : text.m_font.pixelSize(); // pixels are page units too

    writer.writeStartElement(QStringLiteral("text"));
    writer.writeAttribute(QStringLiteral("font"), fontName(text.m_font, losses));
    writer.writeAttribute(QStringLiteral("size"), decimal(pointSize * scale));
    writer.writeAttribute(QStringLiteral("x"), decimal(position.x()));
    writer.writeAttribute(QStringLiteral("y"), decimal(position.y()));
    writer.writeAttribute(QStringLiteral("color"), colorName(text.m_color, 255));
    writer.writeCharacters(content);
    writer.writeEndElement();
}

// A picture as a .xopp holds it.
struct Png {
    QByteArray base64; // empty if it could not be made
    qint64 bytes = 0; // the file it stands for
    qint64 pixels = 0; // read again
    QByteArray hash; // of that file
};

Png pngOf(const QImage &image)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return {png.toBase64(), png.size(), Image::pixelBytes(png), QCryptographicHash::hash(png, QCryptographicHash::Sha256)};
}

bool isUpright(const QTransform &transform)
{
    return transform.m12() == 0 && transform.m21() == 0 && transform.m11() > 0 && transform.m22() > 0;
}

// How a turned, flipped or stretched picture is drawn for Xournal++ 1.3, which fills an upright
// box with an image: a picture of how it looks, with as many pixels per point as it has. A narrow
// strip turned lies in a box many times its own size, where that would take hundreds of times its
// pixels: then no more than a few times as many, or as show it sharp on a page seen whole.
struct Drawing {
    QSize size;
    QTransform transform; // from the picture's pixels to the drawing's
};

Drawing drawingOf(const Image &image)
{
    const QTransform &transform = image.m_transform;
    const QRectF box = transform.mapRect(QRectF(image.m_image.rect()));
    constexpr qreal MostTimes = 4.0; // a square turned by 45 degrees takes 2
    constexpr qreal SharpPixels = 1 << 20;
    const qreal own = qreal(image.m_image.width()) * image.m_image.height();
    const qreal area = box.width() * box.height();
    const qreal wanted = area / std::abs(transform.determinant());
    if (!std::isfinite(wanted) || area <= 0) {
        return {}; // squeezed to nothing
    }
    const qreal scale = std::sqrt(std::min(wanted, std::max(MostTimes * own, SharpPixels)) / area);
    const auto pixels = [scale](qreal side) {
        return std::clamp(qCeil(std::min(side * scale, qreal(Image::MaxSide))), 1, Image::MaxSide);
    };
    // Within what a document holds, and so what QInk reads again.
    const QSize size = Image::fittedSize(QSize(pixels(box.width()), pixels(box.height())));
    return {size,
            transform * QTransform::fromTranslate(-box.left(), -box.top()) * QTransform::fromScale(size.width() / box.width(), size.height() / box.height())};
}

// What a picture's PNG depends on: the picture, and for one not upright, its drawing exactly. Where
// it is shown changes the drawing only by rounding, so places that round alike share it.
using Look = QPair<qint64, QString>;

Look lookOf(const Image &image)
{
    if (isUpright(image.m_transform)) {
        return {image.m_image.cacheKey(), QString()};
    }
    const Drawing drawing = drawingOf(image);
    const QTransform &t = drawing.transform;
    QString look = QStringLiteral("%1 %2").arg(drawing.size.width()).arg(drawing.size.height());
    for (const qreal value : {t.m11(), t.m12(), t.m13(), t.m21(), t.m22(), t.m23(), t.m31(), t.m32(), t.m33()}) {
        look += u' ' + QString::number(value, 'g', 17);
    }
    return {image.m_image.cacheKey(), look};
}

// The PNG, in base64, written for each look shown more than once, so that it is encoded once an
// export; kept only until its last showing. A look shown once is never kept. Not for the pictures
// of PDF pages, each shown once.
struct PngCache {
    QHash<Look, int> left; // how many showings of each look are still to be written
    QHash<Look, Png> pngs;
};

// What writing the pictures comes to.
struct WrittenPictures {
    // What they take read again, each once however often it is shown (LiftedPictures).
    qint64 pixels = 0;
    qint64 bytes = 0;
    QSet<QByteArray> counted; // by their hashes
    qint64 base64 = 0; // their text in the XML, each showing's
    bool leftOut = false; // one could not be written
};

void writeImage(QXmlStreamWriter &writer, const Image &image, WrittenPictures &written, PngCache *cache = nullptr)
{
    if (image.m_image.isNull()) {
        written.leftOut |= image.isPlaceholder();
        return;
    }
    const QRectF box = image.m_transform.mapRect(QRectF(image.m_image.rect()));
    const Look look = cache ? lookOf(image) : Look();
    int *left = cache ? &cache->left[look] : nullptr;
    if (left && *left < 2 && !cache->pngs.contains(look)) {
        cache = nullptr; // shown once: nothing to keep
    }
    Png png = cache ? cache->pngs.value(look) : Png();
    if (png.base64.isEmpty()) {
        QImage picture = image.m_image;
        if (!isUpright(image.m_transform)) {
            const Drawing drawing = drawingOf(image);
            picture = QImage(drawing.size, QImage::Format_ARGB32_Premultiplied);
            if (picture.isNull()) {
                written.leftOut = true; // no memory for it, or nothing to see
                return;
            }
            picture.fill(Qt::transparent);
            QPainter painter(&picture);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setTransform(drawing.transform);
            painter.drawImage(QPointF(0, 0), image.m_image);
        }
        png = pngOf(picture);
        if (cache) {
            cache->pngs.insert(look, png);
        }
    }
    if (cache && --*left == 0) {
        cache->pngs.remove(look); // its last showing
    }
    if (png.base64.isEmpty()) {
        written.leftOut = true;
        return;
    }
    written.base64 += png.base64.size();
    if (!written.counted.contains(png.hash)) {
        written.counted.insert(png.hash);
        written.bytes += png.bytes;
        written.pixels += png.pixels;
    }

    writer.writeStartElement(QStringLiteral("image"));
    writer.writeAttribute(QStringLiteral("left"), decimal(box.left()));
    writer.writeAttribute(QStringLiteral("top"), decimal(box.top()));
    writer.writeAttribute(QStringLiteral("right"), decimal(box.right()));
    writer.writeAttribute(QStringLiteral("bottom"), decimal(box.bottom()));
    writer.writeCharacters(QLatin1StringView(png.base64));
    writer.writeEndElement();
}

}

bool loadXopp(Document &document, const QString &fileName, XoppLosses &losses, const Pdf::PasswordPrompt &prompt, LoadProgress *progress)
{
    // Parts of the work, for progress: unpacking the file and decoding its pictures' text, reading
    // its XML, and its PDF.
    if (progress) {
        progress->setPart(0.0, 0.30);
    }
    SizeLimit::Gate gate(progress);
    LiftedPictures pictures('#' + QByteArray::number(QRandomGenerator::system()->generate64(), 16) + ':');
    std::optional<QByteArray> xml = readXml(fileName, pictures, gate, progress);
    if (!xml || !XmlBounds::accepts(*xml)) {
        return false;
    }
    XoppLosses found;
    // Xournal++ writes a control character in a text as it is, and reads it back.
    if (XmlText::clean(*xml)) {
        found.insert(XoppLoss::ControlCharacters);
    }
    if (progress) {
        progress->report(1.0);
        progress->setPart(0.30, 0.95);
    }
    std::vector<Page> pages;
    PdfBackgrounds pdfs;
    if (const std::optional<bool> threaded = importOnThreads(*xml, pages, found, pdfs, pictures, gate, progress)) {
        if (!*threaded) {
            qCDebug(lcDocument) << "Could not import" << fileName;
            return false;
        }
    } else {
        // Through a device: given the bytes whole, the reader would first make a UTF-16 copy of
        // them all.
        QBuffer device;
        device.setData(*xml);
        device.open(QIODevice::ReadOnly);
        QXmlStreamReader reader(&device);
        if (!reader.readNextStartElement() || reader.name() != u"xournal") {
            return false;
        }
        while (reader.readNextStartElement()) {
            if (reader.name() == u"page") {
                if (progress) {
                    progress->report(static_cast<qreal>(reader.characterOffset()) / static_cast<qreal>(xml->size()));
                    if (progress->cancelled()) {
                        return false;
                    }
                }
                if (!readPage(reader, pages, 0, found, pdfs, pictures, gate)) {
                    return false;
                }
            } else {
                reader.skipCurrentElement();
            }
        }
        if (reader.hasError() || pages.empty()) {
            qCDebug(lcDocument) << "Could not import" << fileName << reader.errorString();
            return false;
        }
    }
    Document imported;
    imported.pages = PageList(std::move(pages));
    if (progress) {
        progress->setPart(0.95, 1.0);
    }
    if (!placePdf(imported, fileName, pdfs, found, prompt, gate, progress)) {
        return false;
    }
    if (progress) {
        progress->report(1.0);
        if (progress->cancelled()) {
            return false;
        }
    }
    qCDebug(lcDocument) << "Imported" << imported.pages.size() << "pages from" << fileName;

    // Imported, not yet saved as a QInk document.
    imported.setDocumentChanged(true);
    document = std::move(imported);
    losses.insert(found.begin(), found.end());
    return true;
}

bool saveXopp(Document &document, const QString &fileName, XoppLosses &losses, LoadProgress *progress)
{
    // Compressed and written beside the file as it is made: pictures repeated in full may make it
    // many gigabytes.
    SafeFile file(fileName);
    if (!file.open()) {
        return false;
    }
    GzipDevice xml(file.device());
    QXmlStreamWriter writer(&xml);
    writer.writeStartDocument(QStringLiteral("1.0"), false);
    writer.writeStartElement(QStringLiteral("xournal"));
    writer.writeAttribute(QStringLiteral("creator"), QStringLiteral(PRODUCT_NAME " " DISPLAY_VERSION));
    // The format version Xournal++ 1.3 writes.
    writer.writeAttribute(QStringLiteral("fileversion"), QStringLiteral("4"));
    writer.writeTextElement(QStringLiteral("title"), QStringLiteral("Xournal++ document, saved by " PRODUCT_NAME " - see " PRODUCT_URL));

    XoppLosses found;
    // Xournal++ shows one PDF a document: the first the pages show.
    PdfRef attached;
    for (const Page &page : document.pages) {
        if (page.hasPdf()) {
            attached = page.pdf();
            break;
        }
    }
    bool attachedNamed = false;
    std::map<QString, std::unique_ptr<Pdf::Reader>> readers; // of the other PDFs, drawn as pictures
    PngCache pngs;
    WrittenPictures written;
    for (const Page &page : document.pages) {
        for (const auto &element : page.elements()) {
            if (auto image = dynamic_cast<const Image *>(element.get())) {
                if (!image->m_image.isNull()) {
                    ++pngs.left[lookOf(*image)];
                }
            }
        }
    }
    // Most of the work: the pages' XML, compressed as it is made. A cancel stops it, nothing written.
    if (progress) {
        progress->setPart(0.0, 0.97);
    }
    // Measured as importing it will measure it: the XML without its pictures, each picture once, and
    // its PDF. It only grows: once it is too large, the rest need not be made to say so.
    const qint64 objects = document.objectBytes();
    const auto tooLarge = [&] {
        if (!progress) {
            return false;
        }
        progress->measured = SizeLimit::Size{xml.bytesIn() - written.base64,
                                             written.bytes + (attached ? attached->data.size() : 0),
                                             written.pixels,
                                             objects + SizeLimit::ObjectBytes * written.counted.size()};
        progress->stoppedForSize = progress->stopIfTooLargeToOpen && SizeLimit::verdict(*progress->measured) == SizeLimit::Verdict::Stop;
        return progress->stoppedForSize;
    };
    size_t pageNum = 0;
    for (const Page &page : document.pages) {
        if (writer.hasError() || tooLarge()) { // an error: no room on the disk for what is made so far
            return false;
        }
        if (progress) {
            progress->report(static_cast<qreal>(pageNum++) / static_cast<qreal>(document.pages.size()));
            if (progress->cancelled()) {
                return false;
            }
        }
        writer.writeStartElement(QStringLiteral("page"));
        writer.writeAttribute(QStringLiteral("width"), decimal(page.width()));
        writer.writeAttribute(QStringLiteral("height"), decimal(page.height()));
        writer.writeEmptyElement(QStringLiteral("background"));
        if (!page.hasPdf() && page.backgroundColor().alpha() < 255) {
            found.insert(XoppLoss::SeeThroughColor);
        }
        if (page.hasPdf() && page.pdf()->entryName == attached->entryName) {
            // In Xournal++'s order, which the first Xournal needs; the file named once.
            writer.writeAttribute(QStringLiteral("type"), QStringLiteral("pdf"));
            if (!attachedNamed) {
                attachedNamed = true;
                writer.writeAttribute(QStringLiteral("domain"), QStringLiteral("attach"));
                writer.writeAttribute(QStringLiteral("filename"), QStringLiteral("bg.pdf"));
            }
            writer.writeAttribute(QStringLiteral("pageno"), QString::number(page.pdfPage() + 1));
        } else {
            writer.writeAttribute(QStringLiteral("type"), QStringLiteral("solid"));
            writer.writeAttribute(QStringLiteral("color"), colorName(page.backgroundColor(), 255));
            writer.writeAttribute(QStringLiteral("style"), page.background().styleName());
            if (const QString config = page.background().configString(); !config.isEmpty()) {
                writer.writeAttribute(QStringLiteral("config"), config); // as Xournal++: only with settings
            }
        }
        writer.writeStartElement(QStringLiteral("layer"));
        if (page.hasPdf() && page.pdf()->entryName != attached->entryName) {
            // A picture of the PDF page at 150 dpi, under the notes.
            found.insert(XoppLoss::PdfAsPicture);
            std::unique_ptr<Pdf::Reader> &reader = readers[page.pdf()->entryName];
            if (!reader) {
                reader = std::make_unique<Pdf::Reader>(page.pdf());
            }
            constexpr qreal PixelsPerPoint = 150.0 / 72.0;
            Image picture(QPointF(0, 0));
            picture.m_image = reader->render(page.pdfPage(), QSize(qCeil(page.width() * PixelsPerPoint), qCeil(page.height() * PixelsPerPoint)));
            if (!picture.m_image.isNull()) {
                picture.m_transform = QTransform::fromScale(page.width() / picture.m_image.width(), page.height() / picture.m_image.height());
                writeImage(writer, picture, written);
            } else {
                found.insert(XoppLoss::PdfUnreadable);
            }
        }
        for (const auto &element : page.elements()) {
            if (auto stroke = dynamic_cast<const Stroke *>(element.get())) {
                writeStroke(writer, *stroke, found);
            } else if (auto text = dynamic_cast<const Text *>(element.get())) {
                writeText(writer, *text, found);
            } else if (auto image = dynamic_cast<const Image *>(element.get())) {
                writeImage(writer, *image, written, &pngs);
            }
        }
        writer.writeEndElement(); // layer
        writer.writeEndElement(); // page
    }
    writer.writeEndElement(); // xournal
    writer.writeEndDocument();

    if (writer.hasError()) {
        return false;
    }
    if (written.leftOut) {
        found.insert(XoppLoss::ImageLeftOut);
    }
    if (tooLarge()) {
        return false;
    }
    // Whole before any file is touched: failed or cancelled, it leaves the files as they were.
    if (!xml.finish() || (progress && progress->cancelled())) {
        return false;
    }
    if (progress) {
        progress->setPart(0.97, 1.0);
    }
    // The PDF where Xournal++ looks for one attached to a .xopp: <file>.bg.pdf. If the .xopp then
    // cannot be written, the PDF there before is put back (or the new one taken away).
    const QString beside = fileName + QStringLiteral(".bg.pdf");
    std::optional<QByteArray> before;
    if (attached) {
        {
            // Closed before it is replaced: Windows replaces no file held open.
            QFile previous(beside);
            if (previous.open(QIODevice::ReadOnly)) {
                before = previous.readAll();
            }
        }
        if (!writeFileSafely(beside, attached->data)) {
            qCWarning(lcDocument) << "Could not write" << beside;
            return false;
        }
    }
    const auto putBack = [&] {
        if (attached && (before ? !writeFileSafely(beside, *before) : !QFile::remove(beside))) {
            qCWarning(lcDocument) << "Could not put back" << beside;
        }
    };
    if (progress) {
        progress->report(0.5);
        if (progress->cancelled()) {
            putBack();
            return false;
        }
    }
    if (!file.commit()) {
        putBack();
        return false;
    }
    qCDebug(lcDocument) << "Exported" << document.pages.size() << "pages to" << fileName;
    losses.insert(found.begin(), found.end());
    if (progress) {
        progress->report(1.0);
    }
    return true;
}

}
