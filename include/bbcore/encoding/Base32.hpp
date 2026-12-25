#pragma once

#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bbcore {
namespace encoding {

namespace detail {

inline std::string base32EncodeImpl(const std::uint8_t* data, std::size_t size, bool pad) {
    static const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    if (size == 0) {
        return std::string();
    }
    std::string out;
    out.reserve(((size + 4) / 5) * 8);

    std::size_t i = 0;
    while (i + 5 <= size) {
        std::uint64_t block = 0;
        for (std::size_t j = 0; j < 5; ++j) {
            block = (block << 8) | static_cast<std::uint64_t>(data[i + j]);
        }
        for (unsigned int j = 0; j < 8; ++j) {
            out.push_back(kAlphabet[static_cast<std::size_t>((block >> (35u - 5u * j)) & 0x1Fu)]);
        }
        i += 5;
    }

    const std::size_t rem = size - i;
    if (rem > 0) {
        // Left-align the remaining bytes in a 40-bit block so the same
        // 5-bit extraction works for the final partial group.
        std::uint64_t block = 0;
        for (std::size_t j = 0; j < rem; ++j) {
            block |= static_cast<std::uint64_t>(data[i + j])
                     << (32u - 8u * static_cast<unsigned int>(j));
        }
        const unsigned int chars = static_cast<unsigned int>((rem * 8 + 4) / 5);
        for (unsigned int j = 0; j < chars; ++j) {
            out.push_back(kAlphabet[static_cast<std::size_t>((block >> (35u - 5u * j)) & 0x1Fu)]);
        }
        if (pad) {
            while (out.size() % 8 != 0) {
                out.push_back('=');
            }
        }
    }
    return out;
}

inline int base32DecodeChar(unsigned char ch) noexcept {
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<int>(ch - 'A');
    }
    if (ch >= 'a' && ch <= 'z') {
        return static_cast<int>(ch - 'a');
    }
    if (ch >= '2' && ch <= '7') {
        return static_cast<int>(ch - '2') + 26;
    }
    return -1;
}

inline Result<std::vector<std::uint8_t>, std::string> base32DecodeImpl(StringView input) {
    if (input.empty()) {
        return Result<std::vector<std::uint8_t>, std::string>::Ok(std::vector<std::uint8_t>());
    }

    std::size_t len = input.size();
    std::size_t padCount = 0;
    while (len > 0 && input[len - 1] == '=') {
        --len;
        ++padCount;
    }

    const std::size_t rem = len % 8;
    if (padCount > 0) {
        if ((len + padCount) % 8 != 0) {
            return Result<std::vector<std::uint8_t>, std::string>::Err(
                "base32Decode: invalid padding");
        }
        if (padCount != (8 - rem) % 8) {
            return Result<std::vector<std::uint8_t>, std::string>::Err(
                "base32Decode: invalid padding");
        }
    }
    // A 5-bit group can never leave 1, 3 or 6 characters in the final quantum.
    if (rem == 1 || rem == 3 || rem == 6) {
        return Result<std::vector<std::uint8_t>, std::string>::Err(
            "base32Decode: invalid length");
    }

    std::vector<std::uint8_t> out;
    out.reserve((len * 5) / 8);

    std::size_t i = 0;
    while (i + 8 <= len) {
        std::uint64_t block = 0;
        for (std::size_t j = 0; j < 8; ++j) {
            const int v = base32DecodeChar(static_cast<unsigned char>(input[i + j]));
            if (v < 0) {
                return Result<std::vector<std::uint8_t>, std::string>::Err(
                    "base32Decode: invalid character");
            }
            block = (block << 5) | static_cast<std::uint64_t>(v);
        }
        out.push_back(static_cast<std::uint8_t>((block >> 32) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((block >> 24) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((block >> 16) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((block >> 8) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>(block & 0xFFu));
        i += 8;
    }

    const std::size_t tail = len - i;
    if (tail > 0) {
        std::uint64_t block = 0;
        for (std::size_t j = 0; j < tail; ++j) {
            const int v = base32DecodeChar(static_cast<unsigned char>(input[i + j]));
            if (v < 0) {
                return Result<std::vector<std::uint8_t>, std::string>::Err(
                    "base32Decode: invalid character");
            }
            block = (block << 5) | static_cast<std::uint64_t>(v);
        }
        const unsigned int usedBits = static_cast<unsigned int>(tail * 5);
        const std::size_t tailBytes = (tail * 5) / 8;
        const unsigned int unusedBits =
            usedBits - static_cast<unsigned int>(tailBytes * 8);
        // Strict decoding: the bits below the last complete byte must be 0.
        if (unusedBits > 0 && (block & ((1ULL << unusedBits) - 1ULL)) != 0ULL) {
            return Result<std::vector<std::uint8_t>, std::string>::Err(
                "base32Decode: non-zero trailing bits");
        }
        block <<= (40u - usedBits);
        for (std::size_t k = 0; k < tailBytes; ++k) {
            out.push_back(static_cast<std::uint8_t>((block >> (32 - 8 * k)) & 0xFFu));
        }
    }

    return Result<std::vector<std::uint8_t>, std::string>::Ok(std::move(out));
}

}  // namespace detail

// RFC 4648 base32 with the standard `A-Z2-7` alphabet. Encoding is always
// upper-case and `=`-padded; decoding accepts either case and tolerates a
// missing pad, but rejects invalid characters, impossible lengths, bad padding
// and non-zero trailing bits.
inline std::string base32Encode(const void* data, std::size_t size) {
    return detail::base32EncodeImpl(static_cast<const std::uint8_t*>(data), size, true);
}

inline std::string base32Encode(StringView text) {
    return base32Encode(text.data(), text.size());
}

inline Result<std::vector<std::uint8_t>, std::string> base32Decode(StringView input) {
    return detail::base32DecodeImpl(input);
}

}  // namespace encoding
}  // namespace bbcore
