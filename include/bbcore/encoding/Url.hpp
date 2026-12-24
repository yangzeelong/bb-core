#pragma once

// Url.hpp — percent-encoding (RFC 3986) and application/x-www-form-urlencoded
// query string parsing.

#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace bbcore {
namespace encoding {

namespace detail {

inline bool isUrlUnreserved(unsigned char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
           (ch >= '0' && ch <= '9') || ch == '-' || ch == '.' || ch == '_' || ch == '~';
}

inline char upperHexDigit(unsigned int value) noexcept {
    const char* digits = "0123456789ABCDEF";
    return digits[value & 0x0Fu];
}

inline int hexValue(char ch) noexcept {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

inline std::string percentEncode(StringView text, bool spaceAsPlus) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text.data()[i]);
        if (isUrlUnreserved(ch)) {
            out.push_back(static_cast<char>(ch));
        } else if (spaceAsPlus && ch == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(upperHexDigit(static_cast<unsigned int>(ch >> 4)));
            out.push_back(upperHexDigit(static_cast<unsigned int>(ch & 0x0Fu)));
        }
    }
    return out;
}

inline Result<std::string, std::string> percentDecode(StringView text, bool plusAsSpace) {
    std::string out;
    out.reserve(text.size());
    const char* data = text.data();
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char ch = data[i];
        if (plusAsSpace && ch == '+') {
            out.push_back(' ');
            continue;
        }
        if (ch != '%') {
            out.push_back(ch);
            continue;
        }
        if (i + 2 >= text.size()) {
            return Result<std::string, std::string>::Err(
                "percent-encoding: truncated escape at byte " + std::to_string(i));
        }
        const int high = hexValue(data[i + 1]);
        const int low = hexValue(data[i + 2]);
        if (high < 0 || low < 0) {
            return Result<std::string, std::string>::Err(
                "percent-encoding: invalid escape '" + std::string(data + i, 3) +
                "' at byte " + std::to_string(i));
        }
        out.push_back(static_cast<char>((high << 4) | low));
        i += 2;
    }
    return Result<std::string, std::string>::Ok(std::move(out));
}

}  // namespace detail

// Percent-encodes every byte except RFC 3986 unreserved characters
// (`A-Z a-z 0-9 - . _ ~`). A space becomes `%20`.
inline std::string urlEncode(StringView text) {
    return detail::percentEncode(text, false);
}

// application/x-www-form-urlencoded encoding: a space becomes `+`.
inline std::string formEncode(StringView text) {
    return detail::percentEncode(text, true);
}

// Decodes `%XX` escapes (hex digits are case-insensitive). `+` is kept as a
// literal plus; use `formDecode` to decode `+` as a space.
inline Result<std::string, std::string> urlDecode(StringView text) {
    return detail::percentDecode(text, false);
}

// Decodes form-urlencoded text: `+` becomes a space and `%XX` escapes decode.
inline Result<std::string, std::string> formDecode(StringView text) {
    return detail::percentDecode(text, true);
}

// One `key=value` pair from a query string. When the source had no `=`,
// `hasValue` is false and `value` is empty.
struct QueryParam {
    std::string key;
    std::string value;
    bool hasValue = false;

    QueryParam() = default;
    QueryParam(std::string keyText, std::string valueText, bool present)
        : key(std::move(keyText)), value(std::move(valueText)), hasValue(present) {}
};

// Parses an application/x-www-form-urlencoded query string, with or without a
// leading `?`. Pairs are separated by `&`; empty segments are ignored; the
// first `=` splits key and value (later `=` belong to the value). Keys and
// values are form-decoded (`+` -> space, `%XX` -> byte). Duplicate keys are
// kept in order. Malformed percent escapes return an error.
inline Result<std::vector<QueryParam>, std::string> parseQuery(StringView query) {
    std::vector<QueryParam> params;
    const char* data = query.data();
    const std::size_t size = query.size();
    std::size_t start = (size > 0 && data[0] == '?') ? 1u : 0u;
    for (std::size_t i = start; i <= size; ++i) {
        if (i != size && data[i] != '&') {
            continue;
        }
        const std::size_t length = i - start;
        if (length > 0) {
            std::size_t equals = length;
            for (std::size_t j = 0; j < length; ++j) {
                if (data[start + j] == '=') {
                    equals = j;
                    break;
                }
            }
            const StringView keyText(data + start, equals);
            const Result<std::string, std::string> key = detail::percentDecode(keyText, true);
            if (key.isErr()) {
                return Result<std::vector<QueryParam>, std::string>::Err("query key: " +
                                                                         key.error());
            }
            if (equals == length) {
                params.push_back(QueryParam(key.value(), std::string(), false));
            } else {
                const StringView valueText(data + start + equals + 1, length - equals - 1);
                const Result<std::string, std::string> value =
                    detail::percentDecode(valueText, true);
                if (value.isErr()) {
                    return Result<std::vector<QueryParam>, std::string>::Err("query value: " +
                                                                             value.error());
                }
                params.push_back(QueryParam(key.value(), value.value(), true));
            }
        }
        start = i + 1;
    }
    return Result<std::vector<QueryParam>, std::string>::Ok(std::move(params));
}

}  // namespace encoding
}  // namespace bbcore
