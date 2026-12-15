// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/pagelist.h"

#include <algorithm>
#include <atomic>

namespace QInkDoc
{

PageList::PageList(std::vector<Page> pages)
{
    m_pages.reserve(pages.size());
    for (Page &page : pages) {
        m_pages.push_back(std::make_shared<Page>(std::move(page)));
    }
}

PageList::PageList(std::initializer_list<Page> pages)
{
    m_pages.reserve(pages.size());
    for (const Page &page : pages) {
        m_pages.push_back(std::make_shared<Page>(page));
    }
}

Page &PageList::edit(size_t i)
{
    std::shared_ptr<Page> &page = m_pages.at(i);
    // Pages are shared, and their counts change, only on the thread that owns the list (the GUI
    // thread): copies read on other threads are handed back to it to be freed (RecoveryWriter).
    // So a page held here alone stays so while it is changed. The fence orders the change after
    // any reads a copy freed elsewhere made, should one ever be.
    if (page.use_count() > 1) {
        page = std::make_shared<Page>(*page);
    } else {
        std::atomic_thread_fence(std::memory_order_acquire);
    }
    return *page;
}

Page &PageList::editBack()
{
    return edit(m_pages.size() - 1);
}

void PageList::push_back(Page page)
{
    m_pages.push_back(std::make_shared<Page>(std::move(page)));
}

void PageList::insert(size_t i, Page page)
{
    m_pages.insert(m_pages.begin() + static_cast<std::ptrdiff_t>(i), std::make_shared<Page>(std::move(page)));
}

void PageList::erase(size_t i)
{
    m_pages.erase(m_pages.begin() + static_cast<std::ptrdiff_t>(i));
}

void PageList::move(size_t from, size_t to)
{
    const auto at = [this](size_t i) {
        return m_pages.begin() + static_cast<std::ptrdiff_t>(i);
    };
    if (from < to) {
        std::rotate(at(from), at(from) + 1, at(to) + 1);
    } else if (to < from) {
        std::rotate(at(to), at(from), at(from) + 1);
    }
}

void PageList::clear()
{
    m_pages.clear();
}

void PageList::reserve(size_t n)
{
    m_pages.reserve(n);
}

void PageList::assign(size_t n, const Page &page)
{
    m_pages.clear();
    m_pages.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        m_pages.push_back(std::make_shared<Page>(page));
    }
}

bool PageList::shares(size_t i, const PageList &other) const
{
    return i < m_pages.size() && i < other.m_pages.size() && m_pages[i] == other.m_pages[i];
}

std::set<QString> pdfEntryNames(const PageList &pages)
{
    std::set<QString> names;
    const PdfSource *last = nullptr; // pages showing one PDF mostly follow each other
    for (const Page &page : pages) {
        if (page.hasPdf() && page.pdf().get() != last) {
            last = page.pdf().get();
            names.insert(last->entryName);
        }
    }
    return names;
}

} // namespace QInkDoc
