#pragma once

// Utf8.hpp — strict UTF-8 validation and Unicode code point encode/decode.

#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bbcore {
namespace encoding {

namespace detail {

inline bool isUtf8Continuation(std::uint8_t byte) noexcept {
    return (byte & 0xC0u) == 0x80u;
}

inline bool isUtf8ScalarValue(std::uint32_t codePoint) noexcept {
    return codePoint <= 0x10FFFFu && !(codePoint >= 0xD800u && codePoint <= 0xDFFFu);
}

}  // namespace detail

// Returns true when `text` is well-formed UTF-8: no truncated sequences, no
// overlong encodings, no surrogate code points and no value above U+10FFFF.
inline bool isValidUtf8(StringView text) {
    const std::uint8_t* data = reinterpret_cast<const std::uint8_t*>(text.data());
    const std::size_t size = text.size();
    std::size_t i = 0;
    while (i < size) {
        const std::uint8_t first = data[i];
        if (first < 0x80u) {
            ++i;
            continue;
        }
        std::size_t length = 0;
        std::uint32_t codePoint = 0;
        if (first >= 0xC2u && first <= 0xDFu) {
            length = 2;
            codePoint = static_cast<std::uint32_t>(first & 0x1Fu);
        } else if (first >= 0xE0u && first <= 0xEFu) {
            length = 3;
            codePoint = static_cast<std::uint32_t>(first & 0x0Fu);
        } else if (first >= 0xF0u && first <= 0xF4u) {
            length = 4;
            codePoint = static_cast<std::uint32_t>(first & 0x07u);
        } else {
            return false;
        }
        if (i + length > size) {
            return false;
        }
        for (std::size_t k = 1; k < length; ++k) {
            const std::uint8_t next = data[i + k];
            if (!detail::isUtf8Continuation(next)) {
                return false;
            }
            codePoint = (codePoint << 6) | static_cast<std::uint32_t>(next & 0x3Fu);
        }
        if ((length == 2 && codePoint < 0x80u) || (length == 3 && codePoint < 0x800u) ||
            (length == 4 && codePoint < 0x10000u)) {
            return false;
        }
        if (!detail::isUtf8ScalarValue(codePoint)) {
            return false;
        }
        i += length;
    }
    return true;
}

// Decodes the code point starting at `offset` and advances `offset` on
// success (on failure `offset` is unchanged). `text` must be valid UTF-8 for
// the bytes examined; malformed input returns a descriptive error.
inline Result<std::uint32_t, std::string> nextCodepoint(StringView text, std::size_t& offset) {
    const std::uint8_t* data = reinterpret_cast<const std::uint8_t*>(text.data());
    const std::size_t size = text.size();
    if (offset >= size) {
        return Result<std::uint32_t, std::string>::Err("UTF-8: offset out of range");
    }
    const std::size_t start = offset;
    const std::uint8_t first = data[start];
    if (first < 0x80u) {
        offset = start + 1;
        return Result<std::uint32_t, std::string>::Ok(static_cast<std::uint32_t>(first));
    }
    std::size_t length = 0;
    std::uint32_t codePoint = 0;
    if (first >= 0xC2u && first <= 0xDFu) {
        length = 2;
        codePoint = static_cast<std::uint32_t>(first & 0x1Fu);
    } else if (first >= 0xE0u && first <= 0xEFu) {
        length = 3;
        codePoint = static_cast<std::uint32_t>(first & 0x0Fu);
    } else if (first >= 0xF0u && first <= 0xF4u) {
        length = 4;
        codePoint = static_cast<std::uint32_t>(first & 0x07u);
    } else {
        return Result<std::uint32_t, std::string>::Err("invalid UTF-8 at byte " +
                                                      std::to_string(start));
    }
    if (start + length > size) {
        return Result<std::uint32_t, std::string>::Err("invalid UTF-8 at byte " +
                                                      std::to_string(start) +
                                                      ": truncated sequence");
    }
    for (std::size_t k = 1; k < length; ++k) {
        const std::uint8_t next = data[start + k];
        if (!detail::isUtf8Continuation(next)) {
            return Result<std::uint32_t, std::string>::Err("invalid UTF-8 at byte " +
                                                          std::to_string(start));
        }
        codePoint = (codePoint << 6) | static_cast<std::uint32_t>(next & 0x3Fu);
    }
    if ((length == 2 && codePoint < 0x80u) || (length == 3 && codePoint < 0x800u) ||
        (length == 4 && codePoint < 0x10000u)) {
        return Result<std::uint32_t, std::string>::Err("invalid UTF-8 at byte " +
                                                      std::to_string(start) +
                                                      ": overlong sequence");
    }
    if (!detail::isUtf8ScalarValue(codePoint)) {
        return Result<std::uint32_t, std::string>::Err("invalid UTF-8 at byte " +
                                                      std::to_string(start) +
                                                      ": invalid code point");
    }
    offset = start + length;
    return Result<std::uint32_t, std::string>::Ok(codePoint);
}

// Decodes the whole string into code points; fails on the first invalid byte.
inline Result<std::vector<std::uint32_t>, std::string> decodeUtf8(StringView text) {
    std::vector<std::uint32_t> codePoints;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const Result<std::uint32_t, std::string> next = nextCodepoint(text, offset);
        if (next.isErr()) {
            return Result<std::vector<std::uint32_t>, std::string>::Err(next.error());
        }
        codePoints.push_back(next.value());
    }
    return Result<std::vector<std::uint32_t>, std::string>::Ok(std::move(codePoints));
}

// Appends the UTF-8 encoding of `codePoint` to `out`. Returns false (without
// modifying `out`) when `codePoint` is a surrogate or greater than U+10FFFF.
inline bool appendUtf8(std::string& out, std::uint32_t codePoint) {
    if (codePoint <= 0x7Fu) {
        out.push_back(static_cast<char>(codePoint));
        return true;
    }
    if (codePoint <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (codePoint >> 6)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
        return true;
    }
    if (!detail::isUtf8ScalarValue(codePoint)) {
        return false;
    }
    if (codePoint <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (codePoint >> 12)));
        out.push_back(static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
        return true;
    }
    out.push_back(static_cast<char>(0xF0u | (codePoint >> 18)));
    out.push_back(static_cast<char>(0x80u | ((codePoint >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (codePoint & 0x3Fu)));
    return true;
}

// Encodes a single code point as UTF-8 text.
inline Result<std::string, std::string> encodeUtf8(std::uint32_t codePoint) {
    std::string out;
    if (!appendUtf8(out, codePoint)) {
        return Result<std::string, std::string>::Err(
            "UTF-8: invalid code point U+" + std::to_string(codePoint));
    }
    return Result<std::string, std::string>::Ok(std::move(out));
}

}  // namespace encoding
}  // namespace bbcore
