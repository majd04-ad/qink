// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DOCUMENTTABS_H
#define DOCUMENTTABS_H

#include <QPointer>
#include <QWidget>

#include <functional>
#include <vector>

class DocumentSession;
class QAbstractScrollArea;
class QMainWindow;
class QStackedWidget;
class QTabBar;
class Widget;

// The documents open in a window, one of them shown, under a bar with a tab for each (none while
// there is only one). Each has its own canvas, with its pages, zoom, place, undo steps and
// selection, and its own session, with its file and the copy of its unsaved work. A canvas out of
// sight keeps no pictures (Widget::setResting()). How the user draws is the same in them all: the
// canvas shown takes it over from the one before.
// It opens, closes and switches them, and asks for each before the window closes. What shows the
// document elsewhere in the window follows by the signals (ADR 0063).
class DocumentTabs : public QWidget
{
    Q_OBJECT

public:
    explicit DocumentTabs(QMainWindow &window);
    ~DocumentTabs() override;

    // Makes the first document: once, after the signals are connected.
    void start();

    // Of the document shown.
    Widget &canvas() const;
    DocumentSession &session() const;
    QAbstractScrollArea &scrollArea() const;
    // All of them, in the order of their tabs.
    std::vector<Widget *> canvases() const;

    QTabBar &bar() const;
    int count() const;
    int currentIndex() const;
    void showTab(int index);
    // -1 if none has it.
    int indexOf(const Widget *canvas) const;
    // The name of the document shown, as its tab has it.
    QString shownName() const;
    // The tab after the one shown, or before it with -1; after the last comes the first.
    void stepTab(int step);
    // Asks whether to save its document if that has changes. The last one closes the window.
    void closeTab(int index);

    // Gives the tab to another window, at this index there, with all it has: undo steps, zoom, place,
    // selection, and a save or copy under way. A new document without anything in it that is shown
    // there makes room. The last one closes the window it leaves. Within the same window the tab
    // only changes its place. False: it stays, as a file is being read in one of them.
    bool moveTab(int index, DocumentTabs &to, int toIndex);

    // A new, empty document, or one from a file, which they ask for. It comes in a tab of its own
    // beside the one shown, unless that is a new document without anything in it, which it
    // replaces. A file open already is shown where it is; that of the document shown is read again.
    void newFile();
    void openFile();
    void importXournal();
    // Shows the tab of this file, if one has it.
    bool showFile(const QString &fileName);
    // Whether one has it.
    bool hasFile(const QString &fileName) const;
    // What openFile() asks of a file no tab has: true if another window does, which then comes to
    // the front.
    void setShownElsewhere(std::function<bool(const QString &fileName)> shownElsewhere);

    // The session reading a file, if one is.
    DocumentSession *reading() const;
    bool isModified() const;
    // Before the window goes: asks for each document with changes, showing it, whether to save it.
    // False: all stay, and none is discarded.
    bool maybeSaveAll();
    // The window goes, after maybeSaveAll(): discards what was to be, and writes no more copies.
    void letGoAll();
    // It stays after all.
    void forgetDiscards();
    // Ends what is being drawn or written in each.
    void finishEditing();
    // The user went to another window.
    void windowLeft();

signals:
    // A document's canvas is made, or comes from another window, and then its session: here the window connects to them, in this
    // order, so that it shows a change of the canvas before the session tells anything about it.
    void canvasMade(Widget *canvas);
    void sessionMade(DocumentSession *session);
    // They went to another window: here this one disconnects from them.
    void canvasLeft(Widget *canvas);
    void sessionLeft(DocumentSession *session);
    void countChanged(int count);
    // Another document is the one shown. It is laid out only after this.
    void shownChanged();

private:
    struct Tab {
        QAbstractScrollArea *area = nullptr;
        Widget *canvas = nullptr;
        DocumentSession *session = nullptr;
    };

    Tab makeTab();
    // Connects a tab to what it is here: its name on the bar, and the pen that others wait for.
    void connectTab(const Tab &tab);
    void disconnectTab(const Tab &tab);
    // Deletes its widgets and session, once nothing runs in them any more.
    static void dropTab(const Tab &tab);
    void insertTab(int index, const Tab &tab);
    // Off the bar and the stack; it is not the one shown.
    void removeTab(int index);
    // One from another window.
    void takeTab(const Tab &tab, int index);
    // Shows the document of this tab, which the bar has as its current one already.
    void show(int index);
    // Opens a document by work, in the tab shown if that is free, or in a new one, which comes to
    // the bar once it has its document.
    void openBy(const std::function<void(DocumentSession &session)> &work);
    int indexOf(const QString &fileName) const;
    int indexOfSession(const DocumentSession *session) const;
    void updateTitle(const DocumentSession *session);
    // The pen may be up: what the sessions have to tell or ask waited for it.
    void tellHeld();

    QMainWindow &m_window;
    QTabBar *m_bar;
    QStackedWidget *m_stack;
    std::vector<Tab> m_tabs; // in the order of the bar
    Tab m_shown;
    QPointer<DocumentSession> m_opening; // of a document that has no tab yet
    std::function<bool(const QString &fileName)> m_shownElsewhere;
};

#endif // DOCUMENTTABS_H
