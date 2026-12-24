#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bbcore {

// Flat hash map: open addressing with linear probing, a power-of-two slot
// array, tombstone deletion and a load factor capped at 0.75. Keys and values
// live in one contiguous array, so lookup and iteration are cache friendly.
//
// Iterator invalidation: any insertion (including the rehash it may trigger)
// invalidates every iterator. Erase only destroys the erased entry and leaves
// a tombstone in its slot, so iterators to other entries stay valid. Never
// modify `first` through an iterator: the table would no longer find the
// entry under its stored position.
template <typename K, typename V, typename Hash = std::hash<K>, typename Equal = std::equal_to<K>>
class HashMap {
public:
    struct Entry {
        K first;
        V second;
    };

    using key_type = K;
    using mapped_type = V;
    using value_type = Entry;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using hasher = Hash;
    using key_equal = Equal;

    template <bool IsConst>
    class BasicIterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = Entry;
        using difference_type = std::ptrdiff_t;
        using pointer = typename std::conditional<IsConst, const Entry*, Entry*>::type;
        using reference = typename std::conditional<IsConst, const Entry&, Entry&>::type;

        BasicIterator() noexcept : m_map(nullptr), m_index(0) {}

        reference operator*() const noexcept { return m_map->entryAt(m_index); }
        pointer operator->() const noexcept { return &m_map->entryAt(m_index); }

        BasicIterator& operator++() noexcept {
            ++m_index;
            m_map->skipEmpty(m_index);
            return *this;
        }

        BasicIterator operator++(int) noexcept {
            BasicIterator copy(*this);
            ++(*this);
            return copy;
        }

        bool operator==(const BasicIterator& other) const noexcept {
            return m_map == other.m_map && m_index == other.m_index;
        }

        bool operator!=(const BasicIterator& other) const noexcept { return !(*this == other); }

    private:
        friend class HashMap;

        using MapPtr = typename std::conditional<IsConst, const HashMap*, HashMap*>::type;

        BasicIterator(MapPtr map, size_type index) noexcept : m_map(map), m_index(index) {}

