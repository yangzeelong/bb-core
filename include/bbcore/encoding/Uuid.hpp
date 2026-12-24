#pragma once

// Uuid.hpp — RFC 4122 UUID value type: random v4 generation, text parsing and
// formatting, raw byte access, and hashing. No platform <uuid.h> is used, so
// the header stays portable and dependency free.

#include "bbcore/encoding/Hex.hpp"
#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>

namespace bbcore {
namespace encoding {

namespace detail {

// Seeds a generator from std::random_device only: encoding/ must not depend on
// common/Random.hpp, and two draws give 64 bits of entropy on platforms whose
// random_device yields 32 bits per call.
inline std::uint64_t uuidSeedFromEntropy() {
    std::random_device device;
    const std::uint64_t high = static_cast<std::uint64_t>(device());
    const std::uint64_t low = static_cast<std::uint64_t>(device());
    return (high << 32) ^ low;
}

}  // namespace detail

// A 16-byte UUID. The default-constructed value is the nil UUID (all zero
// bytes); randomV4() produces a version 4 (random) UUID.
class Uuid {
public:
    // Enum constants (not static constexpr members) so C++14 builds never need
    // an out-of-class definition when they are odr-used.
    enum : std::size_t { kByteCount = 16, kTextLength = 36 };

    Uuid() noexcept { std::memset(m_bytes, 0, kByteCount); }

    // Random version 4 UUID: 122 random bits with the version nibble set to 4
    // and the variant bits set to 10. The engine is thread_local so concurrent
    // callers neither share a stream nor need a lock.
    static Uuid randomV4() {
        static thread_local std::mt19937_64 engine(detail::uuidSeedFromEntropy());
        Uuid uuid;
        const std::uint64_t high = engine();
        const std::uint64_t low = engine();
        std::memcpy(uuid.m_bytes, &high, 8);
        std::memcpy(uuid.m_bytes + 8, &low, 8);
        uuid.m_bytes[6] = static_cast<std::uint8_t>((uuid.m_bytes[6] & 0x0Fu) | 0x40u);
        uuid.m_bytes[8] = static_cast<std::uint8_t>((uuid.m_bytes[8] & 0x3Fu) | 0x80u);
        return uuid;
    }

    // Parses the canonical 36-character "8-4-4-4-12" form. Hex digits are
    // case-insensitive; any other length, character, or hyphen position is an
    // error.
    static Result<Uuid, std::string> parse(StringView text) {
        if (text.size() != static_cast<std::size_t>(kTextLength)) {
            return Result<Uuid, std::string>::Err("Uuid::parse: expected 36 characters");
        }
        Uuid uuid;
        std::size_t byteIndex = 0;
        for (std::size_t i = 0; i < text.size();) {
            if (i == 8 || i == 13 || i == 18 || i == 23) {
                if (text[i] != '-') {
                    return Result<Uuid, std::string>::Err("Uuid::parse: misplaced hyphen");
                }
                ++i;
                continue;
            }
            const int hi = detail::hexDigitValue(static_cast<unsigned char>(text[i]));
            const int lo = detail::hexDigitValue(static_cast<unsigned char>(text[i + 1]));
            if (hi < 0 || lo < 0) {
                return Result<Uuid, std::string>::Err("Uuid::parse: invalid hex character");
            }
            uuid.m_bytes[byteIndex] = static_cast<std::uint8_t>((hi << 4) | lo);
            ++byteIndex;
            i += 2;
        }
        return Result<Uuid, std::string>::Ok(uuid);
    }

    // Copies 16 bytes into a UUID; the caller guarantees `bytes` is readable.
    static Uuid fromBytes(const std::uint8_t* bytes) {
        Uuid uuid;
        std::memcpy(uuid.m_bytes, bytes, kByteCount);
        return uuid;
    }

    const std::uint8_t* data() const noexcept { return m_bytes; }

    // Lowercase canonical form, e.g. "00112233-4455-6677-8899-aabbccddeeff".
    std::string toString() const {
        static const char kDigits[] = "0123456789abcdef";
        std::string out;
        out.reserve(kTextLength);
        for (std::size_t i = 0; i < kByteCount; ++i) {
            if (i == 4 || i == 6 || i == 8 || i == 10) {
                out.push_back('-');
            }
            out.push_back(kDigits[(m_bytes[i] >> 4) & 0x0Fu]);
            out.push_back(kDigits[m_bytes[i] & 0x0Fu]);
        }
        return out;
    }

    bool isNil() const noexcept {
        for (std::size_t i = 0; i < kByteCount; ++i) {
            if (m_bytes[i] != 0) {
                return false;
            }
        }
        return true;
    }

    // FNV-1a over the 16 bytes, so hashing is deterministic across runs and
    // platforms.
    std::size_t hash() const noexcept {
        std::uint64_t value = 14695981039346656037ull;
        for (std::size_t i = 0; i < kByteCount; ++i) {
            value ^= m_bytes[i];
            value *= 1099511628211ull;
        }
        return static_cast<std::size_t>(value);
    }

    bool operator==(const Uuid& other) const noexcept {
        return std::memcmp(m_bytes, other.m_bytes, kByteCount) == 0;
    }

    bool operator!=(const Uuid& other) const noexcept { return !(*this == other); }

private:
    std::uint8_t m_bytes[kByteCount];
};

// Hash functor for HashMap<Uuid, V> / HashSet<Uuid>.
struct UuidHash {
    std::size_t operator()(const Uuid& uuid) const noexcept { return uuid.hash(); }
};

}  // namespace encoding
}  // namespace bbcore
