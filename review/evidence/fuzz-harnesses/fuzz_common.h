// Shared by the QInk libFuzzer harnesses: one QGuiApplication on the offscreen platform, quiet
// logging, a private temp folder, the size limits of an 8 GiB machine, and how a document is
// compared with what it was saved as.
#ifndef FUZZ_COMMON_H
#define FUZZ_COMMON_H

#include "core/formats/container.h"
#include "core/formats/loadprogress.h"
#include "core/formats/pdfreader.h"
#include "core/formats/readthreads.h"
#include "core/formats/sizelimit.h"
#include "core/model/document.h"
#include "core/model/image.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QFile>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QTemporaryDir>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace Fuzz
{

inline QTemporaryDir *tempDir = nullptr;

inline void quiet(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    if (type == QtFatalMsg) {
        fprintf(stderr, "QtFatal: %s\n", qPrintable(message));
        abort();
    }
}

inline int init()
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    static int argc = 1;
    static char name[] = "fuzz";
    static char *argv[] = {name, nullptr};
    qInstallMessageHandler(quiet);
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false\n*.info=false"));
    new QGuiApplication(argc, argv);
    tempDir = new QTemporaryDir;
    // The same answers on every machine: a laptop with 8 GiB (stop above 4 GiB needed).
    QInkDoc::SizeLimit::setMachineMemoryForTests(qint64(8) << 30);
    return 0;
}

inline QString writeTemp(const char *name, const QByteArray &bytes)
{
    const QString path = tempDir->filePath(QString::fromLatin1(name));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(bytes) != bytes.size()) {
        fprintf(stderr, "harness: cannot write %s\n", qPrintable(path));
        abort();
    }
    return path;
}

// A progress that says yes to "very large, open anyway?", as a user would.
inline void sayYes(QInkDoc::LoadProgress &progress)
{
    progress.askToOpenLarge = [](const QInkDoc::SizeLimit::Size &) {
        return true;
    };
}

// A password prompt that answers once with a wrong password and then cancels.
inline QInkDoc::Pdf::PasswordPrompt promptOnce()
{
    return [](const QString &, bool retry) -> std::optional<QByteArray> {
        return retry ? std::nullopt : std::optional<QByteArray>(QByteArray("secret"));
    };
}

// "Wrapped" input: document.xml, then any number of other entries, each "\n--8<--" name "\n" data.
// Gives the .qink archive QInk itself would write for them, so that mutations reach the reading of
// document.xml, pictures and PDFs instead of dying at a ZIP checksum.
inline QByteArray wrapAsQink(const uint8_t *data, size_t size)
{
    const QByteArray all(reinterpret_cast<const char *>(data), qsizetype(size));
    static const QByteArray mark("\n--8<--");
    std::vector<QInkDoc::Container::Entry> entries;
    qsizetype at = all.indexOf(mark);
    entries.push_back({QStringLiteral("mimetype"), QByteArray(QInkDoc::Container::MimeType), false});
    entries.push_back({QStringLiteral("document.xml"), at < 0 ? all : all.first(at), true});
    while (at >= 0) {
        const qsizetype nameStart = at + mark.size();
        const qsizetype nameEnd = all.indexOf('\n', nameStart);
        if (nameEnd < 0) {
            break;
        }
        const qsizetype next = all.indexOf(mark, nameEnd);
        const QByteArray name = all.mid(nameStart, nameEnd - nameStart);
        const QByteArray content = next < 0 ? all.mid(nameEnd + 1) : all.mid(nameEnd + 1, next - nameEnd - 1);
        if (!name.isEmpty() && name != "mimetype" && name != "document.xml" && entries.size() < 40) {
            entries.push_back({QString::fromUtf8(name), content, false});
        }
        at = next;
    }
    return QInkDoc::Container::build(entries).value_or(QByteArray());
}

// --- comparing documents -------------------------------------------------------------------

inline QString num(qreal value)
{
    return QString::number(value, 'g', 17);
}