        MapPtr m_map;
        size_type m_index;
    };

    using iterator = BasicIterator<false>;
    using const_iterator = BasicIterator<true>;

    HashMap() : m_slots(nullptr), m_capacity(0), m_size(0), m_tombstones(0), m_hash(), m_equal() {}

    HashMap(const HashMap& other)
        : m_slots(nullptr), m_capacity(0), m_size(0), m_tombstones(0),
          m_hash(other.m_hash), m_equal(other.m_equal) {
        copyFrom(other);
    }

    HashMap(HashMap&& other) noexcept(std::is_nothrow_move_constructible<Hash>::value &&
                                      std::is_nothrow_move_constructible<Equal>::value)
        : m_slots(other.m_slots), m_capacity(other.m_capacity), m_size(other.m_size),
          m_tombstones(other.m_tombstones), m_hash(std::move(other.m_hash)),
          m_equal(std::move(other.m_equal)) {
        other.m_slots = nullptr;
        other.m_capacity = 0;
        other.m_size = 0;
        other.m_tombstones = 0;
    }

    ~HashMap() { releaseSlotArray(); }

    HashMap& operator=(const HashMap& other) {
        if (this != &other) {
            HashMap copy(other);
            swap(copy);
        }
        return *this;
    }

    HashMap& operator=(HashMap&& other) noexcept(std::is_nothrow_move_assignable<Hash>::value &&
                                                 std::is_nothrow_move_assignable<Equal>::value) {
        if (this != &other) {
            releaseSlotArray();
            m_hash = std::move(other.m_hash);
            m_equal = std::move(other.m_equal);
            m_slots = other.m_slots;
            m_capacity = other.m_capacity;
            m_size = other.m_size;
            m_tombstones = other.m_tombstones;
            other.m_slots = nullptr;
            other.m_capacity = 0;
            other.m_size = 0;
            other.m_tombstones = 0;
        }
        return *this;
    }

    size_type size() const noexcept { return m_size; }
    bool empty() const noexcept { return m_size == 0; }

    // Number of hash slots. Insertions keep size() <= capacity() * 3 / 4.
    size_type capacity() const noexcept { return m_capacity; }

    void clear() noexcept {
        for (size_type index = 0; index < m_capacity; ++index) {
            if (m_slots[index].state == kFilled) {
                entryPtr(m_slots[index])->~Entry();
            }
            m_slots[index].state = kEmpty;
        }
        m_size = 0;
        m_tombstones = 0;
    }

    // Makes room for at least `count` entries in total; the current tombstones
    // are accounted for on top of `count`, so subsequent insertions do not
    // rehash. Throws std::length_error when the request cannot be represented.
    void reserve(size_type count) {
        if (count == 0) {
            return;
        }
        const size_type maxSize = (std::numeric_limits<size_type>::max)();
        const size_type required =
            count > maxSize - m_tombstones ? maxSize : count + m_tombstones;
        size_type needed = m_capacity == 0 ? kInitialCapacity : m_capacity;
        // floor(needed * 3 / 4) without overflowing needed * 3.
        while (needed / 4 * 3 + (needed % 4) * 3 / 4 < required) {
            if (needed > maxSize / 2) {
                throw std::length_error("HashMap capacity overflow");
            }
            needed *= 2;
        }
        if (needed > m_capacity) {
            rehash(needed);
        }
    }

    // Inserts a default-constructed value when the key is absent.
    V& operator[](const K& key) {
        const Probe probe = prepareInsert(key);
        if (!probe.found) {
            insertEntryAt(probe.index, key, V());
        }
        return entryAt(probe.index).second;
    }

    V& operator[](K&& key) {
        const Probe probe = prepareInsert(key);
        if (!probe.found) {
            insertEntryAt(probe.index, std::move(key), V());
        }
        return entryAt(probe.index).second;
    }

    V& at(const K& key) {
        const size_type index = findIndex(key);
        if (index == m_capacity) {
            throw std::out_of_range("HashMap::at: key not found");
        }
        return entryAt(index).second;
    }

    const V& at(const K& key) const {
        const size_type index = findIndex(key);
        if (index == m_capacity) {
            throw std::out_of_range("HashMap::at: key not found");
        }
        return entryAt(index).second;
    }

    // Inserts only when the key is absent; returns true when a new entry was
    // added and false when the existing value was left untouched.
    bool insert(K key, V value) {
        const Probe probe = prepareInsert(key);
        if (probe.found) {
            return false;
        }
        insertEntryAt(probe.index, std::move(key), std::move(value));
        return true;
    }

    // Inserts or overwrites; returns true when a new entry was added.
    bool insertOrAssign(K key, V value) {
        const Probe probe = prepareInsert(key);
        if (probe.found) {
            entryAt(probe.index).second = std::move(value);
            return false;
        }
        insertEntryAt(probe.index, std::move(key), std::move(value));
        return true;
    }

    bool contains(const K& key) const { return findIndex(key) != m_capacity; }

    bool erase(const K& key) {
        const size_type index = findIndex(key);
        if (index == m_capacity) {
            return false;
        }
        Slot& slot = m_slots[index];
        entryPtr(slot)->~Entry();
        slot.state = kTombstone;
        --m_size;
        ++m_tombstones;
        return true;
    }

    iterator find(const K& key) { return iterator(this, findIndex(key)); }
    const_iterator find(const K& key) const { return const_iterator(this, findIndex(key)); }

    iterator begin() noexcept {
        size_type index = 0;
        skipEmpty(index);
        return iterator(this, index);
    }

    iterator end() noexcept { return iterator(this, m_capacity); }

    const_iterator begin() const noexcept {
        size_type index = 0;
        skipEmpty(index);
        return const_iterator(this, index);
    }

    const_iterator end() const noexcept { return const_iterator(this, m_capacity); }

    const_iterator cbegin() const noexcept { return begin(); }
    const_iterator cend() const noexcept { return end(); }

    // Not noexcept: the stored hasher/equality objects are swapped through
    // ADL, and a user-provided swap may throw.
    void swap(HashMap& other) {
        using std::swap;
        swap(m_slots, other.m_slots);
        swap(m_capacity, other.m_capacity);
        swap(m_size, other.m_size);
        swap(m_tombstones, other.m_tombstones);
        swap(m_hash, other.m_hash);
        swap(m_equal, other.m_equal);
    }

