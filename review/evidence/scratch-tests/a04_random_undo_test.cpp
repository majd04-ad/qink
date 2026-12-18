// Review harness (area 04): random sequences of the undo commands on an Editor alone, as the
// canvas pushes them, with random undo/redo; every state is compared with the state recorded when
// the undo stack was last at that index.
//
// Environment: A04_SEEDS (default 20), A04_FIRST_SEED (default 1), A04_STEPS (default 400),
// A04_TRACE=1 prints every operation.

#include "core/editing/commands.h"
#include "core/editing/editor.h"
#include "core/formats/qinkdoc.h"
#include "core/model/image.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QRegularExpression>
#include <QTest>

#include <cmath>
#include <memory>
#include <random>

using namespace QInkDoc;

namespace
{

QString num(qreal v, bool exact)
{
    if (exact) {
        return QString::number(v, 'g', 17);
    }
    if (!std::isfinite(v)) {
        return QString::number(v);
    }
    const qreal r = std::round(v * 1e5) / 1e5;
    return QString::number(r == 0 ? 0.0 : r, 'f', 5);
}

QString dumpTransform(const QTransform &t, bool exact)
{
    QStringList p;
    for (qreal v : {t.m11(), t.m12(), t.m13(), t.m21(), t.m22(), t.m23(), t.m31(), t.m32(), t.m33()}) {
        p << num(v, exact);
    }
    return p.join(u' ');
}

QString dumpElement(const Element &e, bool exact)
{
    if (const auto *s = dynamic_cast<const Stroke *>(&e)) {
        QStringList p;
        p << QStringLiteral("S") << s->color.name(QColor::HexArgb) << num(s->penWidth, exact) << QString::number(s->capStyle) << QString::number(s->fill);
        QStringList pat;
        for (qreal v : s->pattern) {
            pat << num(v, true);
        }
        p << QStringLiteral("pat[%1]").arg(pat.join(u','));
        QStringList pr;
        for (qreal v : s->pressures) {
            pr << num(v, true);
        }
        p << QStringLiteral("pr[%1]").arg(pr.join(u','));
        QStringList pts;
        for (const QPointF &q : s->points) {
            pts << num(q.x(), exact) + u',' + num(q.y(), exact);
        }
        p << QStringLiteral("pts[%1]").arg(pts.join(u' '));
        return p.join(u' ');
    }
    if (const auto *t = dynamic_cast<const Text *>(&e)) {
        return QStringLiteral("T '%1' %2 %3 [%4]").arg(t->m_text, t->m_color.name(QColor::HexArgb), t->m_font.toString(), dumpTransform(t->m_transform, exact));
    }
    if (const auto *i = dynamic_cast<const Image *>(&e)) {
        return QStringLiteral("I %1x%2 key%3 [%4]").arg(i->m_image.width()).arg(i->m_image.height()).arg(i->m_image.cacheKey()).arg(dumpTransform(i->m_transform, exact));
    }
    return QStringLiteral("?");
}

QString dumpPage(const Page &page, bool exact)
{
    QStringList parts;
    parts << QStringLiteral("PAGE %1x%2 %3 %4[%5] pdf=%6")
                 .arg(num(page.width(), true), num(page.height(), true), page.backgroundColor().name(QColor::HexArgb), page.background().styleName(),
                      page.background().configString())
                 .arg(page.pdfPage());
    for (const auto &element : page.elements()) {
        parts << dumpElement(*element, exact);
    }
    return parts.join(u'\n');
}

QString dumpDocument(const Document &document, bool exact)
{
    QStringList parts;
    for (const Page &page : document.pages) {
        parts << dumpPage(page, exact);
    }
    return parts.join(u'\n');
}

// The document and, if shown, the selection: all that a user would see or a file would keep.
QString dumpState(const Editor &editor, bool exact)
{
    QString s = dumpDocument(editor.document(), exact);
    if (editor.isSelectionShown()) {
        const Selection &sel = editor.selection();
        s += QStringLiteral("\nSELECTION on %1").arg(sel.pageNum());
        for (const auto &element : sel.elements()) {
            s += u'\n' + dumpElement(*element, exact);
        }
    } else {
        s += QStringLiteral("\nNO SELECTION");
    }
    return s;
}

// Equal but for numbers that differ by less than 1e-6 (floating point drift); *deviation gets the largest difference seen.
bool nearlySame(const QString &a, const QString &b, qreal *deviation)
{
    if (a == b) {
        return true;
    }
    static const QRegularExpression number(QStringLiteral("-?[0-9]+(\\.[0-9]+)?(e[-+]?[0-9]+)?"));
    auto ia = number.globalMatch(a);
    auto ib = number.globalMatch(b);
    qsizetype pa = 0;
    qsizetype pb = 0;
    while (ia.hasNext() && ib.hasNext()) {
        const auto ma = ia.next();
        const auto mb = ib.next();
        if (QStringView(a).mid(pa, ma.capturedStart() - pa) != QStringView(b).mid(pb, mb.capturedStart() - pb)) {
            return false;
        }
        const qreal d = qAbs(ma.captured().toDouble() - mb.captured().toDouble());
        if (!(d < 1e-6)) {
            return false;
        }
        *deviation = qMax(*deviation, d);
        pa = ma.capturedEnd();
        pb = mb.capturedEnd();
    }
    return !ia.hasNext() && !ib.hasNext() && QStringView(a).mid(pa) == QStringView(b).mid(pb);
}

struct Fuzz {
    explicit Fuzz(quint32 seed)
        : rng(seed)
        , trace(qEnvironmentVariableIntValue("A04_TRACE") != 0)
    {
        states.push_back(dumpState(editor, true));
        savedState = states.back();
    }

