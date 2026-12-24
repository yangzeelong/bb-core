#pragma once

// Weak.hpp — non-owning observed reference to an object managed by
// std::shared_ptr (a Rust-style Weak<T> over std::weak_ptr<T>).

#include <memory>
#include <type_traits>
#include <utility>

namespace bbcore {

template <typename T>
class Weak {
public:
    Weak() noexcept : m_weak() {}

    Weak(const std::shared_ptr<T>& shared) noexcept : m_weak(shared) {}

    template <typename U, typename std::enable_if<std::is_convertible<U*, T*>::value, int>::type = 0>
    Weak(const std::shared_ptr<U>& shared) noexcept : m_weak(shared) {}

    Weak(const Weak&) noexcept = default;
    Weak(Weak&&) noexcept = default;
    Weak& operator=(const Weak&) noexcept = default;
    Weak& operator=(Weak&&) noexcept = default;

    Weak& operator=(const std::shared_ptr<T>& shared) noexcept {
        m_weak = shared;
        return *this;
    }

    // True when the observed object has already been destroyed.
    bool expired() const noexcept { return m_weak.expired(); }

    // Returns a shared_ptr to the observed object, or a null shared_ptr once
    // the object is gone. Thread-safe.
    std::shared_ptr<T> lock() const noexcept { return m_weak.lock(); }

    // Number of shared_ptr owners of the observed object (0 when expired).
    long useCount() const noexcept { return m_weak.use_count(); }

    void reset() noexcept { m_weak.reset(); }

    void swap(Weak& other) noexcept { m_weak.swap(other.m_weak); }

private:
    std::weak_ptr<T> m_weak;
};

}  // namespace bbcore
