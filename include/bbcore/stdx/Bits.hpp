#pragma once

// Bits.hpp — portable bit-level helpers: rotl, rotr, popcount, byteSwap.
// All helpers operate on unsigned integral types and avoid signed overflow.

#include <cstddef>
#include <limits>
#include <type_traits>

namespace bbcore {

// Rotates `value` left by `shift` bits; `shift` is taken modulo the bit width
// of T (so a shift of 64 on a 64-bit type is a no-op).
template <typename T>
inline T rotl(T value, unsigned int shift) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "rotl requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "rotl supports types up to 64 bits");
    constexpr unsigned int kBits = static_cast<unsigned int>(std::numeric_limits<T>::digits);
    const unsigned int amount = shift % kBits;
    if (amount == 0u) {
        return value;
    }
    const unsigned long long raw = static_cast<unsigned long long>(value);
    const unsigned long long rotated =
        (raw << amount) | (raw >> (kBits - amount));
    return static_cast<T>(rotated);
}

// Rotates `value` right by `shift` bits; `shift` is taken modulo the bit width
// of T.
template <typename T>
inline T rotr(T value, unsigned int shift) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "rotr requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "rotr supports types up to 64 bits");
    constexpr unsigned int kBits = static_cast<unsigned int>(std::numeric_limits<T>::digits);
    const unsigned int amount = shift % kBits;
    if (amount == 0u) {
        return value;
    }
    const unsigned long long raw = static_cast<unsigned long long>(value);
    const unsigned long long rotated =
        (raw >> amount) | (raw << (kBits - amount));
    return static_cast<T>(rotated);
}

// Number of set bits in `value`.
template <typename T>
inline unsigned int popcount(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "popcount requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "popcount supports types up to 64 bits");
    unsigned long long bits = static_cast<unsigned long long>(value);
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<unsigned int>(__builtin_popcountll(bits));
#else
    unsigned int count = 0;
    while (bits != 0u) {
        bits &= bits - 1u;
        ++count;
    }
    return count;
#endif
}

// Reverses the byte order of `value` (e.g. 0x1234 -> 0x3412 for 16-bit).
template <typename T>
inline T byteSwap(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "byteSwap requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "byteSwap supports types up to 64 bits");
    const std::size_t bytes = sizeof(T);
    if (bytes == 1) {
        return value;
    }
    unsigned long long raw = static_cast<unsigned long long>(value);
    unsigned long long swapped = 0;
    for (std::size_t i = 0; i < bytes; ++i) {
        swapped = (swapped << 8) | (raw & 0xFFull);
        raw >>= 8;
    }
    return static_cast<T>(swapped);
}

}  // namespace bbcore
