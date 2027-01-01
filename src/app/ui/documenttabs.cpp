// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/documenttabs.h"

#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/documentsession.h"

#include <QAbstractScrollArea>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMainWindow>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace
{

// The view of the canvas. A window never shown before opens as large as this asks for: as its page,
// up to the size QScrollArea asks for at most.
class CanvasArea : public QAbstractScrollArea
{
public:
    using QAbstractScrollArea::QAbstractScrollArea;

    QSize sizeHint() const override
    {
        const int letter = fontMetrics().height();
        const int frame = 2 * frameWidth();
        const auto *canvas = viewport()->findChild<Widget *>(Qt::FindDirectChildrenOnly);
        const QSize page = canvas ? canvas->canvasRect().size() : QSize();
        return (page + QSize(frame, frame)).boundedTo(QSize(36 * letter, 24 * letter));
    }

protected:
    // Left goes left. In a window that reads from the right, Qt turns the keys around with the
    // scroll bar, but the canvas's goes from left to right in every window.
    void keyPressEvent(QKeyEvent *event) override
    {
        if (isRightToLeft() && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)) {
            horizontalScrollBar()->triggerAction(event->key() == Qt::Key_Left ? QAbstractSlider::SliderSingleStepSub : QAbstractSlider::SliderSingleStepAdd);
            return;
        }
        QAbstractScrollArea::keyPressEvent(event);
    }
};

}

DocumentTabs::DocumentTabs(QMainWindow &window)
    : QWidget(&window)
    , m_window(window)
    , m_bar(new QTabBar(this))
    , m_stack(new QStackedWidget(this))
{
    m_bar->setDocumentMode(true);
    m_bar->setAutoHide(true);
    m_bar->setMovable(true);
    m_bar->setTabsClosable(true);
    m_bar->setExpanding(false);
    m_bar->setElideMode(Qt::ElideMiddle);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_bar);
    layout->addWidget(m_stack, 1);
    connect(m_bar, &QTabBar::currentChanged, this, &DocumentTabs::show);
    connect(m_bar, &QTabBar::tabCloseRequested, this, &DocumentTabs::closeTab);
    connect(m_bar, &QTabBar::tabMoved, this, [this](int from, int to) {
        const Tab moved = m_tabs.at(static_cast<size_t>(from));
        m_tabs.erase(m_tabs.begin() + from);
        m_tabs.insert(m_tabs.begin() + to, moved);
    });
}

DocumentTabs::~DocumentTabs()
{
    // Their canvases are hidden as they go, and tell of it.
    for (const Tab &tab : m_tabs) {
        disconnectTab(tab);
    }
}

void DocumentTabs::disconnectTab(const Tab &tab)
{
    disconnect(tab.canvas, nullptr, this, nullptr);
    disconnect(tab.session, nullptr, this, nullptr);
    disconnect(&tab.canvas->editor(), nullptr, this, nullptr);
}

void DocumentTabs::start()
{
    insertTab(0, makeTab());
}

Widget &DocumentTabs::canvas() const
{
    return *m_shown.canvas;
}

DocumentSession &DocumentTabs::session() const
{
    return *m_shown.session;
}

QAbstractScrollArea &DocumentTabs::scrollArea() const
{
    return *m_shown.area;
}

std::vector<Widget *> DocumentTabs::canvases() const
{
    std::vector<Widget *> canvases;
    for (const Tab &tab : m_tabs) {
        canvases.push_back(tab.canvas);
    }
    return canvases;
}

QTabBar &DocumentTabs::bar() const
{
    return *m_bar;
}

int DocumentTabs::indexOf(const Widget *canvas) const
{
    const auto found = std::find_if(m_tabs.begin(), m_tabs.end(), [canvas](const Tab &tab) {
        return tab.canvas == canvas;
    });
    return found == m_tabs.end() ? -1 : static_cast<int>(found - m_tabs.begin());
}