private:
    enum State : std::uint8_t { kEmpty = 0, kFilled = 1, kTombstone = 2 };

    enum : size_type { kInitialCapacity = 8 };

    struct Slot {
        typename std::aligned_storage<sizeof(Entry), alignof(Entry)>::type storage;
        State state;
    };

    struct Probe {
        size_type index;
        bool found;
    };

    static Entry* entryPtr(Slot& slot) noexcept {
        return reinterpret_cast<Entry*>(&slot.storage);
    }

    static const Entry* entryPtr(const Slot& slot) noexcept {
        return reinterpret_cast<const Entry*>(&slot.storage);
    }

    Entry& entryAt(size_type index) noexcept { return *entryPtr(m_slots[index]); }
    const Entry& entryAt(size_type index) const noexcept { return *entryPtr(m_slots[index]); }

    size_type hashKey(const K& key) const { return static_cast<size_type>(m_hash(key)); }

    void skipEmpty(size_type& index) const noexcept {
        while (index < m_capacity && m_slots[index].state != kFilled) {
            ++index;
        }
    }

    // Requires m_capacity > 0. Returns the filled slot when the key is present,
    // otherwise the slot where the key should be stored (the first tombstone on
    // the probe chain, or the empty slot that ends it).
    Probe probeKey(const K& key) const {
        assert(m_capacity > 0);
        const size_type mask = m_capacity - 1;
        size_type index = hashKey(key) & mask;
        size_type firstTombstone = m_capacity;
        for (;;) {
            const State state = m_slots[index].state;
            if (state == kEmpty) {
                return Probe{firstTombstone == m_capacity ? index : firstTombstone, false};
            }
            if (state == kFilled && m_equal(entryAt(index).first, key)) {
                return Probe{index, true};
            }
            if (state == kTombstone && firstTombstone == m_capacity) {
                firstTombstone = index;
            }
            index = (index + 1) & mask;
        }
    }

    // Returns m_capacity when the key is absent (which also equals end()'s
    // index), otherwise the index of the filled slot holding the entry.
    size_type findIndex(const K& key) const {
        if (m_size == 0) {
            return m_capacity;
        }
        const Probe probe = probeKey(key);
        return probe.found ? probe.index : m_capacity;
    }

    template <typename KeyArg, typename ValueArg>
    void insertEntryAt(size_type index, KeyArg&& key, ValueArg&& value) {
        Slot& slot = m_slots[index];
        ::new (static_cast<void*>(&slot.storage))
            Entry{std::forward<KeyArg>(key), std::forward<ValueArg>(value)};
        if (slot.state == kTombstone) {
            --m_tombstones;
        }
        slot.state = kFilled;
        ++m_size;
    }

    // Probes for `key`; when absent, ensures the table can accept one new entry
    // (growing or clearing tombstones) and returns the resulting insertion slot.
    // Updating an existing key never rehashes, so pointers to existing entries
    // stay valid.
    Probe prepareInsert(const K& key) {
        if (m_capacity == 0) {
            rehash(kInitialCapacity);
        }
        const Probe probe = probeKey(key);
        if (probe.found) {
            return probe;
        }
        if ((m_size + 1) * 4 > m_capacity * 3) {
            if (m_capacity > (std::numeric_limits<size_type>::max)() / 2) {
                throw std::length_error("HashMap capacity overflow");
            }
            rehash(m_capacity * 2);
        } else if ((m_size + m_tombstones + 1) * 4 > m_capacity * 3) {
            // The live entries still fit, so the same capacity just drops the
            // tombstones along the way.
            rehash(m_capacity);
        } else {
            return probe;
        }
        return probeKey(key);
    }

    static void destroySlotArray(Slot* slots, size_type capacity) noexcept {
        if (slots == nullptr) {
            return;
        }
        for (size_type index = 0; index < capacity; ++index) {
            if (slots[index].state == kFilled) {
                entryPtr(slots[index])->~Entry();
            }
        }
        delete[] slots;
    }

    void releaseSlotArray() noexcept {
        destroySlotArray(m_slots, m_capacity);
        m_slots = nullptr;
        m_capacity = 0;
        m_size = 0;
        m_tombstones = 0;
    }

    void rehash(size_type newCapacity) {
        Slot* newSlots = new Slot[newCapacity]();
        const size_type mask = newCapacity - 1;
        const size_type oldCapacity = m_capacity;
        Slot* oldSlots = m_slots;
        size_type newSize = 0;
        try {
            for (size_type i = 0; i < oldCapacity; ++i) {
                if (oldSlots[i].state != kFilled) {
                    continue;
                }
                Entry* entry = entryPtr(oldSlots[i]);
                size_type index = hashKey(entry->first) & mask;
                while (newSlots[index].state == kFilled) {
                    index = (index + 1) & mask;
                }
                // move_if_noexcept keeps the old table intact for
                // copy-constructible types when a throwing move constructor
                // would otherwise leave moved-from entries behind. Move-only
                // types with a throwing move keep the usual basic guarantee.
                ::new (static_cast<void*>(&newSlots[index].storage))
                    Entry(std::move_if_noexcept(*entry));
                newSlots[index].state = kFilled;
                ++newSize;
            }
        } catch (...) {
            destroySlotArray(newSlots, newCapacity);
            throw;
        }
        releaseSlotArray();
        m_slots = newSlots;
        m_capacity = newCapacity;
        m_size = newSize;
        m_tombstones = 0;
    }

    void copyFrom(const HashMap& other) {
        if (other.m_capacity == 0) {
            return;
        }
        const size_type capacity = other.m_capacity;
        const size_type mask = capacity - 1;
        Slot* newSlots = new Slot[capacity]();
        try {
            for (size_type i = 0; i < capacity; ++i) {
                if (other.m_slots[i].state != kFilled) {
                    continue;
                }
                const Entry& entry = other.entryAt(i);
                size_type index = hashKey(entry.first) & mask;
                while (newSlots[index].state == kFilled) {
                    index = (index + 1) & mask;
                }
                ::new (static_cast<void*>(&newSlots[index].storage)) Entry(entry);
                newSlots[index].state = kFilled;
            }
        } catch (...) {
            destroySlotArray(newSlots, capacity);
            throw;
        }
        m_slots = newSlots;
        m_capacity = capacity;
        m_size = other.m_size;
        m_tombstones = 0;
    }

    Slot* m_slots;
    size_type m_capacity;
    size_type m_size;
    size_type m_tombstones;
    Hash m_hash;
    Equal m_equal;
};

} // namespace bbcore
