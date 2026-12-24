#pragma once

// Either.hpp — a two-alternative sum type: holds either a Left<L> or a
// Right<R>. Accessing the wrong alternative throws BadEitherAccess.

#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bbcore {

class BadEitherAccess : public std::logic_error {
public:
    explicit BadEitherAccess(const char* message) : std::logic_error(message) {}
};

template <typename L, typename R>
class Either {
    static_assert(!std::is_reference<L>::value && !std::is_reference<R>::value,
                  "Either alternatives must be object types, not references");
    static_assert(!std::is_void<L>::value && !std::is_void<R>::value,
                  "Either alternatives must not be void");

public:
    using LeftType = L;
    using RightType = R;

    static Either left(const L& value) { return Either(LeftTag(), value); }
    static Either left(L&& value) { return Either(LeftTag(), std::move(value)); }
    static Either right(const R& value) { return Either(RightTag(), value); }
    static Either right(R&& value) { return Either(RightTag(), std::move(value)); }

    Either(const Either& other) : m_isLeft(other.m_isLeft), m_valid(false) {
        if (!other.m_valid) {
            return;
        }
        if (m_isLeft) {
            new (&m_storage.left) L(other.m_storage.left);
        } else {
            new (&m_storage.right) R(other.m_storage.right);
        }
        m_valid = true;
    }

    Either(Either&& other) : m_isLeft(other.m_isLeft), m_valid(false) {
        if (!other.m_valid) {
            return;
        }
        if (m_isLeft) {
            new (&m_storage.left) L(std::move(other.m_storage.left));
        } else {
            new (&m_storage.right) R(std::move(other.m_storage.right));
        }
        m_valid = true;
    }

    ~Either() { destroy(); }

    Either& operator=(const Either& other) {
        if (this == &other) {
            return *this;
        }
        if (!other.m_valid) {
            destroy();
            m_isLeft = other.m_isLeft;
            return *this;
        }
        if (m_valid && m_isLeft == other.m_isLeft) {
            if (m_isLeft) {
                m_storage.left = other.m_storage.left;
            } else {
                m_storage.right = other.m_storage.right;
            }
            return *this;
        }
        Either copy(other);
        *this = std::move(copy);
        return *this;
    }

    Either& operator=(Either&& other) {
        if (this == &other) {
            return *this;
        }
        if (!other.m_valid) {
            destroy();
            m_isLeft = other.m_isLeft;
            return *this;
        }
        if (m_valid && m_isLeft == other.m_isLeft) {
            if (m_isLeft) {
                m_storage.left = std::move(other.m_storage.left);
            } else {
                m_storage.right = std::move(other.m_storage.right);
            }
            return *this;
        }
        destroy();
        m_isLeft = other.m_isLeft;
        try {
            if (m_isLeft) {
                new (&m_storage.left) L(std::move(other.m_storage.left));
            } else {
                new (&m_storage.right) R(std::move(other.m_storage.right));
            }
        } catch (...) {
            m_valid = false;
            throw;
        }
        m_valid = true;
        return *this;
    }

    bool isValid() const noexcept { return m_valid; }
    bool isLeft() const noexcept { return m_valid && m_isLeft; }
    bool isRight() const noexcept { return m_valid && !m_isLeft; }

    L& leftValue() {
        ensureLeft();
        return m_storage.left;
    }

    const L& leftValue() const {
        ensureLeft();
        return m_storage.left;
    }

    R& rightValue() {
        ensureRight();
        return m_storage.right;
    }

    const R& rightValue() const {
        ensureRight();
        return m_storage.right;
    }

    // Calls `onLeft` with the contained Left value or `onRight` with the
    // contained Right value and returns its result. Both handlers must return
    // the same type.
    template <typename FL, typename FR>
    auto match(FL&& onLeft, FR&& onRight) & -> decltype(onLeft(std::declval<L&>())) {
        static_assert(
            std::is_same<decltype(onLeft(std::declval<L&>())),
                         decltype(onRight(std::declval<R&>()))>::value,
            "Either::match handlers must return the same type");
        if (isLeft()) {
            return onLeft(m_storage.left);
        }
        if (isRight()) {
            return onRight(m_storage.right);
        }
        throw BadEitherAccess("Either has no value");
    }

    template <typename FL, typename FR>
    auto match(FL&& onLeft, FR&& onRight) const&
        -> decltype(onLeft(std::declval<const L&>())) {
        static_assert(
            std::is_same<decltype(onLeft(std::declval<const L&>())),
                         decltype(onRight(std::declval<const R&>()))>::value,
            "Either::match handlers must return the same type");
        if (isLeft()) {
            return onLeft(m_storage.left);
        }
        if (isRight()) {
            return onRight(m_storage.right);
        }
        throw BadEitherAccess("Either has no value");
    }

private:
    struct LeftTag {};
    struct RightTag {};

    union Storage {
        char dummy;
        L left;
        R right;

        Storage() : dummy('\0') {}
        ~Storage() {}
        Storage(const Storage&) = delete;
        Storage& operator=(const Storage&) = delete;
    };

    Either(LeftTag, const L& value) : m_isLeft(true), m_valid(false) {
        new (&m_storage.left) L(value);
        m_valid = true;
    }

    Either(LeftTag, L&& value) : m_isLeft(true), m_valid(false) {
        new (&m_storage.left) L(std::move(value));
        m_valid = true;
    }

    Either(RightTag, const R& value) : m_isLeft(false), m_valid(false) {
        new (&m_storage.right) R(value);
        m_valid = true;
    }

    Either(RightTag, R&& value) : m_isLeft(false), m_valid(false) {
        new (&m_storage.right) R(std::move(value));
        m_valid = true;
    }

    void destroy() noexcept {
        if (m_valid) {
            if (m_isLeft) {
                m_storage.left.~L();
            } else {
                m_storage.right.~R();
            }
            m_valid = false;
        }
    }

    void ensureLeft() const {
        if (!m_valid || !m_isLeft) {
            throw BadEitherAccess("Either does not hold a Left value");
        }
    }

    void ensureRight() const {
        if (!m_valid || m_isLeft) {
            throw BadEitherAccess("Either does not hold a Right value");
        }
    }

    Storage m_storage;
    bool m_isLeft;
    bool m_valid;
};

}  // namespace bbcore