    Editor editor;
    Selection clipboard;
    std::mt19937 rng;
    bool trace;
    QStringList log;
    QStringList problems;
    int exactMismatches = 0;

    std::vector<QString> states; // by undo index
    qreal deviation = 0;
    QString savedState; // what the "file" holds: the state when setSaved() was last called
    struct Held {
        Document document;
        QString dump;
        int until;
    };
    std::vector<Held> held; // copies as a save or recovery copy holds them (ADR 0040)
    struct Seen {
        quint64 revision;
        QString settings;
        QStringList elements;
    };
    std::vector<Seen> seen; // pages as they were at a revision, as the renderer remembers them
    static QString settingsOf(const Page &page)
    {
        return dumpPage(page, true).section(u'\n', 0, 0);
    }
    static QStringList elementsOf(const Page &page)
    {
        QStringList list;
        for (const auto &element : page.elements()) {
            list << dumpElement(*element, true);
        }
        return list;
    }
    int step = 0;

    // a drag of the selection under way (several moves, merged)
    QPointF moved;
    size_t dragStartPage = 0;

    int pick(int n)
    {
        return static_cast<int>(rng() % static_cast<quint32>(n));
    }
    qreal real(qreal lo, qreal hi)
    {
        return lo + (hi - lo) * (static_cast<qreal>(rng() % 100000) / 100000.0);
    }
    size_t pageCount() const
    {
        return editor.document().pages.size();
    }
    size_t anyPage()
    {
        return static_cast<size_t>(pick(static_cast<int>(pageCount())));
    }
    void note(const QString &what)
    {
        log << QStringLiteral("%1: %2 (index %3 of %4)").arg(step).arg(what).arg(editor.undoStack().index()).arg(editor.undoStack().count());
        if (trace) {
            qInfo().noquote() << log.last();
        }
    }
    void problem(const QString &what)
    {
        problems << QStringLiteral("step %1: %2").arg(step).arg(what);
    }

