#pragma once

#include "bbcore/stdx/StringView.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>

namespace bbcore {
namespace encoding {

// 32-bit FNV-1a non-cryptographic hash.
inline std::uint32_t fnv1a32(const void* data, std::size_t size) noexcept {
    constexpr std::uint32_t kOffsetBasis = 2166136261u;
    constexpr std::uint32_t kPrime = 16777619u;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint32_t hash = kOffsetBasis;
    for (std::size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= kPrime;
    }
    return hash;
}

inline std::uint32_t fnv1a32(StringView text) noexcept {
    return fnv1a32(text.data(), text.size());
}

// 64-bit FNV-1a non-cryptographic hash.
inline std::uint64_t fnv1a64(const void* data, std::size_t size) noexcept {
    constexpr std::uint64_t kOffsetBasis = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint64_t hash = kOffsetBasis;
    for (std::size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= kPrime;
    }
    return hash;
}

inline std::uint64_t fnv1a64(StringView text) noexcept {
    return fnv1a64(text.data(), text.size());
}

// Incremental IEEE 802.3 CRC-32 (polynomial 0xEDB88320).
// Pass `previousCrc = 0` for the first chunk.
inline std::uint32_t crc32Update(std::uint32_t previousCrc,
                                 const void* data,
                                 std::size_t size) noexcept {
    constexpr std::uint32_t kPoly = 0xEDB88320u;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint32_t crc = ~previousCrc;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = static_cast<std::uint32_t>(0u - (crc & 1u));
            crc = (crc >> 1) ^ (kPoly & mask);
        }
    }
    return ~crc;
}

inline std::uint32_t crc32(const void* data, std::size_t size) noexcept {
    return crc32Update(0u, data, size);
}

inline std::uint32_t crc32(StringView text) noexcept {
    return crc32(text.data(), text.size());
}

// Incremental Castagnoli CRC-32C (polynomial 0x82F63B78).
// Pass `previousCrc = 0` for the first chunk.
inline std::uint32_t crc32cUpdate(std::uint32_t previousCrc,
                                  const void* data,
                                  std::size_t size) noexcept {
    constexpr std::uint32_t kPoly = 0x82F63B78u;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint32_t crc = ~previousCrc;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = static_cast<std::uint32_t>(0u - (crc & 1u));
            crc = (crc >> 1) ^ (kPoly & mask);
        }
    }
    return ~crc;
}

inline std::uint32_t crc32c(const void* data, std::size_t size) noexcept {
    return crc32cUpdate(0u, data, size);
}

inline std::uint32_t crc32c(StringView text) noexcept {
    return crc32c(text.data(), text.size());
}

// Incremental CRC-16/CCITT-FALSE (polynomial 0x1021, init 0xFFFF, no
// reflection, xorout 0). Pass `previousCrc = 0xFFFF` for the first chunk.
inline std::uint16_t crc16CcittFalseUpdate(std::uint16_t previousCrc,
                                           const void* data,
                                           std::size_t size) noexcept {
    constexpr std::uint16_t kPoly = 0x1021u;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint16_t crc = previousCrc;
    for (std::size_t i = 0; i < size; ++i) {
        crc = static_cast<std::uint16_t>(crc ^
                                         static_cast<std::uint16_t>(bytes[i] << 8));
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000u) != 0u) {
                crc = static_cast<std::uint16_t>((crc << 1) ^ kPoly);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1);
            }
        }
    }
    return crc;
}

inline std::uint16_t crc16CcittFalse(const void* data, std::size_t size) noexcept {
    return crc16CcittFalseUpdate(0xFFFFu, data, size);
}

inline std::uint16_t crc16CcittFalse(StringView text) noexcept {
    return crc16CcittFalse(text.data(), text.size());
}

// Incremental CRC-16/MODBUS (reflected polynomial 0xA001, init 0xFFFF,
// xorout 0). Pass `previousCrc = 0xFFFF` for the first chunk.
inline std::uint16_t crc16ModbusUpdate(std::uint16_t previousCrc,
                                       const void* data,
                                       std::size_t size) noexcept {
    constexpr std::uint16_t kPoly = 0xA001u;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint16_t crc = previousCrc;
    for (std::size_t i = 0; i < size; ++i) {
        crc = static_cast<std::uint16_t>(crc ^ bytes[i]);
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 1u) != 0u) {
                crc = static_cast<std::uint16_t>((crc >> 1) ^ kPoly);
            } else {
                crc = static_cast<std::uint16_t>(crc >> 1);
            }
        }
    }
    return crc;
}

inline std::uint16_t crc16Modbus(const void* data, std::size_t size) noexcept {
    return crc16ModbusUpdate(0xFFFFu, data, size);
}

inline std::uint16_t crc16Modbus(StringView text) noexcept {
    return crc16Modbus(text.data(), text.size());
}

