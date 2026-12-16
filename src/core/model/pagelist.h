// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MODEL_PAGELIST_H
#define MODEL_PAGELIST_H

#include "core/model/page.h"

#include <QString>

#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <set>
#include <vector>

namespace QInkDoc
{

// A document's pages, shared with its copies until changed: copying the list copies no page, and
// a page is copied only when it is changed while a copy still shares it (ADR 0040). Reading
// never copies; changing a page goes through edit(). Copies may be read on other threads while
// the list they came from is edited, as a save or a recovery copy reads its snapshot.
class PageList
{
public:
    // Iterates the pages, read only.
    class const_iterator
    {
    public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type = Page;
        using difference_type = std::ptrdiff_t;
        using pointer = const Page *;
        using reference = const Page &;

        const_iterator() = default;
        reference operator*() const
        {
            return **m_at;
        }
        pointer operator->() const
        {
            return m_at->get();
        }
        reference operator[](difference_type n) const
        {
            return *m_at[n];
        }
        const_iterator &operator++()
        {
            ++m_at;
            return *this;
        }
        const_iterator operator++(int)
        {
            return const_iterator(m_at++);
        }
        const_iterator &operator--()
        {
            --m_at;
            return *this;
        }
        const_iterator operator--(int)
        {
            return const_iterator(m_at--);
        }
        const_iterator &operator+=(difference_type n)
        {
            m_at += n;
            return *this;
        }
        const_iterator &operator-=(difference_type n)
        {
            m_at -= n;
            return *this;
        }
        friend const_iterator operator+(const_iterator it, difference_type n)
        {
            return it += n;
        }
        friend const_iterator operator+(difference_type n, const_iterator it)
        {
            return it += n;
        }
        friend const_iterator operator-(const_iterator it, difference_type n)
        {
            return it -= n;
        }
        friend difference_type operator-(const const_iterator &a, const const_iterator &b)
        {
            return a.m_at - b.m_at;
        }
        friend bool operator==(const const_iterator &a, const const_iterator &b) = default;
        friend auto operator<=>(const const_iterator &a, const const_iterator &b) = default;

    private:
        friend class PageList;
        using Inner = std::vector<std::shared_ptr<Page>>::const_iterator;
        explicit const_iterator(Inner at)
            : m_at(at)
        {
        }
        Inner m_at;
    };
    using iterator = const_iterator;
    using value_type = Page;
    using size_type = size_t;

    PageList() = default;
    // The pages, each owned by this list alone.
    explicit PageList(std::vector<Page> pages);
    PageList(std::initializer_list<Page> pages);

    // Reading: never copies.
    size_t size() const
    {
        return m_pages.size();
    }
    bool empty() const
    {
        return m_pages.empty();
    }
    const Page &at(size_t i) const
    {
        return *m_pages.at(i);
    }
    const Page &operator[](size_t i) const
    {
        return *m_pages[i];
    }
    const Page &front() const
    {
        return *m_pages.front();
    }
    const Page &back() const
    {
        return *m_pages.back();
    }
    const_iterator begin() const
    {
        return const_iterator(m_pages.cbegin());
    }
    const_iterator end() const
    {
        return const_iterator(m_pages.cend());
    }
    const_iterator cbegin() const
    {
        return begin();
    }
    const_iterator cend() const
    {
        return end();
    }

    // Page i, shared: it stays as it is now while the list changes (edit() copies it first), for
    // drawing it on another thread. Called on the thread that owns the list (the GUI thread), and
    // the copy is let go there too.
    std::shared_ptr<const Page> share(size_t i) const
    {
        return m_pages.at(i);
    }

    // Changing a page: copies it first if a copy of the list still shares it. Page i may then be a
    // new object: a Page & or element read from it before is the copy's, not this list's, and
    // must be read again after the change.
    Page &edit(size_t i);
    Page &editBack();

    // Changing the list.
    void push_back(Page page);
    void insert(size_t i, Page page);
    void erase(size_t i);
    // Moves page from to position to; the pages between shift by one.
    void move(size_t from, size_t to);
    void clear();
    void reserve(size_t n);
    // n blank pages (tests).
    void assign(size_t n, const Page &page);

    // Whether page i is the same object in both lists (tests, benchmark).
    bool shares(size_t i, const PageList &other) const;

private:
    std::vector<std::shared_ptr<Page>> m_pages;
};

// The entry names of the PDFs these pages show.
std::set<QString> pdfEntryNames(const PageList &pages);

} // namespace QInkDoc

#endif // MODEL_PAGELIST_H