    std::unique_ptr<Element> randomStroke()
    {
        Stroke stroke;
        const int n = 1 + pick(6);
        QPointF at(real(20, 550), real(20, 800));
        for (int i = 0; i < n; ++i) {
            stroke.points.append(at);
            stroke.pressures.append(real(0.2, 1.5));
            at += QPointF(real(-30, 30), real(-30, 30));
        }
        stroke.color = standardColors.at(pick(static_cast<int>(standardColors.size())));
        if (pick(5) == 0) {
            stroke.color.setAlpha(128);
        }
        stroke.penWidth = real(0.5, 6);
        stroke.pattern = pick(4) == 0 ? dashLinePattern : solidLinePattern;
        if (pick(8) == 0) {
            stroke.fill = 128;
        }
        return stroke.clone();
    }
    std::unique_ptr<Element> randomText()
    {
        Text text;
        text.m_text = QStringLiteral("text %1").arg(pick(1000));
        text.m_color = black;
        text.m_font = QFont(QStringLiteral("Sans"), 8 + pick(10));
        text.m_transform = QTransform::fromTranslate(real(20, 500), real(20, 800));
        return text.clone();
    }

    // As Widget::letGoSelection / finishEditing do before anything that changes pages.
    void letGo()
    {
        if (editor.isSelectionShown()) {
            const int before = editor.undoStack().index();
            editor.releaseSelection();
            note(QStringLiteral("(let go of the selection)"));
            pushed(before);
        }
    }

    // Called after anything was pushed (a command, or a whole macro).
    void pushed(int indexBefore)
    {
        const int now = editor.undoStack().index();
        const QString state = dumpState(editor, true);
        if (now == indexBefore + 1) {
            states.resize(static_cast<size_t>(indexBefore) + 1);
            states.push_back(state);
        } else if (now == indexBefore) {
            // merged into the command before
            states.resize(static_cast<size_t>(now) + 1);
            states[static_cast<size_t>(now)] = state;
        } else if (now == indexBefore - 1) {
            // merged, and the merged command was obsolete: the state before it
            states.resize(static_cast<size_t>(now) + 1);
            if (state != states[static_cast<size_t>(now)]) {
                ++exactMismatches;
            }
            if (!nearlySame(states[static_cast<size_t>(now)], state, &deviation)) {
                problem(QStringLiteral("a command merged away (obsolete) left another state than before it:\n--- before\n%1\n--- now\n%2").arg(states[static_cast<size_t>(now)], state));
            }
        } else {
            problem(QStringLiteral("undo index went from %1 to %2 on a push").arg(indexBefore).arg(now));
        }
        check();
    }

    void compareWithRecorded(const QString &what)
    {
        const size_t index = static_cast<size_t>(editor.undoStack().index());
        if (index >= states.size()) {
            problem(QStringLiteral("%1: no state recorded for index %2").arg(what).arg(index));
            return;
        }
        const QString state = dumpState(editor, true);
        if (!nearlySame(states[index], state, &deviation)) {
            problem(QStringLiteral("%1: the state at undo index %2 differs from the one it had before:\n--- before\n%3\n--- now\n%4").arg(what).arg(index).arg(states[index], state));
        } else if (state != states[index]) {
            ++exactMismatches;
        }
        check();
    }

