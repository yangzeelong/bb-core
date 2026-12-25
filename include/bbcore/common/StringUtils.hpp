#pragma once

// StringUtils.hpp — case/trim helpers, prefix/suffix checks, split/join,
// replaceAll, parseBool/parseFloat, formatByteSize, IntegerParser<T>.

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace bbcore {
namespace common {

inline std::string toLower(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

inline std::string toUpper(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return text;
}

inline bool equalsIgnoreCase(const std::string& lhs, const std::string& rhs) {
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(lhs[i])) !=
            std::tolower(static_cast<unsigned char>(rhs[i]))) {
            return false;
        }
    }
    return true;
}

namespace detail {

inline unsigned char asciiToLower(unsigned char ch) noexcept {
    if (ch >= static_cast<unsigned char>('A') && ch <= static_cast<unsigned char>('Z')) {
        return static_cast<unsigned char>(ch + ('a' - 'A'));
    }
    return ch;
}

template <std::size_t SizeOfSizeT>
struct CaseInsensitiveFnv1a;

template <>
struct CaseInsensitiveFnv1a<4> {
    static std::size_t hash(const std::string& text) noexcept {
        std::uint32_t value = 2166136261u;
        for (std::size_t i = 0; i < text.size(); ++i) {
            value ^= static_cast<std::uint32_t>(
                asciiToLower(static_cast<unsigned char>(text[i])));
            value *= 16777619u;
        }
        return static_cast<std::size_t>(value);
    }
};

template <>
struct CaseInsensitiveFnv1a<8> {
    static std::size_t hash(const std::string& text) noexcept {
        std::uint64_t value = 14695981039346656037ULL;
        for (std::size_t i = 0; i < text.size(); ++i) {
            value ^= static_cast<std::uint64_t>(
                asciiToLower(static_cast<unsigned char>(text[i])));
            value *= 1099511628211ULL;
        }
        return static_cast<std::size_t>(value);
    }
};

} // namespace detail

// Strictly ASCII-only, locale-independent, zero-allocation case-insensitive
// equality, usable as the `Equal` parameter of HashMap/HashSet. Only bytes
// 'A'..'Z' are folded to 'a'..'z'; all other bytes (including 0x80..0xFF) are
// compared verbatim.
struct CaseInsensitiveEqual {
    bool operator()(const std::string& lhs, const std::string& rhs) const noexcept {
        if (lhs.size() != rhs.size()) {
            return false;
        }
        for (std::size_t i = 0; i < lhs.size(); ++i) {
            if (detail::asciiToLower(static_cast<unsigned char>(lhs[i])) !=
                detail::asciiToLower(static_cast<unsigned char>(rhs[i]))) {
                return false;
            }
        }
        return true;
    }
};

// Strictly ASCII-only, locale-independent, zero-allocation case-insensitive
// hash (streaming FNV-1a over ASCII-lowercased bytes), usable as the `Hash`
// parameter of HashMap/HashSet. Must be paired with CaseInsensitiveEqual:
//
//   HashMap<std::string, int, CaseInsensitiveHash, CaseInsensitiveEqual> headers;
struct CaseInsensitiveHash {
    std::size_t operator()(const std::string& text) const noexcept {
        return detail::CaseInsensitiveFnv1a<sizeof(std::size_t)>::hash(text);
    }
};

inline std::string trimStart(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    return text.substr(begin);
}

inline std::string trimEnd(const std::string& text) {
    std::size_t end = text.size();
    while (end > 0 && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(0, end);
}

inline std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(begin, end - begin);
}

inline bool startsWith(const std::string& text, const std::string& prefix) {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

inline bool endsWith(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

inline bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

inline std::string replaceAll(const std::string& text, const std::string& from,
                              const std::string& to) {
    if (from.empty()) {
        return text;
    }
    std::string out;
    out.reserve(text.size());
    std::size_t start = 0;
    for (;;) {
        const std::size_t pos = text.find(from, start);
        if (pos == std::string::npos) {
            out.append(text, start, std::string::npos);
            break;
        }
        out.append(text, start, pos - start);
        out.append(to);
        start = pos + from.size();
    }
    return out;
}

// Splits on a single delimiter; "a,b," yields {"a", "b", ""} and an empty
// input yields {""}, matching Rust's str::split.
inline std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t pos = text.find(delimiter, start);
        if (pos == std::string::npos) {
            parts.push_back(text.substr(start));
            return parts;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
}

// Splits on a multi-character delimiter; an empty delimiter returns {text}.
inline std::vector<std::string> split(const std::string& text, const std::string& delimiter) {
    if (delimiter.empty()) {
        return std::vector<std::string>(1, text);
    }
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (;;) {
        const std::size_t pos = text.find(delimiter, start);
        if (pos == std::string::npos) {
            parts.push_back(text.substr(start));
            return parts;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + delimiter.size();
    }
}

inline std::string join(const std::vector<std::string>& parts, const std::string& separator) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            out += separator;
        }
        out += parts[i];
    }
    return out;
}

template <typename Container>
inline std::string join(const Container& parts, const std::string& separator) {
    std::string out;
    bool first = true;
    for (const auto& part : parts) {
        if (!first) {
            out += separator;
        }
        out += part;
        first = false;
    }
    return out;
}