QString DocumentTabs::shownName() const
{
    return m_bar->tabText(currentIndex());
}

int DocumentTabs::count() const
{
    return static_cast<int>(m_tabs.size());
}

int DocumentTabs::currentIndex() const
{
    return m_bar->currentIndex();
}

void DocumentTabs::showTab(int index)
{
    m_bar->setCurrentIndex(index);
}

void DocumentTabs::stepTab(int step)
{
    showTab((currentIndex() + step + count()) % count());
}

DocumentTabs::Tab DocumentTabs::makeTab()
{
    Tab tab;
    tab.area = new CanvasArea(this);
    tab.area->hide(); // until it is shown by its tab
    tab.canvas = new Widget(tab.area);
    emit canvasMade(tab.canvas);
    tab.session = new DocumentSession(*tab.canvas, m_window);
    emit sessionMade(tab.session);
    connectTab(tab);
    tab.session->documentShown();
    return tab;
}

void DocumentTabs::connectTab(const Tab &tab)
{
    const auto update = [this, session = tab.session] {
        updateTitle(session);
    };
    connect(tab.session, &DocumentSession::nameChanged, this, update);
    connect(tab.session, &DocumentSession::modified, this, update);
    connect(tab.canvas, &Widget::unsavedTextChanged, this, update);
    connect(&tab.canvas->editor(), &QInkDoc::Editor::modifiedChanged, this, update);
    tab.session->setPenBusy([this] {
        return m_shown.canvas && m_shown.canvas->gestureUnderWay();
    });
    connect(tab.canvas, &Widget::gestureFinished, this, &DocumentTabs::tellHeld);
    connect(tab.canvas, &Widget::stateChanged, this, &DocumentTabs::tellHeld);
}

void DocumentTabs::dropTab(const Tab &tab)
{
    // The session goes after the canvas, which it is for.
    tab.area->deleteLater();
    tab.session->deleteLater();
}

void DocumentTabs::insertTab(int index, const Tab &tab)
{
    m_stack->addWidget(tab.area);
    m_tabs.insert(m_tabs.begin() + index, tab);
    {
        // The bar makes its first tab the current one by itself.
        const QSignalBlocker noChange(m_bar);
        m_bar->insertTab(index, QString());
        m_bar->setCurrentIndex(index);
    }
    emit countChanged(count());
    updateTitle(tab.session);
    show(index);
}

void DocumentTabs::show(int index)
{
    if (index < 0 || m_tabs.at(static_cast<size_t>(index)).canvas == m_shown.canvas) {
        return;
    }
    const Tab before = std::exchange(m_shown, m_tabs.at(static_cast<size_t>(index)));
    if (before.canvas) {
        before.canvas->setResting(true);
        m_shown.canvas->takeSettings(*before.canvas);
    }
    emit shownChanged();
    m_stack->setCurrentWidget(m_shown.area);
    // Laid out now, so that its pages are drawn once, for the view they are seen in.
    layout()->activate();
    m_stack->layout()->activate();
    m_shown.canvas->setResting(false);
    if (before.canvas) {
        m_shown.area->setFocus();
    }
}

void DocumentTabs::closeTab(int index)
{
    if (reading()) {
        return;
    }
    if (count() == 1) {
        m_window.close();
        return;
    }
    const Tab before = m_shown;
    const Tab tab = m_tabs.at(static_cast<size_t>(index));
    tab.canvas->finishEditing(); // so that maybeSave() knows of the text being written
    if (tab.canvas->editor().isModified()) {
        showTab(index); // it is this one that is asked about
    }
    if (!tab.session->maybeSave()) {
        return;
    }
    tab.session->discardIfAsked();
    tab.session->autosave().stop();
    // The one shown before it was asked about, or the one that takes its place on the bar.
    if (before.canvas != tab.canvas) {
        showTab(indexOf(before.canvas));
    } else {
        showTab(index + 1 < count() ? index + 1 : index - 1);
    }
    removeTab(index);
    dropTab(tab);
}

