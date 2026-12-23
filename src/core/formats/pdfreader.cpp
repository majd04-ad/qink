// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/pdfreader.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QVariant>

#include <poppler-qt6.h>
#include <poppler-version.h>

namespace QInkDoc::Pdf
{

namespace
{

// The document, unlocked with the password if it needs one; null if poppler cannot read it. poppler
// reads it through buffer, from data itself (loadFromData would copy it): buffer must outlive the
// document.
std::unique_ptr<Poppler::Document> load(const QByteArray &data, const QByteArray &password, std::unique_ptr<QBuffer> &buffer)
{
    buffer = std::make_unique<QBuffer>();
    buffer->setData(data); // shared, never changed
    if (!buffer->open(QIODevice::ReadOnly)) {
        return nullptr;
    }
    std::unique_ptr<Poppler::Document> document = Poppler::Document::load(buffer.get(), password, password);
    if (document) {
        document->setRenderHint(Poppler::Document::Antialiasing, true);
        document->setRenderHint(Poppler::Document::TextAntialiasing, true);
    }
    return document;
}

// poppler's question while drawing: stop now? The payload is the std::atomic<bool> to read.
bool aborted(const QVariant &payload)
{
    return reinterpret_cast<const std::atomic<bool> *>(payload.value<quintptr>())->load();
}

}

QString libraryVersion()
{
    return Poppler::Version::string();
}

Opened inspect(const QByteArray &data, const QByteArray &password, LoadProgress *progress)
{
    std::unique_ptr<QBuffer> buffer;
    const std::unique_ptr<Poppler::Document> document = load(data, password, buffer);
    if (!document) {
        return {};
    }
    if (document->isLocked()) {
        return {password.isEmpty() ? OpenStatus::NeedsPassword : OpenStatus::WrongPassword, {}};
    }
    const int count = document->numPages();
    if (count <= 0) {
        return {};
    }
    Opened opened{OpenStatus::Ok, {}};
    opened.pageSizes.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const std::unique_ptr<Poppler::Page> page = document->page(i);
        const QSizeF size = page ? page->pageSizeF() : QSizeF();
        if (!(size.width() > 0 && size.height() > 0)) {
            return {};
        }
        opened.pageSizes.push_back(size);
        if (progress) {
            progress->report(static_cast<qreal>(i + 1) / count);
            if (progress->cancelled()) {
                return {};
            }
        }
    }
    return opened;
}

OpenedFile open(QByteArray data, const QString &name, const PasswordPrompt &prompt, LoadProgress *progress)
{
    QByteArray password;
    Opened opened = inspect(data, {}, progress);
    while (opened.status == OpenStatus::NeedsPassword || opened.status == OpenStatus::WrongPassword) {
        const std::optional<QByteArray> answer = prompt ? prompt(QFileInfo(name).fileName(), opened.status == OpenStatus::WrongPassword) : std::nullopt;
        if (!answer) {
            return {nullptr, {}, true};
        }
        password = *answer;
        opened = inspect(data, password, progress);
        // PDFs encrypted before PDF 2.0 take their password in Latin-1; the answer is UTF-8.
        const QString text = QString::fromUtf8(password);
        const QByteArray latin1 = text.toLatin1();
        if (opened.status == OpenStatus::WrongPassword && latin1 != password && QString::fromLatin1(latin1) == text) {
            Opened inLatin1 = inspect(data, latin1, progress);
            if (inLatin1.status == OpenStatus::Ok) {
                password = latin1;
                opened = std::move(inLatin1);
            }
        }
        if (opened.status == OpenStatus::NeedsPassword) {
            opened.status = OpenStatus::WrongPassword; // an empty answer is a wrong one
        }
    }
    if (progress && progress->cancelled()) {
        return {nullptr, {}, true};
    }
    if (opened.status != OpenStatus::Ok) {
        return {};
    }
    const int pageCount = static_cast<int>(opened.pageSizes.size());
    return {makePdfSource(std::move(data), name, password, pageCount), std::move(opened.pageSizes), false};
}

OpenedFile openFile(const QString &fileName, const PasswordPrompt &prompt, LoadProgress *progress)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return open(file.readAll(), fileName, prompt, progress);
}

Reader::Reader(PdfRef source)
    : m_source(std::move(source))
{
}

Reader::~Reader() = default;

const PdfRef &Reader::source() const
{
    return m_source;
}

QImage Reader::render(int pageIndex, QSize size, const std::atomic<bool> *abort)
{
    if (!m_opened) {
        m_opened = true;
        m_document = load(m_source->data, m_source->password, m_buffer);
        if (m_document && m_document->isLocked()) {
            m_document.reset();
        }
    }
    if (!m_document || pageIndex < 0 || pageIndex >= m_document->numPages() || size.isEmpty()) {
        return QImage();
    }
    const std::unique_ptr<Poppler::Page> page = m_document->page(pageIndex);
    if (!page) {
        return QImage();
    }
    const QSizeF points = page->pageSizeF();
    if (!(points.width() > 0 && points.height() > 0)) {
        return QImage();
    }
    const double xres = 72.0 * size.width() / points.width();
    const double yres = 72.0 * size.height() / points.height();
    QImage image = abort ? page->renderToImage(xres,
                                               yres,
                                               -1,
                                               -1,
                                               -1,
                                               -1,
                                               Poppler::Page::Rotate0,
                                               nullptr,
                                               nullptr,
                                               aborted,
                                               QVariant::fromValue(reinterpret_cast<quintptr>(abort)))
                         : page->renderToImage(xres, yres);
    if (image.isNull() || (abort && *abort)) {
        return QImage(); // stopped: what poppler drew so far is no picture of the page
    }
    // poppler rounds the page's size its own way: a pixel more or less is stretched away.
    if (image.size() != size) {
        image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

}