// Everything a file keeps of an element, exactly.
inline QString exact(const QInkDoc::Element &element)
{
    using namespace QInkDoc;
    QString text;
    if (const auto *stroke = dynamic_cast<const Stroke *>(&element)) {
        text = QStringLiteral("stroke %1 w%2 cap%3 fill%4 pat").arg(stroke->color.name(QColor::HexArgb), num(stroke->penWidth)).arg(int(stroke->capStyle)).arg(stroke->fill);
        for (qreal dash : stroke->pattern) {
            text += u' ' + num(dash);
        }
        text += QStringLiteral(" pts");
        for (const QPointF &point : stroke->points) {
            text += u' ' + num(point.x()) + u',' + num(point.y());
        }
        text += QStringLiteral(" pr");
        for (qreal pressure : stroke->pressures) {
            text += u' ' + num(pressure);
        }
    } else if (const auto *words = dynamic_cast<const Text *>(&element)) {
        const QTransform &t = words->m_transform;
        text = QStringLiteral("text %1 [%2] {%3} m").arg(words->m_color.name(QColor::HexArgb), words->m_font.toString(), words->m_text);
        for (qreal m : {t.m11(), t.m12(), t.m13(), t.m21(), t.m22(), t.m23(), t.m31(), t.m32(), t.m33()}) {
            text += u' ' + num(m);
        }
    } else if (const auto *image = dynamic_cast<const Image *>(&element)) {
        const QTransform &t = image->m_transform;
        text = QStringLiteral("image %1x%2 %3 m").arg(image->m_image.width()).arg(image->m_image.height()).arg(image->entryName());
        for (qreal m : {t.m11(), t.m12(), t.m13(), t.m21(), t.m22(), t.m23(), t.m31(), t.m32(), t.m33()}) {
            text += u' ' + num(m);
        }
    }
    return text;
}

inline QString exact(const QInkDoc::Document &document)
{
    QString text;
    for (const QInkDoc::Page &page : document.pages) {
        text += QStringLiteral("page %1x%2 %3 %4[%5] pdf %6:%7\n")
                    .arg(num(page.width()), num(page.height()), page.backgroundColor().name(QColor::HexArgb), page.background().styleName(), page.background().configString())
                    .arg(page.hasPdf() ? page.pdf()->entryName : QString())
                    .arg(page.pdfPage());
        for (const auto &element : page.elements()) {
            text += exact(*element) + u'\n';
        }
    }
    return text;
}

// Numbers are written with 6 significant digits: equal within that.
inline bool close(qreal a, qreal b)
{
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return (std::isnan(a) && std::isnan(b)) || a == b;
    }
    return std::abs(a - b) <= 2e-5 * std::max(std::abs(a), std::abs(b)) + 1e-9;
}

inline bool close(const QTransform &a, const QTransform &b)
{
    return close(a.m11(), b.m11()) && close(a.m12(), b.m12()) && close(a.m13(), b.m13()) && close(a.m21(), b.m21()) && close(a.m22(), b.m22())
        && close(a.m23(), b.m23()) && close(a.m31(), b.m31()) && close(a.m32(), b.m32()) && close(a.m33(), b.m33());
}