void DocumentTabs::removeTab(int index)
{
    QAbstractScrollArea *area = m_tabs.at(static_cast<size_t>(index)).area;
    m_tabs.erase(m_tabs.begin() + index);
    {
        const QSignalBlocker noChange(m_bar);
        m_bar->removeTab(index);
    }
    emit countChanged(count());
    m_stack->removeWidget(area);
}

bool DocumentTabs::moveTab(int index, DocumentTabs &to, int toIndex)
{
    if (&to == this) {
        m_bar->moveTab(index, std::min(toIndex, count() - 1));
        return true;
    }
    if (reading() || to.reading()) {
        return false;
    }
    const Tab tab = m_tabs.at(static_cast<size_t>(index));
    // Out of sight first: what is being drawn or written in it ends, and its selection stays.
    const bool last = count() == 1;
    if (last) {
        insertTab(1, makeTab()); // a window always shows a document, also as it closes
    } else if (tab.canvas == m_shown.canvas) {
        showTab(index + 1 < count() ? index + 1 : index - 1);
    }
    removeTab(index);
    emit canvasLeft(tab.canvas);
    emit sessionLeft(tab.session);
    disconnectTab(tab);
    to.takeTab(tab, toIndex);
    if (last) {
        m_window.close(); // nothing in it to ask about
    }
    return true;
}

void DocumentTabs::takeTab(const Tab &tab, int index)
{
    const Tab before = m_shown;
    tab.session->setWindow(m_window);
    emit canvasMade(tab.canvas);
    emit sessionMade(tab.session);
    connectTab(tab);
    insertTab(std::clamp(index, 0, count()), tab);
    if (before.session->isFresh()) { // asked once it is out of sight: what was being drawn is in it
        before.session->autosave().stop();
        removeTab(indexOf(before.canvas));
        dropTab(before);
    }
}

void DocumentTabs::newFile()
{
    openBy([](DocumentSession &session) {
        session.newFile();
    });
}

void DocumentTabs::openFile()
{
    m_shown.canvas->finishEditing();
    const QString fileName = m_shown.session->chooseFile();
    if (fileName.isEmpty()) {
        return;
    }
    if (const int index = indexOf(fileName); index >= 0) {
        if (index == currentIndex()) {
            m_shown.session->reopen(fileName);
        } else {
            showTab(index);
        }
        return;
    }
    if (m_shownElsewhere && m_shownElsewhere(fileName)) {
        return;
    }
    openBy([&fileName](DocumentSession &session) {
        session.open(fileName);
    });
}

void DocumentTabs::importXournal()
{
    m_shown.canvas->finishEditing();
    const QString fileName = m_shown.session->chooseXournal();
    if (fileName.isEmpty()) {
        return;
    }
    openBy([&fileName](DocumentSession &session) {
        session.importXournal(fileName);
    });
}

void DocumentTabs::openBy(const std::function<void(DocumentSession &session)> &work)
{
    m_shown.canvas->finishEditing(); // what is being written counts as something in it
    // At the zoom of the one shown, so that the pen draws as wide on the screen as there.
    const qreal zoom = m_shown.canvas->zoom();
    if (m_shown.session->isFresh()) {
        const auto replaced = connect(m_shown.session, &DocumentSession::documentReplaced, this, [this, zoom] {
            if (count() > 1) {
                m_shown.canvas->showStart(zoom);
            }
        });
        work(*m_shown.session);
        disconnect(replaced);
        return;
    }
    const Tab tab = makeTab();
    m_opening = tab.session;
    bool placed = false;
    // At once, so that what is told about the document is told over it.
    const auto replaced = connect(tab.session, &DocumentSession::documentReplaced, this, [this, &tab, &placed, zoom] {
        if (!std::exchange(placed, true)) {
            insertTab(currentIndex() + 1, tab);
            tab.canvas->showStart(zoom); // now that its view has a size
        }
    });
    work(*tab.session);
    disconnect(replaced);
    m_opening.clear();
    if (!placed) {
        dropTab(tab);
    }
}

