// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ANSWERMODALS_H
#define ANSWERMODALS_H

#include <QApplication>
#include <QDialog>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QTimer>
#include <QtTest>

#include <functional>
#include <memory>

// Closes a dialog whatever it asks, so that the exec() it runs in returns.
inline void closeModal(QWidget *modal)
{
    const QPointer<QWidget> open(modal);
    modal->close(); // as with Escape; a message box without such a button stays
    if (open && open->isVisible()) {
        if (auto *dialog = qobject_cast<QDialog *>(open.data())) {
            dialog->reject();
        }
    }
}

// Answers the modal dialogs that show next, one function each, in order, for as long as what it
// returns is kept: answers not given by then are dropped, never left to another test. A dialog its
// answer leaves open (a check in it failed, or it is not the dialog expected) is closed and the
// test fails; so does one that shows when no answer is left. Either would wait for good otherwise,
// and the tests after it would never run. Progress dialogs are not questions: they get no answer.
[[nodiscard]] inline std::unique_ptr<QTimer> answerModals(QList<std::function<void(QWidget *)>> answers)
{
    auto timer = std::make_unique<QTimer>();
    auto queue = std::make_shared<QList<std::function<void(QWidget *)>>>(std::move(answers));
    auto answered = std::make_shared<QPointer<QWidget>>();
    QObject::connect(timer.get(), &QTimer::timeout, [queue, answered]() {
        const QPointer<QWidget> modal = QApplication::activeModalWidget();
        if (!modal || modal == *answered || qobject_cast<QProgressDialog *>(modal.data())) {
            return; // none yet, or the last one answered is still closing
        }
        *answered = modal;
        const QByteArray name = modal->metaObject()->className();
        const bool expected = !queue->isEmpty();
        if (expected) {
            queue->takeFirst()(modal);
        }
        // On macOS Escape presses a message box's button a moment later, as if by hand.
        const bool left = !QTest::qWaitFor(
            [&modal]() {
                return !modal || !modal->isVisible();
            },
            1000);
        if (left) {
            closeModal(modal);
        }
        if (!expected) {
            QFAIL(("a dialog no answer was given for: " + name).constData());
        }
        QVERIFY2(!left, ("its answer left the dialog open: " + name).constData());
    });
    timer->start(10);
    return timer;
}

// Answers that press a button; the test fails if the dialog has none such.
inline std::function<void(QWidget *)> clickButton(QMessageBox::StandardButton button)
{
    return [button](QWidget *modal) {
        auto *box = qobject_cast<QMessageBox *>(modal);
        QVERIFY2(box, modal->metaObject()->className());
        QAbstractButton *found = box->button(button);
        QVERIFY2(found, qPrintable(box->text()));
        found->click();
    };
}

inline std::function<void(QWidget *)> clickNamed(const QString &buttonName)
{
    return [buttonName](QWidget *modal) {
        auto *button = modal->findChild<QPushButton *>(buttonName);
        QVERIFY2(button, modal->metaObject()->className());
        button->click();
    };
}

// Answers the next message box with button.
[[nodiscard]] inline std::unique_ptr<QTimer> answerNextMessageBox(QMessageBox::StandardButton button)
{
    return answerModals({clickButton(button)});
}

#endif // ANSWERMODALS_H