// What differs between a document and what it was saved as and read back, or empty: the kinds
// and count of the elements, their content, and their numbers within the precision of the file.
// keptPattern: whether a line pattern other than QInk's four is expected back (not in .qink).
inline QString difference(const QInkDoc::Document &a, const QInkDoc::Document &b)
{
    using namespace QInkDoc;
    if (a.pages.size() != b.pages.size()) {
        return QStringLiteral("page count %1 -> %2").arg(a.pages.size()).arg(b.pages.size());
    }
    for (size_t p = 0; p < a.pages.size(); ++p) {
        const Page &x = a.pages[p];
        const Page &y = b.pages[p];
        const QString where = QStringLiteral("page %1: ").arg(p);
        if (!close(x.width(), y.width()) || !close(x.height(), y.height())) {
            return where + QStringLiteral("size %1x%2 -> %3x%4").arg(num(x.width()), num(x.height()), num(y.width()), num(y.height()));
        }
        if (x.backgroundColor().name(QColor::HexArgb) != y.backgroundColor().name(QColor::HexArgb)) {
            return where + QStringLiteral("colour %1 -> %2").arg(x.backgroundColor().name(QColor::HexArgb), y.backgroundColor().name(QColor::HexArgb));
        }
        if (x.background().styleName() != y.background().styleName() || x.background().configString() != y.background().configString()) {
            return where + QStringLiteral("paper %1[%2] -> %3[%4]").arg(x.background().styleName(), x.background().configString(), y.background().styleName(), y.background().configString());
        }
        if (x.hasPdf() != y.hasPdf() || x.pdfPage() != y.pdfPage() || (x.hasPdf() && x.pdf()->entryName != y.pdf()->entryName)) {
            return where + QStringLiteral("PDF page %1 -> %2").arg(x.pdfPage()).arg(y.pdfPage());
        }
        if (x.elements().size() != y.elements().size()) {
            return where + QStringLiteral("element count %1 -> %2").arg(x.elements().size()).arg(y.elements().size());
        }
        for (size_t i = 0; i < x.elements().size(); ++i) {
            const Element *e = x.elements()[i].get();
            const Element *f = y.elements()[i].get();
            const QString which = where + QStringLiteral("element %1: ").arg(i);
            if (typeid(*e) != typeid(*f)) {
                return which + QStringLiteral("kind changed");
            }
            if (const auto *s = dynamic_cast<const Stroke *>(e)) {
                const auto *t = static_cast<const Stroke *>(f);
                if (s->points.size() != t->points.size() || s->pressures.size() != t->pressures.size()) {
                    return which + QStringLiteral("stroke points %1/%2 -> %3/%4").arg(s->points.size()).arg(s->pressures.size()).arg(t->points.size()).arg(t->pressures.size());
                }
                if (s->color.name(QColor::HexArgb) != t->color.name(QColor::HexArgb) || s->capStyle != t->capStyle || s->fill != t->fill) {
                    return which + QStringLiteral("stroke colour, ends or fill changed");
                }
                if (s->pattern != t->pattern) {
                    return which + QStringLiteral("stroke line pattern changed");
                }
                if (!close(s->penWidth, t->penWidth)) {
                    return which + QStringLiteral("stroke width %1 -> %2").arg(num(s->penWidth), num(t->penWidth));
                }
                for (qsizetype k = 0; k < s->points.size(); ++k) {
                    if (!close(s->points[k].x(), t->points[k].x()) || !close(s->points[k].y(), t->points[k].y())) {
                        return which + QStringLiteral("stroke point %1: %2,%3 -> %4,%5").arg(k).arg(num(s->points[k].x()), num(s->points[k].y()), num(t->points[k].x()), num(t->points[k].y()));
                    }
                }
                for (qsizetype k = 0; k < s->pressures.size(); ++k) {
                    if (!close(s->pressures[k], t->pressures[k])) {
                        return which + QStringLiteral("stroke pressure %1: %2 -> %3").arg(k).arg(num(s->pressures[k]), num(t->pressures[k]));
                    }
                }
            } else if (const auto *s = dynamic_cast<const Text *>(e)) {
                const auto *t = static_cast<const Text *>(f);
                if (s->m_text != t->m_text) {
                    return which + QStringLiteral("text changed (%1 -> %2 characters)").arg(s->m_text.size()).arg(t->m_text.size());
                }
                if (s->m_color.name(QColor::HexArgb) != t->m_color.name(QColor::HexArgb)) {
                    return which + QStringLiteral("text colour changed");
                }
                if (s->m_font.toString() != t->m_font.toString()) {
                    return which + QStringLiteral("text font %1 -> %2").arg(s->m_font.toString(), t->m_font.toString());
                }
                if (!close(s->m_transform, t->m_transform)) {
                    return which + QStringLiteral("text matrix changed");
                }
            } else if (const auto *s = dynamic_cast<const Image *>(e)) {
                const auto *t = static_cast<const Image *>(f);
                if (s->m_image.size() != t->m_image.size()) {
                    return which + QStringLiteral("picture size changed");
                }
                if (!close(s->m_transform, t->m_transform)) {
                    return which + QStringLiteral("picture matrix changed");
                }
            }
        }
    }
    return QString();
}

// Reports a broken property as libFuzzer reports a crash, unless its kind is listed in
// QINK_FUZZ_KNOWN (comma separated), so that kinds already written up do not hide new ones.
[[maybe_unused]] inline void broken(const char *kind, const QString &what)
{
    const QByteArray known = qgetenv("QINK_FUZZ_KNOWN");
    if (known.split(',').contains(QByteArray(kind))) {
        return;
    }
    fprintf(stderr, "PROPERTY BROKEN [%s]: %s\n", kind, qPrintable(what));
    abort();
}

} // namespace Fuzz

#endif // FUZZ_COMMON_H
