#pragma once

// Numeric.hpp — integer helpers that make overflow and narrowing explicit:
// gcd/lcm plus checked, narrowing and saturating casts. Failures are reported
// through `Result` instead of silently truncating.

#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>

#include "bbcore/stdx/Result.hpp"

namespace bbcore {

namespace detail {

// |value| as an unsigned 64-bit quantity. The signed overload subtracts from
// zero in unsigned space so INT_MIN is never negated.
template <typename T>
inline std::uintmax_t magnitude(T value, std::true_type /*signed*/) noexcept {
    return value < T(0) ? std::uintmax_t(0) - static_cast<std::uintmax_t>(value)
                        : static_cast<std::uintmax_t>(value);
}

template <typename T>
inline std::uintmax_t magnitude(T value, std::false_type /*signed*/) noexcept {
    return static_cast<std::uintmax_t>(value);
}

inline std::uintmax_t gcdMagnitude(std::uintmax_t a, std::uintmax_t b) noexcept {
    while (b != 0u) {
        const std::uintmax_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

// True when `value` is representable in T. The four overloads cover every
// signed/unsigned combination so no comparison ever mixes signedness.
template <typename T, typename U>
inline bool castFits(U value, std::true_type /*T signed*/, std::true_type /*U signed*/) noexcept {
    const std::intmax_t wide = static_cast<std::intmax_t>(value);
    return wide >= static_cast<std::intmax_t>(std::numeric_limits<T>::min()) &&
           wide <= static_cast<std::intmax_t>(std::numeric_limits<T>::max());
}

template <typename T, typename U>
inline bool castFits(U value, std::true_type /*T signed*/, std::false_type /*U unsigned*/) noexcept {
    return static_cast<std::uintmax_t>(value) <=
           static_cast<std::uintmax_t>(std::numeric_limits<T>::max());
}

template <typename T, typename U>
inline bool castFits(U value, std::false_type /*T unsigned*/, std::true_type /*U signed*/) noexcept {
    return value >= U(0) && static_cast<std::uintmax_t>(value) <=
                                static_cast<std::uintmax_t>(std::numeric_limits<T>::max());
}

template <typename T, typename U>
inline bool castFits(U value, std::false_type /*T unsigned*/,
                     std::false_type /*U unsigned*/) noexcept {
    return static_cast<std::uintmax_t>(value) <=
           static_cast<std::uintmax_t>(std::numeric_limits<T>::max());
}

// True when `value` is below T's minimum; only reachable for signed sources.
template <typename T, typename U>
inline bool belowRange(U value, std::true_type /*T signed*/, std::true_type /*U signed*/) noexcept {
    return static_cast<std::intmax_t>(value) <
           static_cast<std::intmax_t>(std::numeric_limits<T>::min());
}

template <typename T, typename U>
inline bool belowRange(U, std::true_type /*T signed*/, std::false_type /*U unsigned*/) noexcept {
    return false;
}

template <typename T, typename U>
inline bool belowRange(U value, std::false_type /*T unsigned*/,
                       std::true_type /*U signed*/) noexcept {
    return value < U(0);
}

template <typename T, typename U>
inline bool belowRange(U, std::false_type /*T unsigned*/,
                       std::false_type /*U unsigned*/) noexcept {
    return false;
}

// Compile-time counterpart of castFits: true when T can represent every value
// of U. Used by narrowCast's static_assert.
template <typename T, typename U>
constexpr bool rangeFits(std::true_type /*T signed*/, std::true_type /*U signed*/) noexcept {
    return static_cast<std::intmax_t>(std::numeric_limits<T>::min()) <=
               static_cast<std::intmax_t>(std::numeric_limits<U>::min()) &&
           static_cast<std::intmax_t>(std::numeric_limits<T>::max()) >=
               static_cast<std::intmax_t>(std::numeric_limits<U>::max());
}

template <typename T, typename U>
constexpr bool rangeFits(std::true_type /*T signed*/, std::false_type /*U unsigned*/) noexcept {
    // min<T> <= 0 <= min<U>, so only the upper bound can fail.
    return static_cast<std::uintmax_t>(std::numeric_limits<T>::max()) >=
           static_cast<std::uintmax_t>(std::numeric_limits<U>::max());
}

template <typename T, typename U>
constexpr bool rangeFits(std::false_type /*T unsigned*/, std::true_type /*U signed*/) noexcept {
    // A signed source has negative values that an unsigned destination cannot hold.
    return false;
}

template <typename T, typename U>
constexpr bool rangeFits(std::false_type /*T unsigned*/,
                         std::false_type /*U unsigned*/) noexcept {
    return static_cast<std::uintmax_t>(std::numeric_limits<T>::max()) >=
           static_cast<std::uintmax_t>(std::numeric_limits<U>::max());
}

}  // namespace detail

// Greatest common divisor of |a| and |b|; gcd(0, 0) == 0. The result is
// non-negative except when the magnitude is not representable in T, which only
// happens for inputs such as gcd(INT_MIN, 0) and yields INT_MIN.
template <typename T>
inline T gcd(T a, T b) noexcept {
    static_assert(std::is_integral<T>::value, "gcd requires an integral type");
    static_assert(!std::is_same<T, bool>::value, "gcd does not accept bool");
    return static_cast<T>(detail::gcdMagnitude(detail::magnitude(a, std::is_signed<T>()),
                                               detail::magnitude(b, std::is_signed<T>())));
}

// Least common multiple of |a| and |b|; lcm(0, x) == 0. The product is formed
// in unsigned 64-bit space and checked, so an overflow returns 0 (which is
// indistinguishable from the zero-input case) instead of wrapping.
template <typename T>
inline T lcm(T a, T b) noexcept {
    static_assert(std::is_integral<T>::value, "lcm requires an integral type");
    static_assert(!std::is_same<T, bool>::value, "lcm does not accept bool");
    if (a == T(0) || b == T(0)) {
        return T(0);
    }
    const std::uintmax_t ua = detail::magnitude(a, std::is_signed<T>());
    const std::uintmax_t ub = detail::magnitude(b, std::is_signed<T>());
    const std::uintmax_t reduced = ua / detail::gcdMagnitude(ua, ub);
    if (reduced > std::numeric_limits<std::uintmax_t>::max() / ub) {
        return T(0);
    }
    const std::uintmax_t product = reduced * ub;
    if (product > static_cast<std::uintmax_t>(std::numeric_limits<T>::max())) {
        return T(0);
    }
    return static_cast<T>(product);
}

// Converts `value` to T, reporting an out-of-range source through `Result`
// instead of truncating. Same-type conversions always succeed.
template <typename T, typename U>
inline Result<T, std::string> checkedCast(U value) {
    static_assert(std::is_integral<T>::value, "checkedCast requires an integral destination type");
    static_assert(std::is_integral<U>::value, "checkedCast requires an integral source type");
    static_assert(!std::is_same<T, bool>::value && !std::is_same<U, bool>::value,
                  "checkedCast does not accept bool");
    if (!detail::castFits<T>(value, std::is_signed<T>(), std::is_signed<U>())) {
        return Result<T, std::string>::Err(std::string("value out of range for destination type"));
    }
    return Result<T, std::string>::Ok(static_cast<T>(value));
}

// `static_cast` that only compiles when T can represent every value of U.
template <typename T, typename U>
inline T narrowCast(U value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_integral<U>::value,
                  "narrowCast requires integral types");
    static_assert(detail::rangeFits<T, U>(std::is_signed<T>(), std::is_signed<U>()),
                  "narrowCast destination cannot represent every source value");
    return static_cast<T>(value);
}

// Converts `value` to T, clamping to T's bounds when it does not fit.
template <typename T, typename U>
inline T saturatingCast(U value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_integral<U>::value,
                  "saturatingCast requires integral types");
    static_assert(!std::is_same<T, bool>::value && !std::is_same<U, bool>::value,
                  "saturatingCast does not accept bool");
    if (detail::castFits<T>(value, std::is_signed<T>(), std::is_signed<U>())) {
        return static_cast<T>(value);
    }
    return detail::belowRange<T>(value, std::is_signed<T>(), std::is_signed<U>())
               ? std::numeric_limits<T>::min()
               : std::numeric_limits<T>::max();
}

}  // namespace bbcore
