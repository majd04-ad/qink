// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RECOVERYDIALOG_H
#define RECOVERYDIALOG_H

#include "core/formats/recovery.h"

#include <QDialog>

#include <vector>

class QListWidget;

// Offers the copies of unsaved work that windows gone left behind: those selected are restored
// (Restore) or moved to discarded/ (Discard); Later keeps them for the next start.
class RecoveryDialog : public QDialog
{
    Q_OBJECT

public:
    RecoveryDialog(QString folder, std::vector<QInkDoc::Recovery::Leftover> leftovers, QWidget *parent = nullptr);

    // The leftovers chosen, once accepted.
    std::vector<QInkDoc::Recovery::Leftover> toRestore() const;

private:
    // The leftovers selected in the list, taken out of it.
    std::vector<QInkDoc::Recovery::Leftover> takeSelected();

    QString m_folder;
    std::vector<QInkDoc::Recovery::Leftover> m_leftovers; // in the list's order
    std::vector<QInkDoc::Recovery::Leftover> m_toRestore;
    QListWidget *m_list;
};

#endif // RECOVERYDIALOG_H
