// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/recoverydialog.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

RecoveryDialog::RecoveryDialog(QString folder, std::vector<QInkDoc::Recovery::Leftover> leftovers, QWidget *parent)
    : QDialog(parent)
    , m_folder(std::move(folder))
    , m_leftovers(std::move(leftovers))
    , m_list(new QListWidget(this))
{
    setWindowTitle(tr("Unsaved Work"));
    auto intro = new QLabel(tr("QInk closed before these documents were saved. Restore them?"), this);
    intro->setWordWrap(true);

    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (const QInkDoc::Recovery::Leftover &leftover : m_leftovers) {
        const QString name = leftover.info.docName.isEmpty() ? tr("Untitled") : leftover.info.docName;
        const QString file = leftover.info.original.isEmpty() ? tr("never saved") : QDir::toNativeSeparators(leftover.info.original);
        const QString when = QLocale().toString(leftover.info.written.toLocalTime(), QLocale::ShortFormat);
        auto item = new QListWidgetItem(tr("%1 (%2), %3").arg(name, file, when), m_list);
        item->setSelected(true);
    }

    auto buttons = new QDialogButtonBox(this);
    QPushButton *restore = buttons->addButton(tr("Restore"), QDialogButtonBox::AcceptRole);
    restore->setObjectName(QStringLiteral("restoreButton"));
    restore->setDefault(true);
    QPushButton *discard = buttons->addButton(tr("Discard"), QDialogButtonBox::DestructiveRole);
    discard->setObjectName(QStringLiteral("discardButton"));
    QPushButton *later = buttons->addButton(tr("Later"), QDialogButtonBox::RejectRole);
    later->setObjectName(QStringLiteral("laterButton"));

    connect(restore, &QPushButton::clicked, this, [this]() {
        m_toRestore = takeSelected();
        accept();
    });
    connect(discard, &QPushButton::clicked, this, [this]() {
        for (const QInkDoc::Recovery::Leftover &leftover : takeSelected()) {
            QInkDoc::Recovery::discardLeftover(m_folder, leftover);
        }
        if (m_list->count() == 0) {
            reject();
        }
    });
    connect(later, &QPushButton::clicked, this, &QDialog::reject);
    const auto chosen = [this, restore, discard]() {
        const bool any = !m_list->selectedItems().isEmpty();
        restore->setEnabled(any);
        discard->setEnabled(any);
    };
    connect(m_list, &QListWidget::itemSelectionChanged, this, chosen);
    chosen();

    auto layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_list);
    layout->addWidget(buttons);
}

std::vector<QInkDoc::Recovery::Leftover> RecoveryDialog::toRestore() const
{
    return m_toRestore;
}

std::vector<QInkDoc::Recovery::Leftover> RecoveryDialog::takeSelected()
{
    std::vector<QInkDoc::Recovery::Leftover> taken;
    for (int row = m_list->count() - 1; row >= 0; --row) {
        if (m_list->item(row)->isSelected()) {
            taken.insert(taken.begin(), m_leftovers.at(size_t(row)));
            m_leftovers.erase(m_leftovers.begin() + row);
            delete m_list->takeItem(row);
        }
    }
    return taken;
}
