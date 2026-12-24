#pragma once

#include <cstddef>
#include <functional>
#include <iterator>
#include <utility>

#include "bbcore/collections/HashMap.hpp"

namespace bbcore {

// Flat hash set built on HashMap: keys live in a contiguous slot array with
// linear probing and tombstone deletion. Iterators are read-only, so keys
// cannot be modified while they are in the set. The usual iterator invalidation
// rules of HashMap apply: insertion/rehash invalidates all iterators, erase
// only invalidates the iterator to the erased key.
template <typename K, typename Hash = std::hash<K>, typename Equal = std::equal_to<K>>
class HashSet {
public:
    using key_type = K;
    using value_type = K;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;

private:
    struct Dummy {};

    using BaseMap = HashMap<K, Dummy, Hash, Equal>;

public:
    class const_iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = K;
        using difference_type = std::ptrdiff_t;
        using pointer = const K*;
        using reference = const K&;

        const_iterator() noexcept : m_inner() {}

        reference operator*() const noexcept { return m_inner->first; }
        pointer operator->() const noexcept { return &m_inner->first; }

        const_iterator& operator++() noexcept {
            ++m_inner;
            return *this;
        }

        const_iterator operator++(int) noexcept {
            const_iterator copy(*this);
            ++(*this);
            return copy;
        }

        bool operator==(const const_iterator& other) const noexcept { return m_inner == other.m_inner; }
        bool operator!=(const const_iterator& other) const noexcept { return !(*this == other); }

    private:
        friend class HashSet;

        explicit const_iterator(typename BaseMap::const_iterator inner) noexcept : m_inner(inner) {}

        typename BaseMap::const_iterator m_inner;
    };

    // Keys are immutable once inserted, so the mutable iterator is read-only.
    using iterator = const_iterator;

    HashSet() = default;

    // The contains() probe keeps duplicate inserts from copying the key into
    // the map's by-value parameter just to be rejected.
    bool insert(const K& key) {
        if (m_map.contains(key)) {
            return false;
        }
        return m_map.insert(key, Dummy());
    }
    // Probing first also keeps a rejected duplicate from moving the caller's
    // key out from under it.
    bool insert(K&& key) {
        if (m_map.contains(key)) {
            return false;
        }
        return m_map.insert(std::move(key), Dummy());
    }

    bool contains(const K& key) const { return m_map.contains(key); }
    bool erase(const K& key) { return m_map.erase(key); }

    size_type size() const noexcept { return m_map.size(); }
    bool empty() const noexcept { return m_map.empty(); }
    size_type capacity() const noexcept { return m_map.capacity(); }

    void clear() noexcept { m_map.clear(); }
    void reserve(size_type count) { m_map.reserve(count); }

    iterator begin() noexcept { return const_iterator(m_map.cbegin()); }
    iterator end() noexcept { return const_iterator(m_map.cend()); }
    const_iterator begin() const noexcept { return const_iterator(m_map.cbegin()); }
    const_iterator end() const noexcept { return const_iterator(m_map.cend()); }
    const_iterator cbegin() const noexcept { return const_iterator(m_map.cbegin()); }
    const_iterator cend() const noexcept { return const_iterator(m_map.cend()); }

private:
    BaseMap m_map;
};

} // namespace bbcore
