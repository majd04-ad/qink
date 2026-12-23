// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef MODEL_ELEMENTLIST_H
#define MODEL_ELEMENTLIST_H

#include "core/model/element.h"

#include <cstddef>
#include <iterator>
#include <memory>
#include <vector>

namespace QInkDoc
{

// A page's elements, to read: none can be changed through it. A page is shared with the copies that
// other threads draw and write (ADR 0040), so an element changes only through Page's own functions,
// which PageList::edit() gives. A view: valid as long as the page is, and until it changes.
class ElementList
{
    using Inner = std::vector<std::unique_ptr<Element>>;

public:
    // Stands for the pointer the page holds, without the right to change what it points to.
    class Ref
    {
    public:
        explicit Ref(const Element *element)
            : m_element(element)
        {
        }
        const Element *get() const
        {
            return m_element;
        }
        const Element *operator->() const
        {
            return m_element;
        }
        const Element &operator*() const
        {
            return *m_element;
        }

    private:
        const Element *m_element;
    };

    class const_iterator
    {
    public:
        using iterator_category = std::input_iterator_tag;
        using value_type = Ref;
        using difference_type = std::ptrdiff_t;
        using pointer = void;
        using reference = Ref;

        explicit const_iterator(Inner::const_iterator at)
            : m_at(at)
        {
        }
        Ref operator*() const
        {
            return Ref(m_at->get());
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
        friend bool operator==(const const_iterator &a, const const_iterator &b) = default;

    private:
        Inner::const_iterator m_at;
    };

    // Implicit, so that a function reading elements takes a page's as well as others.
    ElementList(const Inner &elements)
        : m_elements(&elements)
    {
    }
    size_t size() const
    {
        return m_elements->size();
    }
    bool empty() const
    {
        return m_elements->empty();
    }
    Ref operator[](size_t i) const
    {
        return Ref((*m_elements)[i].get());
    }
    Ref at(size_t i) const
    {
        return Ref(m_elements->at(i).get());
    }
    Ref front() const
    {
        return Ref(m_elements->front().get());
    }
    Ref back() const
    {
        return Ref(m_elements->back().get());
    }
    const_iterator begin() const
    {
        return const_iterator(m_elements->cbegin());
    }
    const_iterator end() const
    {
        return const_iterator(m_elements->cend());
    }

private:
    const Inner *m_elements;
};

} // namespace QInkDoc

#endif // MODEL_ELEMENTLIST_H