    // Invariants that must hold after every step.
    void check()
    {
        const Document &document = editor.document();
        if (document.pages.empty()) {
            problem(QStringLiteral("the document has no pages"));
        }
        const auto checkPage = [this](const Page &page, const QString &name) {
            for (size_t i = 0; i < page.elements().size(); ++i) {
                const QRectF real = page.elements()[i]->boundingRect();
                const QRectF kept = page.elementBounds(i);
                if (real != kept) {
                    problem(QStringLiteral("%1: element %2 has bounds kept %3,%4 %5x%6 but lies at %7,%8 %9x%10")
                                .arg(name)
                                .arg(i)
                                .arg(kept.x())
                                .arg(kept.y())
                                .arg(kept.width())
                                .arg(kept.height())
                                .arg(real.x())
                                .arg(real.y())
                                .arg(real.width())
                                .arg(real.height()));
                }
                if (const auto *s = dynamic_cast<const Stroke *>(page.elements()[i].get())) {
                    if (s->points.size() != s->pressures.size() || s->points.isEmpty()) {
                        problem(QStringLiteral("%1: stroke %2 has %3 points and %4 pressures").arg(name).arg(i).arg(s->points.size()).arg(s->pressures.size()));
                    }
                    if (!std::isfinite(s->penWidth) || s->penWidth <= 0) {
                        problem(QStringLiteral("%1: stroke %2 has pen width %3").arg(name).arg(i).arg(s->penWidth));
                    }
                }
            }
        };
        for (size_t p = 0; p < document.pages.size(); ++p) {
            checkPage(document.pages[p], QStringLiteral("page %1").arg(p));
        }
        if (editor.isSelectionShown()) {
            checkPage(editor.selection(), QStringLiteral("selection"));
            if (editor.selection().pageNum() >= document.pages.size()) {
                problem(QStringLiteral("the selection is on page %1 of %2").arg(editor.selection().pageNum()).arg(document.pages.size()));
            }
            if (editor.selection().elements().empty()) {
                problem(QStringLiteral("an empty selection is shown"));
            }
        }
        // Page::appendedSince: what a revision says was only appended to since, was.
        for (size_t p = 0; p < document.pages.size(); ++p) {
            const Page &page = document.pages[p];
            for (const Seen &was : seen) {
                const std::optional<size_t> appended = page.appendedSince(was.revision);
                if (!appended) {
                    if (page.revision() == was.revision) {
                        problem(QStringLiteral("page %1 has revision %2 but appendedSince says it is none of its revisions").arg(p).arg(was.revision));
                    }
                    continue;
                }
                const QStringList now = elementsOf(page);
                if (settingsOf(page) != was.settings || now.size() != was.elements.size() + static_cast<qsizetype>(*appended) || now.mid(0, was.elements.size()) != was.elements) {
                    problem(QStringLiteral("page %1: appendedSince(%2) says %3 appended, but the page changed otherwise (had %4 elements, has %5)")
                                .arg(p)
                                .arg(was.revision)
                                .arg(*appended)
                                .arg(was.elements.size())
                                .arg(now.size()));
                }
            }
        }
        {
            const Page &page = document.pages[static_cast<size_t>(step) % document.pages.size()];
            seen.push_back({page.revision(), settingsOf(page), elementsOf(page)});
            if (seen.size() > 24) {
                seen.erase(seen.begin());
            }
        }
        // ADR 0016: unmodified means the same as the file.
        if (!editor.isModified()) {
            const QString state = dumpState(editor, true);
            if (!nearlySame(savedState, state, &deviation)) {
                problem(QStringLiteral("the editor is unmodified but differs from what was saved:\n--- saved\n%1\n--- now\n%2").arg(savedState, state));
            }
        }
        // ADR 0040: copies stay as they were.
        for (size_t i = 0; i < held.size();) {
            if (dumpDocument(held[i].document, true) != held[i].dump) {
                problem(QStringLiteral("a copy of the document taken earlier changed"));
                held.erase(held.begin() + static_cast<std::ptrdiff_t>(i));
            } else if (held[i].until <= step) {
                held.erase(held.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }

    void one()
    {
        ++step;
        QUndoStack &stack = editor.undoStack();
        const int before = stack.index();
        const int op = pick(100);
        if (op < 14) {
            letGo();
            const int at = stack.index();
            const size_t page = anyPage();
            note(QStringLiteral("add stroke on page %1").arg(page));
            stack.push(new AddElementCommand(&editor, page, randomStroke()));
            pushed(at);
        } else if (op < 17) {
            letGo();
            const int at = stack.index();
            const size_t page = anyPage();
            note(QStringLiteral("add text on page %1").arg(page));
            stack.push(new AddElementCommand(&editor, page, randomText()));
            pushed(at);
        } else if (op < 19) {
            const size_t page = anyPage();
            note(QStringLiteral("paste a picture on page %1").arg(page));
            QImage image(8 + pick(8), 8, QImage::Format_ARGB32);
            image.fill(Qt::red);
            editor.paste(Editor::imageSelection(image), page, QPointF(real(0, 300), real(0, 300)));
            pushed(before);
        } else if (op < 27) {
            // the eraser: one gesture is one macro; a stroke cut in two, and strokes removed
            letGo();
            const int at = stack.index();
            const size_t page = anyPage();
            const auto elements = [&]() -> const std::vector<std::unique_ptr<Element>> & {
                return editor.document().pages[page].elements();
            };
            if (elements().empty()) {
                return;
            }
            note(QStringLiteral("erase on page %1").arg(page));
            stack.beginMacro(QStringLiteral("erase"));
            int pushedCount = 0;
            for (int round = 0; round < 1 + pick(3); ++round) {
                if (elements().empty()) {
                    break;
                }
                const size_t i = static_cast<size_t>(pick(static_cast<int>(elements().size())));
                const auto *stroke = dynamic_cast<const Stroke *>(elements()[i].get());
                if (stroke && stroke->points.size() >= 2 && pick(2) == 0) {
                    const int j = pick(static_cast<int>(stroke->points.size()) - 1);
                    const QPointF cut = (stroke->points[j] + stroke->points[j + 1]) / 2;
                    Stroke a = *stroke;
                    a.points = a.points.mid(0, j + 1);
                    a.points.append(cut);
                    a.pressures = a.pressures.mid(0, j + 1);
                    a.pressures.append(a.pressures.last());
                    Stroke b = *stroke;
                    b.points = b.points.mid(j + 1);
                    b.points.prepend(cut);
                    b.pressures = b.pressures.mid(j + 1);
                    b.pressures.prepend(b.pressures.first());
                    stack.push(new RemoveElementCommand(&editor, page, i, false));
                    stack.push(new AddElementCommand(&editor, page, b.clone(), false, i, false, false));
                    stack.push(new AddElementCommand(&editor, page, a.clone(), false, i, false, false));
                    pushedCount += 3;
                } else if (stroke) {
                    stack.push(new RemoveElementCommand(&editor, page, i));
                    ++pushedCount;
                }
            }
            stack.endMacro();
            Q_UNUSED(pushedCount)
            pushed(at);
        } else if (op < 37) {
            letGo();
            const int at = stack.index();
            const size_t page = anyPage();
            const QRectF rect(real(0, 400), real(0, 600), real(20, 400), real(20, 500));
            Selection lasso;
            lasso.setPageNum(page);
            lasso.setWidth(editor.document().pages[page].width());
            lasso.setHeight(editor.document().pages[page].height());
            if (pick(2) == 0) {
                lasso.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()}));
            } else {
                lasso.setSelectionPolygon(QPolygonF({rect.topLeft(), rect.bottomLeft(), rect.bottomRight(), rect.topRight()}));
            }
            if (editor.document().pages[page].getElements(lasso.selectionPolygon()).empty()) {
                return;
            }
            note(QStringLiteral("select on page %1").arg(page));
            stack.push(new CreateSelectionCommand(&editor, page, lasso));
            pushed(at);
        } else if (op < 40) {
            letGo();
            const int at = stack.index();
            const size_t page = anyPage();
            note(QStringLiteral("select all on page %1").arg(page));
            if (editor.selectAll(page)) {
                pushed(at);
            }
        } else if (op < 55) {
            if (!editor.isSelectionShown() || qEnvironmentVariableIntValue("A04_NO_TRANSFORM")) {
                return;
            }
            // a drag: several moves, perhaps onto another page, perhaps put back at the end
            moved = QPointF();
            dragStartPage = editor.selection().pageNum();
            const int moves = 1 + pick(4);
            for (int m = 0; m < moves; ++m) {
                const int at = stack.index();
                const QPointF delta(real(-40, 40), real(-40, 40));
                const size_t page = pick(4) == 0 ? anyPage() : editor.selection().pageNum();
                note(QStringLiteral("move the selection by %1,%2 to page %3").arg(delta.x()).arg(delta.y()).arg(page));
                stack.push(new TransformSelectionCommand(&editor, page, QTransform::fromTranslate(delta.x(), delta.y())));
                moved += delta;
                pushed(at);
            }
            if (pick(4) == 0) {
                const int at = stack.index();
                note(QStringLiteral("put the selection back"));
                stack.push(new TransformSelectionCommand(&editor, dragStartPage, QTransform::fromTranslate(-moved.x(), -moved.y())));
                pushed(at);
            }
        } else if (op < 59) {
            if (!editor.isSelectionShown() || qEnvironmentVariableIntValue("A04_NO_TRANSFORM")) {
                return;
            }
            const QPointF c = editor.selection().boundingRect().center();
            QTransform t;
            t.translate(c.x(), c.y());
            if (pick(2) == 0) {
                t.rotate(real(-90, 90));
                note(QStringLiteral("rotate the selection"));
            } else {
                t.scale(real(0.5, 2), real(0.5, 2));
                note(QStringLiteral("resize the selection"));
            }
            t.translate(-c.x(), -c.y());
            stack.push(new TransformSelectionCommand(&editor, editor.selection().pageNum(), t));
            pushed(before);
        } else if (op < 64) {
            if (!editor.isSelectionShown()) {
                return;
            }
            switch (pick(4)) {
            case 0:
                note(QStringLiteral("selection colour"));
                stack.push(new ChangeColorOfSelectionCommand(&editor, standardColors.at(pick(static_cast<int>(standardColors.size())))));
                break;
            case 1:
                note(QStringLiteral("selection pen width"));
                stack.push(new ChangePenWidthOfSelectionCommand(&editor, real(0.5, 5)));
                break;
            case 2:
                note(QStringLiteral("selection pattern"));
                stack.push(new ChangePatternOfSelectionCommand(&editor, pick(2) ? dashDotLinePattern : solidLinePattern));
                break;
            default:
                note(QStringLiteral("selection font"));
                stack.push(new ChangeFontOfSelectionCommand(&editor, QFont(QStringLiteral("Serif"), 6 + pick(20))));
                break;
            }
            pushed(before);
        } else if (op < 68) {
            if (!editor.isSelectionShown()) {
                return;
            }
            if (pick(3) == 0) {
                note(QStringLiteral("send the selection to the back"));
                editor.sendSelectionToBack();
            } else {
                note(QStringLiteral("release the selection"));
                editor.releaseSelection();
            }
            pushed(before);
        } else if (op < 71) {
            if (!editor.isSelectionShown()) {
                return;
            }
            if (pick(2) == 0) {
                note(QStringLiteral("cut"));
                editor.cut(clipboard);
            } else {
                note(QStringLiteral("delete the selection"));
                editor.deleteSelection();
            }
            pushed(before);
        } else if (op < 74) {
            if (clipboard.empty()) {
                return;
            }
            const size_t page = anyPage();
            note(QStringLiteral("paste on page %1").arg(page));
            editor.paste(clipboard, page, QPointF(real(-50, 50), real(-50, 50)));
            pushed(before);
        } else if (op < 82) {
            letGo();
            const int at = stack.index();
            switch (pick(5)) {
            case 0: {
                const size_t page = static_cast<size_t>(pick(static_cast<int>(pageCount()) + 1));
                note(QStringLiteral("add a page at %1").arg(page));
                stack.push(new AddPageCommand(&editor, page));
                break;
            }
            case 1: {
                if (pageCount() < 2) {
                    return;
                }
                const size_t page = anyPage();
                note(QStringLiteral("remove page %1").arg(page));
                stack.push(new RemovePageCommand(&editor, page));
                break;
            }
            case 2: {
                const size_t from = anyPage();
                const size_t to = anyPage();
                if (from == to) {
                    return;
                }
                note(QStringLiteral("move page %1 to %2").arg(from).arg(to));
                stack.push(new MovePageCommand(&editor, from, to));
                break;
            }
            case 3: {
                const size_t page = anyPage();
                note(QStringLiteral("duplicate page %1").arg(page));
                stack.push(new InsertPageCommand(&editor, page + 1, editor.document().pages.at(page)));
                break;
            }
            default: {
                const size_t page = anyPage();
                const bool all = pick(3) == 0;
                note(QStringLiteral("page settings of %1 (all: %2)").arg(page).arg(all));
                const QSizeF size(real(200, 800), real(200, 1000));
                const QColor color = pick(2) ? QColor(Qt::white) : QColor(20, 20, 20);
                const PageBackground paper = PageBackground::fromXournal(pick(2) ? u"graph" : u"ruled", u"");
                stack.beginMacro(QStringLiteral("Page Settings"));
                for (size_t i = 0; i < pageCount(); ++i) {
                    if (all || i == page) {
                        stack.push(new ChangePageSettingsCommand(&editor, i, size, color, paper));
                    }
                }
                stack.endMacro();
                break;
            }
            }
            pushed(at);
        } else if (op < 90) {
            const int count = pick(8) == 0 ? stack.index() : 1 + pick(5);
            note(QStringLiteral("undo %1 times").arg(count));
            for (int i = 0; i < count && stack.canUndo(); ++i) {
                stack.undo();
                compareWithRecorded(QStringLiteral("after undo"));
            }
        } else if (op < 96) {
            const int count = 1 + pick(6);
            note(QStringLiteral("redo %1 times").arg(count));
            for (int i = 0; i < count && stack.canRedo(); ++i) {
                stack.redo();
                compareWithRecorded(QStringLiteral("after redo"));
            }
        } else if (op < 98) {
            note(QStringLiteral("save"));
            editor.setSaved();
            savedState = dumpState(editor, true);
            check();
        } else {
            note(QStringLiteral("a copy of the document is held"));
            held.push_back({editor.document(), dumpDocument(editor.document(), true), step + 5 + pick(40)});
        }
    }
};

}