// Incremental Adler-32 (modulus 65521). Pass `previousAdler = 1` for the first
// chunk; the state packs `b` in the high half and `a` in the low half.
inline std::uint32_t adler32Update(std::uint32_t previousAdler,
                                   const void* data,
                                   std::size_t size) noexcept {
    constexpr std::uint32_t kMod = 65521u;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint32_t a = previousAdler & 0xFFFFu;
    std::uint32_t b = (previousAdler >> 16) & 0xFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        a += bytes[i];
        if (a >= kMod) {
            a -= kMod;
        }
        b += a;
        if (b >= kMod) {
            b -= kMod;
        }
    }
    return (b << 16) | a;
}

inline std::uint32_t adler32(const void* data, std::size_t size) noexcept {
    return adler32Update(1u, data, size);
}

inline std::uint32_t adler32(StringView text) noexcept {
    return adler32(text.data(), text.size());
}

namespace detail {

inline std::uint32_t readLe32(const std::uint8_t* data) noexcept {
    return static_cast<std::uint32_t>(data[0]) |
           (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) |
           (static_cast<std::uint32_t>(data[3]) << 24);
}

inline std::uint64_t readLe64(const std::uint8_t* data) noexcept {
    return static_cast<std::uint64_t>(readLe32(data)) |
           (static_cast<std::uint64_t>(readLe32(data + 4)) << 32);
}

inline std::uint32_t rotateLeft32(std::uint32_t value, unsigned int shift) noexcept {
    return (value << shift) | (value >> (32u - shift));
}

inline std::uint64_t rotateLeft64(std::uint64_t value, unsigned int shift) noexcept {
    return (value << shift) | (value >> (64u - shift));
}

inline std::uint64_t xxh64Round(std::uint64_t acc, std::uint64_t input) noexcept {
    constexpr std::uint64_t kPrime1 = 11400714785074694791ULL;
    constexpr std::uint64_t kPrime2 = 14029467366897019727ULL;
    acc += input * kPrime2;
    acc = rotateLeft64(acc, 31);
    acc *= kPrime1;
    return acc;
}

inline std::uint64_t xxh64MergeRound(std::uint64_t acc, std::uint64_t value) noexcept {
    constexpr std::uint64_t kPrime1 = 11400714785074694791ULL;
    constexpr std::uint64_t kPrime4 = 9650029242287828579ULL;
    value = xxh64Round(0u, value);
    acc ^= value;
    acc = acc * kPrime1 + kPrime4;
    return acc;
}

} // namespace detail

// xxHash32 (XXH32), seedable. Standard check values with seed 0:
// "" -> 0x02CC5D05, "a" -> 0x550D7456, "abc" -> 0x32D153FF.
inline std::uint32_t xxHash32(const void* data,
                              std::size_t size,
                              std::uint32_t seed = 0u) noexcept {
    constexpr std::uint32_t kPrime1 = 2654435761u;
    constexpr std::uint32_t kPrime2 = 2246822519u;
    constexpr std::uint32_t kPrime3 = 3266489917u;
    constexpr std::uint32_t kPrime4 = 668265263u;
    constexpr std::uint32_t kPrime5 = 374761393u;
    const std::uint8_t emptyByte = 0u;
    const std::uint8_t* input =
        size == 0 ? &emptyByte : static_cast<const std::uint8_t*>(data);
    const std::uint8_t* const end = input + size;
    const std::uint8_t* cursor = input;
    std::uint32_t hash;
    if (size >= 16) {
        const std::uint8_t* const limit = end - 16;
        std::uint32_t v1 = seed + kPrime1 + kPrime2;
        std::uint32_t v2 = seed + kPrime2;
        std::uint32_t v3 = seed;
        std::uint32_t v4 = seed - kPrime1;
        do {
            v1 = detail::rotateLeft32(v1 + detail::readLe32(cursor) * kPrime2, 13) * kPrime1;
            cursor += 4;
            v2 = detail::rotateLeft32(v2 + detail::readLe32(cursor) * kPrime2, 13) * kPrime1;
            cursor += 4;
            v3 = detail::rotateLeft32(v3 + detail::readLe32(cursor) * kPrime2, 13) * kPrime1;
            cursor += 4;
            v4 = detail::rotateLeft32(v4 + detail::readLe32(cursor) * kPrime2, 13) * kPrime1;
            cursor += 4;
        } while (cursor <= limit);
        hash = detail::rotateLeft32(v1, 1) + detail::rotateLeft32(v2, 7) +
               detail::rotateLeft32(v3, 12) + detail::rotateLeft32(v4, 18);
    } else {
        hash = seed + kPrime5;
    }
    hash += static_cast<std::uint32_t>(size);
    while (end - cursor >= 4) {
        hash += detail::readLe32(cursor) * kPrime3;
        hash = detail::rotateLeft32(hash, 17) * kPrime4;
        cursor += 4;
    }
    while (cursor < end) {
        hash += static_cast<std::uint32_t>(*cursor) * kPrime5;
        hash = detail::rotateLeft32(hash, 11) * kPrime1;
        ++cursor;
    }
    hash ^= hash >> 15;
    hash *= kPrime2;
    hash ^= hash >> 13;
    hash *= kPrime3;
    hash ^= hash >> 16;
    return hash;
}

