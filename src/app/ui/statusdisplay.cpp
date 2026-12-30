// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/statusdisplay.h"
#include "app/ui/statustext.h"
#include "core/model/page.h"

#include <QPixmap>
#include <QStatusBar>

void StatusDisplay::addTo(QStatusBar &bar)
{
    m_statusStatus.setObjectName(QStringLiteral("hintStatus"));
    m_toolStatus.setObjectName(QStringLiteral("toolStatus"));
    m_colorStatus.setObjectName(QStringLiteral("colorStatus"));
    m_toolDetailStatus.setObjectName(QStringLiteral("toolDetailStatus"));
    m_pageStatus.setObjectName(QStringLiteral("pageStatus"));
    m_savedStatus.setObjectName(QStringLiteral("savedStatus"));
    m_savedStatus.reserveFor({tr("Saved"), tr("Unsaved"), tr("New")});
    const auto gap = [] {
        auto space = new QWidget();
        space->setFixedWidth(10);
        return space;
    };
    bar.addPermanentWidget(&m_statusStatus);
    bar.addPermanentWidget(gap());
    bar.addPermanentWidget(&m_toolStatus);
    bar.addPermanentWidget(&m_colorStatus);
    bar.addPermanentWidget(&m_toolDetailStatus);
    bar.addPermanentWidget(gap());
    bar.addPermanentWidget(&m_pageStatus);
    bar.addPermanentWidget(gap());
    m_copyStatus.setObjectName(QStringLiteral("copyStatus"));
    m_copyStatus.setText(tr("No recovery copy"));
    m_copyStatus.hide();
    bar.addPermanentWidget(&m_copyStatus);
    bar.addPermanentWidget(&m_savedStatus);
}

void StatusDisplay::showHint(const QString &hint)
{
    m_statusStatus.setText(hint);
}

void StatusDisplay::showTool(const QString &name, Tool tool, const PenStyle &pen, bool pressure)
{
    m_toolStatus.setText(name);
    if (pen.color != m_colorShown || m_colorStatus.pixmap().isNull()) {
        QPixmap swatch(16, 16);
        swatch.fill(pen.color);
        m_colorStatus.setPixmap(swatch);
        m_colorShown = pen.color;
    }
    m_colorStatus.setVisible(StatusText::usesColor(tool));
    m_toolDetailStatus.setText(StatusText::toolDetails(tool, pen, pressure));
}

void StatusDisplay::showPage(size_t pageNum, size_t pageCount, const QInkDoc::Page &page, qreal zoom)
{
    m_pageStatus.setText(
        tr("Page %1 / %2 · %3 · %4%").arg(pageNum + 1).arg(pageCount).arg(StatusText::paperName(QSizeF(page.width(), page.height()))).arg(qRound(zoom * 100)));
}

void StatusDisplay::showSaved(Saved saved, bool copiesFail)
{
    m_copyStatus.setVisible(copiesFail);
    switch (saved) {
    case Saved::Saving:
        m_savedStatus.setText(tr("Saving…"));
        break;
    case Saved::Unsaved:
        m_savedStatus.setText(tr("Unsaved"));
        break;
    case Saved::New:
        m_savedStatus.setText(tr("New"));
        break;
    case Saved::Saved:
        m_savedStatus.setText(tr("Saved"));
        break;
    }
}

void StatusDisplay::setCopyFailure(const QString &message)
{
    m_copyStatus.setToolTip(message);
}