int DocumentTabs::indexOf(const QString &fileName) const
{
    const QFileInfo file(fileName);
    const auto found = std::find_if(m_tabs.begin(), m_tabs.end(), [&file](const Tab &tab) {
        const QString shown = tab.canvas->editor().document().fileName();
        return !shown.isEmpty() && QFileInfo(shown) == file; // the same file, also through a link
    });
    return found == m_tabs.end() ? -1 : static_cast<int>(found - m_tabs.begin());
}

bool DocumentTabs::hasFile(const QString &fileName) const
{
    return indexOf(fileName) >= 0;
}

bool DocumentTabs::showFile(const QString &fileName)
{
    const int index = indexOf(fileName);
    if (index >= 0) {
        showTab(index);
    }
    return index >= 0;
}

void DocumentTabs::setShownElsewhere(std::function<bool(const QString &fileName)> shownElsewhere)
{
    m_shownElsewhere = std::move(shownElsewhere);
}

DocumentSession *DocumentTabs::reading() const
{
    if (m_opening && m_opening->isReading()) {
        return m_opening;
    }
    const auto found = std::find_if(m_tabs.begin(), m_tabs.end(), [](const Tab &tab) {
        return tab.session->isReading();
    });
    return found == m_tabs.end() ? nullptr : found->session;
}

bool DocumentTabs::isModified() const
{
    return std::any_of(m_tabs.begin(), m_tabs.end(), [](const Tab &tab) {
        return tab.canvas->editor().isModified();
    });
}

bool DocumentTabs::maybeSaveAll()
{
    for (const Tab &tab : std::vector<Tab>(m_tabs)) {
        if (tab.canvas->editor().isModified()) {
            showTab(indexOfSession(tab.session)); // it is this one that is asked about
        }
        if (!tab.session->maybeSave()) {
            forgetDiscards();
            return false;
        }
    }
    return true;
}

void DocumentTabs::letGoAll()
{
    for (const Tab &tab : m_tabs) {
        tab.session->discardIfAsked();
        tab.session->autosave().stop();
    }
}

void DocumentTabs::forgetDiscards()
{
    for (const Tab &tab : m_tabs) {
        tab.session->forgetDiscard();
    }
}

void DocumentTabs::finishEditing()
{
    for (const Tab &tab : m_tabs) {
        tab.canvas->finishEditing();
    }
}

void DocumentTabs::windowLeft()
{
    for (const Tab &tab : m_tabs) {
        tab.session->autosave().windowLeft();
    }
}

void DocumentTabs::tellHeld()
{
    // A copy: what is told runs an event loop.
    for (const Tab &tab : std::vector<Tab>(m_tabs)) {
        tab.session->tellHeld();
    }
}

int DocumentTabs::indexOfSession(const DocumentSession *session) const
{
    const auto found = std::find_if(m_tabs.begin(), m_tabs.end(), [session](const Tab &tab) {
        return tab.session == session;
    });
    return found == m_tabs.end() ? -1 : static_cast<int>(found - m_tabs.begin());
}

void DocumentTabs::updateTitle(const DocumentSession *session)
{
    const int index = indexOfSession(session);
    if (index < 0) {
        return; // no tab yet
    }
    const QInkDoc::Document &document = m_tabs.at(static_cast<size_t>(index)).canvas->editor().document();
    QString name = document.docName().isEmpty() ? tr("untitled") : document.docName();
    name.replace(QLatin1Char('&'), QLatin1String("&&")); // Qt's way to show one
    m_bar->setTabText(index, session->hasUnsavedWork() ? name + QLatin1Char('*') : name);
    // A tooltip may be HTML: a name is not.
    const QString path = QDir::toNativeSeparators(document.fileName());
    m_bar->setTabToolTip(index, Qt::mightBeRichText(path) ? path.toHtmlEscaped() : path);
}