inline std::uint32_t xxHash32(StringView text) noexcept {
    return xxHash32(text.data(), text.size(), 0u);
}

inline std::uint32_t xxHash32WithSeed(StringView text, std::uint32_t seed) noexcept {
    return xxHash32(text.data(), text.size(), seed);
}

// xxHash64 (XXH64), seedable. Standard check values with seed 0:
// "" -> 0xEF46DB3751D8E999, "a" -> 0xD24EC4F1A98C6E5B, "abc" -> 0x44BC2CF5AD770999.
inline std::uint64_t xxHash64(const void* data,
                              std::size_t size,
                              std::uint64_t seed = 0u) noexcept {
    constexpr std::uint64_t kPrime1 = 11400714785074694791ULL;
    constexpr std::uint64_t kPrime2 = 14029467366897019727ULL;
    constexpr std::uint64_t kPrime3 = 1609587929392839161ULL;
    constexpr std::uint64_t kPrime4 = 9650029242287828579ULL;
    constexpr std::uint64_t kPrime5 = 2870177450012600261ULL;
    const std::uint8_t emptyByte = 0u;
    const std::uint8_t* input =
        size == 0 ? &emptyByte : static_cast<const std::uint8_t*>(data);
    const std::uint8_t* const end = input + size;
    const std::uint8_t* cursor = input;
    std::uint64_t hash;
    if (size >= 32) {
        const std::uint8_t* const limit = end - 32;
        std::uint64_t v1 = seed + kPrime1 + kPrime2;
        std::uint64_t v2 = seed + kPrime2;
        std::uint64_t v3 = seed;
        std::uint64_t v4 = seed - kPrime1;
        do {
            v1 = detail::xxh64Round(v1, detail::readLe64(cursor));
            cursor += 8;
            v2 = detail::xxh64Round(v2, detail::readLe64(cursor));
            cursor += 8;
            v3 = detail::xxh64Round(v3, detail::readLe64(cursor));
            cursor += 8;
            v4 = detail::xxh64Round(v4, detail::readLe64(cursor));
            cursor += 8;
        } while (cursor <= limit);
        hash = detail::rotateLeft64(v1, 1) + detail::rotateLeft64(v2, 7) +
               detail::rotateLeft64(v3, 12) + detail::rotateLeft64(v4, 18);
        hash = detail::xxh64MergeRound(hash, v1);
        hash = detail::xxh64MergeRound(hash, v2);
        hash = detail::xxh64MergeRound(hash, v3);
        hash = detail::xxh64MergeRound(hash, v4);
    } else {
        hash = seed + kPrime5;
    }
    hash += static_cast<std::uint64_t>(size);
    while (end - cursor >= 8) {
        const std::uint64_t k1 = detail::xxh64Round(0u, detail::readLe64(cursor));
        hash ^= k1;
        hash = detail::rotateLeft64(hash, 27) * kPrime1 + kPrime4;
        cursor += 8;
    }
    if (end - cursor >= 4) {
        hash ^= static_cast<std::uint64_t>(detail::readLe32(cursor)) * kPrime1;
        hash = detail::rotateLeft64(hash, 23) * kPrime2 + kPrime3;
        cursor += 4;
    }
    while (cursor < end) {
        hash ^= static_cast<std::uint64_t>(*cursor) * kPrime5;
        hash = detail::rotateLeft64(hash, 11) * kPrime1;
        ++cursor;
    }
    hash ^= hash >> 33;
    hash *= kPrime2;
    hash ^= hash >> 29;
    hash *= kPrime3;
    hash ^= hash >> 32;
    return hash;
}

inline std::uint64_t xxHash64(StringView text) noexcept {
    return xxHash64(text.data(), text.size(), 0u);
}

inline std::uint64_t xxHash64WithSeed(StringView text, std::uint64_t seed) noexcept {
    return xxHash64(text.data(), text.size(), seed);
}

// Combines a value's std::hash into an existing seed (64-bit golden ratio
// mixing, analogous to boost::hash_combine).
template <typename T>
inline void hashCombine(std::size_t& seed, const T& value) noexcept(
    noexcept(std::hash<T>{}(value))) {
    const std::size_t h = std::hash<T>{}(value);
    seed ^= h + static_cast<std::size_t>(0x9e3779b97f4a7c15ULL) + (seed << 6) + (seed >> 2);
}

}  // namespace encoding
}  // namespace bbcore
