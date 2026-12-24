#ifndef BB_OPTIONAL_HPP
#define BB_OPTIONAL_HPP

#include <memory>
#include <type_traits>
#include <stdexcept>
#include <utility>

template <class T>
struct is_always_false : std::false_type {};

// Detects Optional<U> so andThen can reject callables that return a plain value.
template <class T>
class Optional;

template <class T>
struct IsOptional : std::false_type {};

template <class T>
struct IsOptional<Optional<T>> : std::true_type {};

namespace {
struct OptionalNullStruct {};
} // namespace

static constexpr OptionalNullStruct nullOpt{};

// Optional is a class template that provides a way to represent an optional value.
// It can be used to avoid null pointer dereferencing and to handle cases where a value may or may not be present.
// It is similar to the Optional class in the Rust programming language.
template <class T>
class Optional {
public:
    Optional() noexcept : m_hasValue(false) {}

    Optional(const OptionalNullStruct&) noexcept : m_hasValue(false) {}

    Optional(T value) : m_hasValue(true) { new (&m_value) T(std::move(value)); }

    Optional(const Optional& other) : m_hasValue(other.m_hasValue) {
        if (m_hasValue) {
            new (&m_value) T(other.m_value);
        }
    }

    template <typename... Args, typename = typename std::enable_if<
        std::is_constructible<T, Args...>::value>::type>
    Optional(Args&&... args) : m_hasValue(true) {
        new (&m_value) T(std::forward<Args>(args)...);
    }

    Optional(Optional&& other) noexcept(std::is_nothrow_move_constructible<T>::value)
        : m_hasValue(other.m_hasValue) {
        if (m_hasValue) {
            new (&m_value) T(std::move(other.m_value));
            other.m_hasValue = false;
        }
    }

    ~Optional() {
        if (m_hasValue) {
            m_value.~T();
            m_hasValue = false;
        }
    }

    Optional& operator=(const Optional& other) {
        if (this != &other) {
            // reset() first, and flip m_hasValue only after the value has been
            // constructed: if T's copy constructor throws, *this stays empty.
            // Marking it present up front would make ~Optional destroy a value
            // that was never constructed.
            reset();
            if (other.m_hasValue) {
                new (&m_value) T(other.m_value);
                m_hasValue = true;
            }
        }
        return *this;
    }

    Optional& operator=(Optional&& other) noexcept(std::is_nothrow_move_constructible<T>::value) {
        if (this != &other) {
            reset();
            if (other.m_hasValue) {
                new (&m_value) T(std::move(other.m_value));
                m_hasValue = true;
                other.m_hasValue = false;
            }
        }
        return *this;
    }

    explicit operator bool() const noexcept { return m_hasValue; }

public:
    inline bool hasValue() const noexcept { return m_hasValue; }

    void reset() noexcept {
        if (m_hasValue) {
            m_value.~T();
            m_hasValue = false;
        }
    }

    template <class U, typename = typename std::enable_if<
        std::is_constructible<T, U>::value || std::is_assignable<T, U>::value ||
        std::is_enum<T>::value>::type>
    void reset(U&& u) {
        // Exception-safe: if construction throws, the optional is left empty.
        reset();
        new (&m_value) T(std::forward<U>(u));
        m_hasValue = true;
    }

    template <typename... Args>
    T& emplace(Args&&... args) {
        reset();
        new (&m_value) T(std::forward<Args>(args)...);
        m_hasValue = true;
        return m_value;
    }

    T const& value() const {
        if (!m_hasValue) throw std::runtime_error("Option does not contain a value");
        return m_value;
    }

    T& value() {
        if (!m_hasValue) throw std::runtime_error("Option does not contain a value");
        return m_value;
    }

    T orElse(T val) const {
        if (hasValue()) {
            return value();
        }
        return val;
    }

    // Rust-style combinators. map/andThen/filter never touch the stored value
    // when the optional is empty, so they are safe to call on an empty one.
    template <typename F>
    Optional<typename std::decay<decltype(std::declval<F&>()(std::declval<const T&>()))>::type>
    map(F&& fn) const {
        using U = typename std::decay<decltype(std::declval<F&>()(
            std::declval<const T&>()))>::type;
        if (!m_hasValue) {
            return nullOpt;
        }
        return Optional<U>(std::forward<F>(fn)(m_value));
    }

    template <typename F>
    typename std::decay<decltype(std::declval<F&>()(std::declval<const T&>()))>::type
    andThen(F&& fn) const {
        using R = typename std::decay<decltype(std::declval<F&>()(
            std::declval<const T&>()))>::type;
        static_assert(IsOptional<R>::value,
                      "andThen requires the callable to return an Optional");
        if (!m_hasValue) {
            return R();
        }
        return std::forward<F>(fn)(m_value);
    }

    template <typename P>
    Optional<T> filter(P&& pred) const {
        if (!m_hasValue || !static_cast<bool>(std::forward<P>(pred)(m_value))) {
            return nullOpt;
        }
        return *this;
    }

    // Moves the value out and leaves the optional empty. Throws like value()
    // when empty. If T's move constructor throws, the optional still reports a
    // value, but the stored object may be left moved-from.
    T take() {
        if (!m_hasValue) {
            throw std::runtime_error("Option does not contain a value");
        }
        T result(std::move(m_value));
        reset();
        return result;
    }

    // Replaces the contents (empty or not) and returns *this. Exception-safe:
    // if construction throws, the optional is left empty.
    Optional& replace(T value) {
        reset();
        new (&m_value) T(std::move(value));
        m_hasValue = true;
        return *this;
    }

    T& operator*() { return value(); }

    T const& operator*() const { return value(); }

    T* operator->() { return &value(); }

    T const* operator->() const { return &value(); }

private:
    union {
        T m_value;
    };
    bool m_hasValue;
};

// Two optionals are equal when both are empty, or when both hold equal values.
template <class T>
bool operator==(const Optional<T>& lhs, const Optional<T>& rhs) {
    if (lhs.hasValue() != rhs.hasValue()) {
        return false;
    }
    return !lhs.hasValue() || lhs.value() == rhs.value();
}

template <class T>
bool operator!=(const Optional<T>& lhs, const Optional<T>& rhs) {
    return !(lhs == rhs);
}

template <class T>
class Optional<T*> {
    static_assert(is_always_false<T>::value, "Not Support Pointer Type Now.");
};

template <class T>
class Optional<std::reference_wrapper<T>> {
    static_assert(is_always_false<T>::value, "Not Support Reference Type Now.");
};

#endif // BB_OPTIONAL_HPP
