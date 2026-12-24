#pragma once

// Utility.hpp — C++14 stand-ins for the C++17/20 <utility> helpers the library
// uses: clamp, midpoint, asConst, size/data, bitCast and the usual
// unreachable/likely/alignment hints.

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace bbcore {

// Clamps `value` into [low, high]. Requires low <= high (asserted in debug
// builds). The returned reference aliases one of the three arguments, so it
// must not outlive them.
template <typename T>
constexpr const T& clamp(const T& value, const T& low, const T& high) {
    assert(!(high < low));
    return value < low ? low : (high < value ? high : value);
}

// Midpoint of `a` and `b`, rounded toward `a` (the C++20 `std::midpoint`
// contract). The difference is formed in unsigned space so that neither
// `b - a` nor `a + (b - a) / 2` can overflow, including for INT_MIN/INT_MAX.
template <typename T>
constexpr T midpoint(T a, T b) noexcept {
    static_assert(std::is_integral<T>::value, "midpoint requires an integral type");
    static_assert(!std::is_same<T, bool>::value, "midpoint does not accept bool");
    using U = typename std::make_unsigned<T>::type;
    // The cast back to U keeps the subtraction from being promoted to int for
    // types narrower than int, where the wrap-around would otherwise be lost.
    if (a <= b) {
        const U difference = static_cast<U>(static_cast<U>(b) - static_cast<U>(a));
        return static_cast<T>(a + static_cast<T>(difference / 2));
    }
    const U difference = static_cast<U>(static_cast<U>(a) - static_cast<U>(b));
    return static_cast<T>(a - static_cast<T>(difference / 2));
}

// Adds const to an lvalue without copying it.
template <typename T>
constexpr const T& asConst(T& value) noexcept {
    return value;
}

// Adds const to an rvalue so it cannot be moved from.
template <typename T>
constexpr const T&& asConst(T&& value) noexcept {
    return static_cast<const T&&>(value);
}

// Number of elements in a built-in array.
template <typename T, std::size_t N>
constexpr std::size_t size(const T (&)[N]) noexcept {
    return N;
}

// Number of elements in a container exposing `size()`.
template <typename Container>
constexpr auto size(const Container& container) noexcept(noexcept(container.size()))
    -> decltype(container.size()) {
    return container.size();
}

// Pointer to the first element of a built-in array.
template <typename T, std::size_t N>
constexpr T* data(T (&array)[N]) noexcept {
    return array;
}

// Pointer to the first element of a container exposing `data()`.
template <typename Container>
constexpr auto data(Container& container) noexcept(noexcept(container.data()))
    -> decltype(container.data()) {
    return container.data();
}

template <typename Container>
constexpr auto data(const Container& container) noexcept(noexcept(container.data()))
    -> decltype(container.data()) {
    return container.data();
}

// Reinterprets the object representation of `source` as `To`. Both types must
// be trivially copyable and have the same size; this is the portable spelling
// of the type punning that `memcpy` is allowed to do.
template <typename To, typename From>
inline To bitCast(const From& source) noexcept {
    static_assert(sizeof(To) == sizeof(From), "bitCast requires equal sizes");
    static_assert(std::is_trivially_copyable<To>::value,
                  "bitCast requires a trivially copyable destination");
    static_assert(std::is_trivially_copyable<From>::value,
                  "bitCast requires a trivially copyable source");
    static_assert(std::is_default_constructible<To>::value,
                  "bitCast requires a default-constructible destination");
    To destination = To();
    std::memcpy(&destination, &source, sizeof(To));
    return destination;
}

// Marks a point that must never be reached; lets the optimizer drop the code
// path that leads there.
[[noreturn]] inline void Unreachable() noexcept {
#if defined(__GNUC__) || defined(__clang__)
    __builtin_unreachable();
#elif defined(_MSC_VER)
    __assume(0);
#else
    assert(false);
    std::abort();
#endif
}

// Branch-prediction hints; both return the argument unchanged.
inline bool Likely(bool value) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_expect(static_cast<long>(value), 1L) != 0;
#else
    return value;
#endif
}

inline bool Unlikely(bool value) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_expect(static_cast<long>(value), 0L) != 0;
#else
    return value;
#endif
}

// Tells the compiler that `pointer` is aligned to at least `Alignment` bytes
// (a power of two) and returns it unchanged. The alignment is a template
// parameter because clang's __builtin_assume_aligned only accepts a constant.
template <std::size_t Alignment, typename T>
inline T* assumeAligned(T* pointer) noexcept {
    static_assert(Alignment != 0 && (Alignment & (Alignment - 1)) == 0,
                  "assumeAligned requires a power-of-two alignment");
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<T*>(__builtin_assume_aligned(pointer, Alignment));
#else
    return pointer;
#endif
}

}  // namespace bbcore