// Round-trip-safe text form for a floating-point value: max_digits10 digits
// guarantee that parsing the result back yields the same value.
template <typename T>
inline std::string floatToText(T value) {
    static_assert(std::is_floating_point<T>::value, "floatToText requires a floating-point type");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<T>::max_digits10) << value;
    return out.str();
}

// Formats a byte count with an automatically chosen unit: binary (1024) gives
// B/KiB/MiB/GiB/TiB/PiB, decimal (1000) gives B/KB/MB/GB/TB/PB. Values below
// the first unit stay integral ("512 B"); larger ones keep one decimal
// ("1.5 KiB"). Formatting uses the classic locale so the decimal separator is
// always '.'.
inline std::string formatByteSize(std::uint64_t bytes, bool binary = true) {
    static const char* const kBinaryUnits[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    static const char* const kDecimalUnits[] = {"B", "KB", "MB", "GB", "TB", "PB"};
    const char* const* units = binary ? kBinaryUnits : kDecimalUnits;
    const std::uint64_t base = binary ? 1024u : 1000u;
    if (bytes < base) {
        return std::to_string(bytes) + " B";
    }
    double value = static_cast<double>(bytes);
    const std::size_t unitCount = sizeof(kBinaryUnits) / sizeof(kBinaryUnits[0]);
    std::size_t unit = 0;
    while (value >= static_cast<double>(base) && unit + 1 < unitCount) {
        value /= static_cast<double>(base);
        ++unit;
    }
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(1) << value << ' ' << units[unit];
    return out.str();
}

// Parses common boolean spellings (case-insensitive, surrounding whitespace
// ignored): true/false, 1/0, yes/no, on/off.
inline bool parseBool(const std::string& text, bool& out, std::string& error) {
    const std::string lowered = toLower(trim(text));
    if (lowered == "true" || lowered == "1" || lowered == "yes" || lowered == "on") {
        out = true;
        return true;
    }
    if (lowered == "false" || lowered == "0" || lowered == "no" || lowered == "off") {
        out = false;
        return true;
    }
    error = "expected a boolean, got '" + text + "'";
    return false;
}

// Parses a finite floating-point value into `out`. Parsing is locale
// independent and rejects surrounding whitespace as well as values that
// overflow or underflow the target type.
template <typename T>
inline bool parseFloat(const std::string& text, T& out, std::string& error) {
    static_assert(std::is_floating_point<T>::value, "parseFloat requires a floating-point type");
    if (text.empty() || std::isspace(static_cast<unsigned char>(text[0]))) {
        error = "expected a floating-point number, got '" + text + "'";
        return false;
    }
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    in >> std::noskipws;
    long double value = 0.0L;
    in >> value;
    if (in.fail() || in.peek() != std::char_traits<char>::eof()) {
        error = "expected a floating-point number, got '" + text + "'";
        return false;
    }
    if (!std::isfinite(value) ||
        value > static_cast<long double>(std::numeric_limits<T>::max()) ||
        value < -static_cast<long double>(std::numeric_limits<T>::max())) {
        error = "floating-point value out of range: '" + text + "'";
        return false;
    }
    const T converted = static_cast<T>(value);
    if (value != 0.0L && converted == static_cast<T>(0)) {
        // Underflow to zero: the magnitude is too small for T to represent.
        error = "floating-point value out of range: '" + text + "'";
        return false;
    }
    out = converted;
    return true;
}

// Parses an integer into `out`. Returns false and fills `error` on failure, so
// this header stays free of any dependency on stdx/Result. Surrounding
// whitespace is rejected (call trim() first when it is acceptable).
template <typename T, bool Signed = std::is_signed<T>::value>
struct IntegerParser;

template <typename T>
struct IntegerParser<T, true> {
    static bool parse(const std::string& text, T& out, std::string& error) {
        if (text.empty() || std::isspace(static_cast<unsigned char>(text[0]))) {
            error = "expected an integer, got '" + text + "'";
            return false;
        }
        errno = 0;
        char* end = nullptr;
        const long long value = std::strtoll(text.c_str(), &end, 10);
        if (end == text.c_str() || *end != '\0') {
            error = "expected an integer, got '" + text + "'";
            return false;
        }
        if (errno == ERANGE || value < static_cast<long long>(std::numeric_limits<T>::min()) ||
            value > static_cast<long long>(std::numeric_limits<T>::max())) {
            error = "integer out of range: '" + text + "'";
            return false;
        }
        out = static_cast<T>(value);
        return true;
    }
};

template <typename T>
struct IntegerParser<T, false> {
    static bool parse(const std::string& text, T& out, std::string& error) {
        if (text.empty() || std::isspace(static_cast<unsigned char>(text[0])) ||
            text[0] == '-') {
            error = "expected a non-negative integer, got '" + text + "'";
            return false;
        }
        errno = 0;
        char* end = nullptr;
        const unsigned long long value = std::strtoull(text.c_str(), &end, 10);
        if (end == text.c_str() || *end != '\0') {
            error = "expected a non-negative integer, got '" + text + "'";
            return false;
        }
        if (errno == ERANGE ||
            value > static_cast<unsigned long long>(std::numeric_limits<T>::max())) {
            error = "integer out of range: '" + text + "'";
            return false;
        }
        out = static_cast<T>(value);
        return true;
    }
};

} // namespace common
} // namespace bbcore
