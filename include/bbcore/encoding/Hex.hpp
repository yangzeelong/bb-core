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

inline std::string hexEncodeImpl(const std::uint8_t* data, std::size_t size, const char* digits) {
    std::string out;
    out.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        const std::uint8_t b = data[i];
        out.push_back(digits[(b >> 4) & 0x0Fu]);
        out.push_back(digits[b & 0x0Fu]);
    }
    return out;
}

inline int hexDigitValue(unsigned char ch) noexcept {
    if (ch >= '0' && ch <= '9') {
        return static_cast<int>(ch - '0');
    }
    if (ch >= 'a' && ch <= 'f') {
        return static_cast<int>(ch - 'a') + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return static_cast<int>(ch - 'A') + 10;
    }
    return -1;
}

}  // namespace detail

inline std::string hexEncode(const void* data, std::size_t size) {
    static const char kLower[] = "0123456789abcdef";
    return detail::hexEncodeImpl(static_cast<const std::uint8_t*>(data), size, kLower);
}

inline std::string hexEncode(StringView text) {
    return hexEncode(text.data(), text.size());
}

inline std::string hexEncodeUpper(const void* data, std::size_t size) {
    static const char kUpper[] = "0123456789ABCDEF";
    return detail::hexEncodeImpl(static_cast<const std::uint8_t*>(data), size, kUpper);
}

inline std::string hexEncodeUpper(StringView text) {
    return hexEncodeUpper(text.data(), text.size());
}

inline Result<std::vector<std::uint8_t>, std::string> hexDecode(StringView input) {
    if (input.size() % 2 != 0) {
        return Result<std::vector<std::uint8_t>, std::string>::Err("hexDecode: odd input length");
    }
    std::vector<std::uint8_t> out;
    out.reserve(input.size() / 2);
    for (std::size_t i = 0; i < input.size(); i += 2) {
        const int hi = detail::hexDigitValue(static_cast<unsigned char>(input[i]));
        const int lo = detail::hexDigitValue(static_cast<unsigned char>(input[i + 1]));
        if (hi < 0 || lo < 0) {
            return Result<std::vector<std::uint8_t>, std::string>::Err(
                "hexDecode: invalid hex character");
        }
        out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return Result<std::vector<std::uint8_t>, std::string>::Ok(std::move(out));
}

// Renders `size` bytes as an xxd-like dump: one line per 16 bytes with an
// 8-digit lower-case offset, the hex bytes (space separated, right-padded with
// spaces on a short final line) and an `|ascii|` column where printable ASCII
// (0x20-0x7E) is shown verbatim and everything else becomes `.`. Every line,
// including the last, ends with `\n`. Repeated lines are never folded.
//
// The offset column is only 8 hex digits wide, so `baseOffset` wraps modulo
// 2^32; keep the base below 4 GiB to keep the printed offsets meaningful.
inline std::string hexDump(const void* data, std::size_t size, std::uint64_t baseOffset = 0) {
    if (data == nullptr || size == 0) {
        return std::string();
    }
    static const char kDigits[] = "0123456789abcdef";
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::string out;
    out.reserve(((size + 15) / 16) * 80);

    for (std::size_t offset = 0; offset < size; offset += 16) {
        const std::uint64_t lineOffset = baseOffset + static_cast<std::uint64_t>(offset);
        for (int shift = 28; shift >= 0; shift -= 4) {
            out.push_back(kDigits[static_cast<std::size_t>((lineOffset >> shift) & 0x0Fu)]);
        }
        out.append("  ");

        const std::size_t lineBytes = (size - offset < 16) ? (size - offset) : 16;
        for (std::size_t i = 0; i < 16; ++i) {
            if (i < lineBytes) {
                const std::uint8_t b = bytes[offset + i];
                out.push_back(kDigits[(b >> 4) & 0x0Fu]);
                out.push_back(kDigits[b & 0x0Fu]);
            } else {
                out.append("  ");
            }
            if (i != 15) {
                out.push_back(' ');
            }
        }

        out.append("  |");
        for (std::size_t i = 0; i < lineBytes; ++i) {
            const std::uint8_t b = bytes[offset + i];
            out.push_back((b >= 0x20u && b <= 0x7Eu) ? static_cast<char>(b) : '.');
        }
        out.append("|\n");
    }
    return out;
}

}  // namespace encoding
}  // namespace bbcore