class A04Fuzz : public QObject
{
    Q_OBJECT

private slots:
    void randomCommandsUndoAndRedoExactly();
};

void A04Fuzz::randomCommandsUndoAndRedoExactly()
{
    const int seeds = qEnvironmentVariableIsSet("A04_SEEDS") ? qEnvironmentVariableIntValue("A04_SEEDS") : 20;
    const int first = qEnvironmentVariableIsSet("A04_FIRST_SEED") ? qEnvironmentVariableIntValue("A04_FIRST_SEED") : 1;
    const int steps = qEnvironmentVariableIsSet("A04_STEPS") ? qEnvironmentVariableIntValue("A04_STEPS") : 400;
    int failed = 0;
    int exactMismatches = 0;
    qreal deviation = 0;
    qsizetype commands = 0;
    for (int seed = first; seed < first + seeds; ++seed) {
        Fuzz fuzz(static_cast<quint32>(seed));
        for (int i = 0; i < steps && fuzz.problems.isEmpty(); ++i) {
            fuzz.one();
        }
        // back to the start, and forward again
        while (fuzz.problems.isEmpty() && fuzz.editor.undoStack().canUndo()) {
            fuzz.editor.undoStack().undo();
            fuzz.compareWithRecorded(QStringLiteral("undoing all at the end"));
        }
        while (fuzz.problems.isEmpty() && fuzz.editor.undoStack().canRedo()) {
            fuzz.editor.undoStack().redo();
            fuzz.compareWithRecorded(QStringLiteral("redoing all at the end"));
        }
        exactMismatches += fuzz.exactMismatches;
        deviation = qMax(deviation, fuzz.deviation);
        commands += fuzz.log.size();
        if (!fuzz.problems.isEmpty()) {
            ++failed;
            qWarning().noquote() << "SEED" << seed << "failed:" << fuzz.problems.first();
            qWarning().noquote() << "last operations:\n" + fuzz.log.mid(qMax(0, fuzz.log.size() - 25)).join(u'\n');
        }
    }
    qInfo() << "seeds" << seeds << "steps each" << steps << "operations" << commands << "failed seeds" << failed << "states not bit-exact" << exactMismatches << "largest deviation" << deviation;
    QCOMPARE(failed, 0);
}

QTEST_MAIN(A04Fuzz)
#include "a04_fuzz.moc"
