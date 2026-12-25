#pragma once

#include <cassert>
#include <cstddef>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bbcore {

// Fixed-capacity vector whose element storage lives inside the object itself:
// it never allocates, so it works in freestanding/embedded contexts and its
// address never changes. Unlike SmallVec, which spills into a heap vector once
// the inline capacity is exceeded, StaticVector simply refuses to grow past N:
// pushBack returns false and emplaceBack returns nullptr when full.
//
// T does not need to be default constructible, and its destructor must not
// throw (clear() is noexcept). Elements are constructed in place and destroyed
// in reverse order; the container is copyable and movable when T is. Copy and
// move assignment provide the basic exception guarantee: if constructing an
// element throws, the destination container is cleared (left empty). Mutating
// methods use lowerCamelCase (pushBack, emplaceBack, popBack) to distinguish
// their non-STL bool / T* return semantics from std::vector.
template <typename T, std::size_t N>
class StaticVector {
    static_assert(!std::is_reference<T>::value, "StaticVector does not hold references");

public:
    using value_type = T;
    using size_type = std::size_t;
    using iterator = T*;
    using const_iterator = const T*;

    enum : size_type { kCapacity = N };

    StaticVector() noexcept : m_size(0) {}

    StaticVector(const StaticVector& other) : m_size(0) { copyFrom(other); }

    StaticVector(StaticVector&& other) noexcept(std::is_nothrow_move_constructible<T>::value)
        : m_size(0) {
        moveFrom(other);
    }

    ~StaticVector() { clear(); }

    StaticVector& operator=(const StaticVector& other) {
        if (this != &other) {
            clear();
            copyFrom(other);
        }
        return *this;
    }

    StaticVector& operator=(StaticVector&& other) noexcept(
        std::is_nothrow_move_constructible<T>::value) {
        if (this != &other) {
            clear();
            moveFrom(other);
        }
        return *this;
    }

    size_type size() const noexcept { return m_size; }
    size_type capacity() const noexcept { return N; }
    bool empty() const noexcept { return m_size == 0; }
    bool full() const noexcept { return m_size == N; }

    T* data() noexcept { return reinterpret_cast<T*>(m_storage); }
    const T* data() const noexcept { return reinterpret_cast<const T*>(m_storage); }

    iterator begin() noexcept { return data(); }
    iterator end() noexcept { return data() + m_size; }
    const_iterator begin() const noexcept { return data(); }
    const_iterator end() const noexcept { return data() + m_size; }
    const_iterator cbegin() const noexcept { return data(); }
    const_iterator cend() const noexcept { return data() + m_size; }

    T& operator[](size_type index) noexcept {
        assert(index < m_size);
        return data()[index];
    }
    const T& operator[](size_type index) const noexcept {
        assert(index < m_size);
        return data()[index];
    }

    T& at(size_type index) {
        if (index >= m_size) {
            throw std::out_of_range("StaticVector::at: index out of range");
        }
        return data()[index];
    }

    const T& at(size_type index) const {
        if (index >= m_size) {
            throw std::out_of_range("StaticVector::at: index out of range");
        }
        return data()[index];
    }

    T& front() noexcept {
        assert(m_size > 0);
        return data()[0];
    }
    const T& front() const noexcept {
        assert(m_size > 0);
        return data()[0];
    }
    T& back() noexcept {
        assert(m_size > 0);
        return data()[m_size - 1];
    }
    const T& back() const noexcept {
        assert(m_size > 0);
        return data()[m_size - 1];
    }

    // Returns false (and leaves the container untouched) when already full.
    bool pushBack(const T& value) { return emplaceBack(value) != nullptr; }
    bool pushBack(T&& value) { return emplaceBack(std::move(value)) != nullptr; }

    // Returns nullptr when already full. m_size is bumped only after the
    // element is fully constructed, so a throwing constructor leaves the
    // container unchanged.
    template <typename... Args>
    T* emplaceBack(Args&&... args) {
        if (m_size == N) {
            return nullptr;
        }
        new (slot(m_size)) T(std::forward<Args>(args)...);
        ++m_size;
        return slot(m_size - 1);
    }

    // Precondition: !empty().
    void popBack() {
        assert(m_size > 0);
        --m_size;
        slot(m_size)->~T();
    }

    void clear() noexcept {
        while (m_size > 0) {
            --m_size;
            slot(m_size)->~T();
        }
    }

private:
    T* slot(size_type index) noexcept { return reinterpret_cast<T*>(m_storage) + index; }
    const T* slot(size_type index) const noexcept {
        return reinterpret_cast<const T*>(m_storage) + index;
    }

    void copyFrom(const StaticVector& other) {
        try {
            for (; m_size < other.m_size; ++m_size) {
                new (slot(m_size)) T(*other.slot(m_size));
            }
        } catch (...) {
            clear();
            throw;
        }
    }

    void moveFrom(StaticVector& other) {
        try {
            for (; m_size < other.m_size; ++m_size) {
                new (slot(m_size)) T(std::move(*other.slot(m_size)));
            }
        } catch (...) {
            clear();
            throw;
        }
        other.clear();
    }

    // N == 0 still needs a valid (non-zero length) array, hence the fallback.
    alignas(T) unsigned char m_storage[(N ? N : 1) * sizeof(T)];
    size_type m_size;
};

} // namespace bbcore
