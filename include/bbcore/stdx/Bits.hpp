#pragma once

// Bits.hpp — portable bit-level helpers: rotl, rotr, popcount, byteSwap,
// countlZero/countrZero, hasSingleBit and the bitCeil/bitFloor power-of-two
// rounding helpers. All helpers operate on unsigned integral types and avoid
// signed overflow.

#include <cstddef>
#include <limits>
#include <type_traits>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
#include <intrin.h>
#endif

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

// Number of leading zero bits in `value`; returns the bit width of T when
// `value` is zero, matching C++20 `std::countl_zero`.
template <typename T>
inline unsigned int countlZero(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "countlZero requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "countlZero supports types up to 64 bits");
    constexpr unsigned int kBits = static_cast<unsigned int>(std::numeric_limits<T>::digits);
    const unsigned long long raw = static_cast<unsigned long long>(value);
    if (raw == 0ull) {
        return kBits;
    }
    unsigned int leading = 0;
#if defined(__GNUC__) || defined(__clang__)
    leading = static_cast<unsigned int>(__builtin_clzll(raw));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long index = 0;
    _BitScanReverse64(&index, raw);
    leading = 63u - static_cast<unsigned int>(index);
#else
    // Binary-search SWAR fallback: shift the highest set bit into place.
    unsigned long long probe = raw;
    if ((probe & 0xFFFFFFFF00000000ull) == 0ull) {
        leading += 32u;
        probe <<= 32;
    }
    if ((probe & 0xFFFF000000000000ull) == 0ull) {
        leading += 16u;
        probe <<= 16;
    }
    if ((probe & 0xFF00000000000000ull) == 0ull) {
        leading += 8u;
        probe <<= 8;
    }
    if ((probe & 0xF000000000000000ull) == 0ull) {
        leading += 4u;
        probe <<= 4;
    }
    if ((probe & 0xC000000000000000ull) == 0ull) {
        leading += 2u;
        probe <<= 2;
    }
    if ((probe & 0x8000000000000000ull) == 0ull) {
        leading += 1u;
    }
#endif
    // The 64-bit count includes the padding above T's width; drop it.
    return leading - (64u - kBits);
}

// Number of trailing zero bits in `value`; returns the bit width of T when
// `value` is zero, matching C++20 `std::countr_zero`.
template <typename T>
inline unsigned int countrZero(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "countrZero requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "countrZero supports types up to 64 bits");
    constexpr unsigned int kBits = static_cast<unsigned int>(std::numeric_limits<T>::digits);
    const unsigned long long raw = static_cast<unsigned long long>(value);
    if (raw == 0ull) {
        return kBits;
    }
#if defined(__GNUC__) || defined(__clang__)
    return static_cast<unsigned int>(__builtin_ctzll(raw));
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
    unsigned long index = 0;
    _BitScanForward64(&index, raw);
    return static_cast<unsigned int>(index);
#else
    // Binary-search SWAR fallback: shift the lowest set bit into place.
    unsigned int trailing = 0;
    unsigned long long probe = raw;
    if ((probe & 0xFFFFFFFFull) == 0ull) {
        trailing += 32u;
        probe >>= 32;
    }
    if ((probe & 0xFFFFull) == 0ull) {
        trailing += 16u;
        probe >>= 16;
    }
    if ((probe & 0xFFull) == 0ull) {
        trailing += 8u;
        probe >>= 8;
    }
    if ((probe & 0xFull) == 0ull) {
        trailing += 4u;
        probe >>= 4;
    }
    if ((probe & 0x3ull) == 0ull) {
        trailing += 2u;
        probe >>= 2;
    }
    if ((probe & 0x1ull) == 0ull) {
        trailing += 1u;
    }
    return trailing;
#endif
}

// True when exactly one bit is set in `value` (zero has no single bit).
template <typename T>
inline bool hasSingleBit(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "hasSingleBit requires an unsigned integral type");
    return value != T(0) && (value & (value - T(1))) == T(0);
}

// Smallest power of two that is >= `value`; bitCeil(0) == 1. Returns 0 when the
// result does not fit in T (e.g. bitCeil(0x80000001u) for a 32-bit type).
template <typename T>
inline T bitCeil(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "bitCeil requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "bitCeil supports types up to 64 bits");
    constexpr unsigned int kBits = static_cast<unsigned int>(std::numeric_limits<T>::digits);
    if (value <= T(1)) {
        return T(1);
    }
    if (hasSingleBit(value)) {
        return value;
    }
    const unsigned int highestBit = kBits - countlZero(value);
    if (highestBit >= kBits) {
        return T(0);
    }
    return static_cast<T>(T(1) << highestBit);
}

// Largest power of two that is <= `value`; bitFloor(0) == 0.
template <typename T>
inline T bitFloor(T value) noexcept {
    static_assert(std::is_integral<T>::value && std::is_unsigned<T>::value,
                  "bitFloor requires an unsigned integral type");
    static_assert(sizeof(T) <= sizeof(unsigned long long),
                  "bitFloor supports types up to 64 bits");
    constexpr unsigned int kBits = static_cast<unsigned int>(std::numeric_limits<T>::digits);
    if (value == T(0)) {
        return T(0);
    }
    const unsigned int highestBit = kBits - countlZero(value) - 1u;
    return static_cast<T>(T(1) << highestBit);
}

}  // namespace bbcore
