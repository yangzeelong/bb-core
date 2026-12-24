#pragma once

#include <cstddef>
#include <functional>
#include <iterator>
#include <list>
#include <type_traits>
#include <utility>

#include "bbcore/collections/HashMap.hpp"
#include "bbcore/stdx/Optional.hpp"

namespace bbcore {

// Least-recently-used cache: a doubly linked list ordered from most to least
// recently used (front is the most recent entry) paired with a hash map from
// key to the list node. `get` and updating `put` move the entry to the front;
// `put` on a full cache evicts the entry at the back.
//
// K must be copyable: the lookup map stores its own copy of every key next to
// the list iterator. `get` returns a copy, so V must be copyable as well;
// move-only values can still be stored and updated through `put`.
template <typename K, typename V, typename Hash = std::hash<K>, typename Equal = std::equal_to<K>>
class LruCache {
public:
    using key_type = K;
    using mapped_type = V;
    using size_type = std::size_t;
    using value_type = std::pair<K, V>;
    using list_type = std::list<value_type>;
    using list_iterator = typename list_type::iterator;

    explicit LruCache(size_type capacity) : m_capacity(capacity) {}

    LruCache(const LruCache& other) : m_entries(other.m_entries), m_capacity(other.m_capacity) {
        rebuildLookup();
    }

    LruCache(LruCache&& other) noexcept(std::is_nothrow_move_constructible<Hash>::value &&
                                        std::is_nothrow_move_constructible<Equal>::value)
        : m_entries(std::move(other.m_entries)), m_lookup(std::move(other.m_lookup)),
          m_capacity(other.m_capacity) {
        other.m_entries.clear();
        other.m_lookup.clear();
        other.m_capacity = 0;
    }

    LruCache& operator=(const LruCache& other) {
        if (this != &other) {
            LruCache copy(other);
            swap(copy);
        }
        return *this;
    }

    LruCache& operator=(LruCache&& other) noexcept(std::is_nothrow_move_assignable<Hash>::value &&
                                                  std::is_nothrow_move_assignable<Equal>::value) {
        if (this != &other) {
            m_entries = std::move(other.m_entries);
            m_lookup = std::move(other.m_lookup);
            m_capacity = other.m_capacity;
            other.m_entries.clear();
            other.m_lookup.clear();
            other.m_capacity = 0;
        }
        return *this;
    }

    // Returns a copy of the value and marks the entry as most recently used.
    // Returns nullOpt when the key is absent.
    Optional<V> get(const K& key) {
        typename BaseMap::iterator found = m_lookup.find(key);
        if (found == m_lookup.end()) {
            return nullOpt;
        }
        const list_iterator entry = found->second;
        m_entries.splice(m_entries.begin(), m_entries, entry);
        return Optional<V>(entry->second);
    }

    // Inserts or updates the entry and marks it as most recently used. Evicts
    // the least recently used entry when the cache is full; a cache with zero
    // capacity stores nothing.
    void put(K key, V value) {
        if (m_capacity == 0) {
            return;
        }
        typename BaseMap::iterator found = m_lookup.find(key);
        if (found != m_lookup.end()) {
            const list_iterator entry = found->second;
            entry->second = std::move(value);
            m_entries.splice(m_entries.begin(), m_entries, entry);
            return;
        }
        if (m_entries.size() == m_capacity) {
            evictLeastRecent();
        }
        m_entries.emplace_front(std::move(key), std::move(value));
        try {
            m_lookup.insert(m_entries.front().first, m_entries.begin());
        } catch (...) {
            // Keep the list and the lookup map consistent if the map insert
            // fails.
            m_entries.pop_front();
            throw;
        }
    }

    bool contains(const K& key) const { return m_lookup.contains(key); }

    bool erase(const K& key) {
        typename BaseMap::iterator found = m_lookup.find(key);
        if (found == m_lookup.end()) {
            return false;
        }
        m_entries.erase(found->second);
        m_lookup.erase(key);
        return true;
    }

    void clear() noexcept {
        m_entries.clear();
        m_lookup.clear();
    }

    size_type size() const noexcept { return m_entries.size(); }
    bool empty() const noexcept { return m_entries.empty(); }
    size_type capacity() const noexcept { return m_capacity; }

    // Not noexcept: the lookup map swaps the user-provided Hash/Equal through
    // ADL, and a user-provided swap may throw.
    void swap(LruCache& other) {
        // Swapping the lists keeps iterators pointing at the same elements
        // (std::list::swap just relinks nodes), so swapping the lookup maps
        // together with them keeps both caches consistent.
        m_entries.swap(other.m_entries);
        m_lookup.swap(other.m_lookup);
        std::swap(m_capacity, other.m_capacity);
    }

private:
    using BaseMap = HashMap<K, list_iterator, Hash, Equal>;

    void rebuildLookup() {
        m_lookup.clear();
        for (list_iterator entry = m_entries.begin(); entry != m_entries.end(); ++entry) {
            m_lookup.insert(entry->first, entry);
        }
    }

    void evictLeastRecent() {
        const list_iterator last = std::prev(m_entries.end());
        m_lookup.erase(last->first);
        m_entries.erase(last);
    }

    list_type m_entries;
    BaseMap m_lookup;
    size_type m_capacity;
};

} // namespace bbcore
