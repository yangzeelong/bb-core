#pragma once

#include "bbcore/collections/Bytes.hpp"
#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"
#include "bbcore/stdx/Unit.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace bbcore {
namespace fs {

// Cross-platform path value type in the spirit of Python's pathlib.Path.
//
// Parsing is platform-independent: both '/' and '\' are recognized as
// separators on every host, Windows drive prefixes ("C:") and UNC roots
// ("//server/share") are understood everywhere, and the normalized internal
// representation always uses '/'. `asPosix()` returns that representation;
// `string()` swaps in the host separator ('\' on Windows, '/' elsewhere).
// OS-backed helpers (exists, readText, ...) are declared here but defined in
// FileSystem.hpp, so including this header alone never pulls in OS APIs.
class Path {
public:
    Path() : m_path(".") {}

    Path(const char* path)
        : m_path(detailNormalize(path == nullptr ? std::string() : std::string(path))) {}

    Path(const std::string& path) : m_path(detailNormalize(path)) {}

    Path(std::string&& path) : m_path(detailNormalize(path)) {}

    Path(StringView path)
        : m_path(detailNormalize(path.data() == nullptr
                                     ? std::string()
                                     : std::string(path.data(), path.size()))) {}

    // Normalized '/'-separated form.
    const std::string& asPosix() const noexcept { return m_path; }

    // Host-native separator form ('\' on Windows, '/' elsewhere).
    std::string string() const;

    bool isAbsolute() const noexcept;
    bool isRelative() const noexcept { return !isAbsolute(); }

    Path join(const Path& other) const;
    Path& operator/=(const Path& other) {
        *this = join(other);
        return *this;
    }
    Path operator/(const Path& other) const { return join(other); }

    Path parent() const;
    std::vector<Path> parents() const;

    std::string name() const;
    std::string stem() const;
    std::string suffix() const;
    std::vector<std::string> suffixes() const;

    // Replaces the final component. Invalid names (empty, ".", or containing a
    // separator) leave the path unchanged; the API never throws.
    Path withName(const std::string& name) const;
    // Replaces/removes the final suffix. A non-empty suffix must start with '.'
    // and contain no separator; invalid suffixes leave the path unchanged.
    Path withSuffix(const std::string& suffix) const;

    // Resolves "." and ".." lexically (no filesystem access).
    Path lexicallyNormal() const;

    // Relative path leading from `base` to `*this`. Both sides are resolved
    // lexically first, so "a/b/../c" is treated as "a/c". Returns Err when the
    // roots differ (drive letter, UNC share, absolute vs relative) or when
    // `*this` is not below `base`; `*this == base` yields ".".
    Result<Path, std::string> relativeTo(const Path& base) const;

    // Longest shared leading run of segments, compared case-sensitively after
    // lexical normalization. The root is preserved when both sides share it;
    // otherwise the result is relative. No shared segment yields Path() (".").
    Path commonPrefix(const Path& other) const;

    // True when `*this` equals `base` or lies below it. Segments are compared
    // whole and case-sensitively, so "a/bc" is not within "a/b". A different
    // root (drive, UNC share, absolute vs relative) is never within.
    bool isWithin(const Path& base) const;

    // Glob matching against the normalized '/'-separated path. Supported
    // wildcards: `*` (any run of non-separator characters), `?` (one
    // non-separator character), `**` (any characters including separators),
    // `**/` (zero or more directory segments; only special at the start of a
    // segment, elsewhere `**` acts as `**` followed by a literal separator)
    // and `[...]` character classes (`[!...]`/`[^...]` negates). A separator
    // in the pattern matches either '/' or '\'.
    bool matches(StringView pattern) const;

    bool operator==(const Path& other) const noexcept { return m_path == other.m_path; }
    bool operator!=(const Path& other) const noexcept { return m_path != other.m_path; }

    // Filesystem helpers; defined in FileSystem.hpp.
    Result<bool, std::string> exists() const;
    Result<bool, std::string> isFile() const;
    Result<bool, std::string> isDir() const;
    Result<bool, std::string> isDirectory() const;
    Result<std::uint64_t, std::string> fileSize() const;
    Result<std::string, std::string> readText() const;
    Result<Unit, std::string> writeText(StringView text) const;
    Result<Bytes, std::string> readBytes() const;
    Result<Unit, std::string> writeBytes(const Bytes& bytes) const;
    Result<Unit, std::string> mkdir(bool parents = false) const;
    Result<Unit, std::string> rmdir() const;
    Result<Unit, std::string> unlink() const;
    Result<std::vector<Path>, std::string> iterDir() const;

private:
    static std::string detailNormalize(const std::string& raw);

    std::string m_path;
};

namespace detail {

enum class PathKind { Relative, Root, DriveAbsolute, DriveRelative, Unc };

struct PathParts {
    PathKind kind;
    std::string prefix;
    std::vector<std::string> parts;

    PathParts() : kind(PathKind::Relative), prefix(), parts() {}
};

inline bool isAsciiAlpha(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

inline std::string joinSegments(const std::vector<std::string>& parts, std::size_t start = 0) {
    std::string result;
    for (std::size_t i = start; i < parts.size(); ++i) {
        if (i > start) {
            result += '/';
        }
        result += parts[i];
    }
    return result;
}

inline std::vector<std::string> splitSegments(const std::string& text) {
    std::vector<std::string> parts;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == '/') {
            ++i;
        }
        const std::size_t start = i;
        while (i < text.size() && text[i] != '/') {
            ++i;
        }
        if (i > start) {
            std::string segment = text.substr(start, i - start);
            if (segment != ".") {
                parts.push_back(std::move(segment));
            }
        }
    }
    return parts;
}

inline PathParts parseNormalized(const std::string& canonical) {
    PathParts result;
    if (canonical.size() >= 2 && isAsciiAlpha(canonical[0]) && canonical[1] == ':') {
        const std::string drive = canonical.substr(0, 2);
        if (canonical.size() >= 3 && canonical[2] == '/') {
            result.kind = PathKind::DriveAbsolute;
            result.prefix = drive + "/";
            result.parts = splitSegments(canonical.substr(3));
        } else {
            result.kind = PathKind::DriveRelative;
            result.prefix = drive;
            result.parts = splitSegments(canonical.substr(2));
        }
        return result;
    }
    if (canonical.size() >= 2 && canonical[0] == '/' && canonical[1] == '/') {
        std::vector<std::string> segments = splitSegments(canonical.substr(2));
        if (segments.size() >= 2) {
            result.kind = PathKind::Unc;
            result.prefix = "//" + segments[0] + "/" + segments[1];
            result.parts.assign(segments.begin() + 2, segments.end());
            return result;
        }
        result.kind = PathKind::Root;
        result.prefix = "/";
        result.parts = std::move(segments);
        return result;
    }
    if (!canonical.empty() && canonical[0] == '/') {
        result.kind = PathKind::Root;
        result.prefix = "/";
        result.parts = splitSegments(canonical.substr(1));
        return result;
    }
    result.kind = PathKind::Relative;
    result.parts = splitSegments(canonical);
    return result;
}

inline std::string buildPath(const PathParts& path) {
    switch (path.kind) {
    case PathKind::Root:
        return "/" + joinSegments(path.parts);
    case PathKind::Unc: {
        if (path.parts.empty()) {
            return path.prefix;
        }
        return path.prefix + "/" + joinSegments(path.parts);
    }
    case PathKind::DriveAbsolute:
        return path.prefix + joinSegments(path.parts);
    case PathKind::DriveRelative:
        return path.prefix + joinSegments(path.parts);
    case PathKind::Relative:
    default:
        if (path.parts.empty()) {
            return ".";
        }
        return joinSegments(path.parts);
    }
}

inline std::string normalizeRaw(const std::string& raw) {
    std::string text = raw;
    for (char& c : text) {
        if (c == '\\') {
            c = '/';
        }
    }
    if (text.size() >= 2 && isAsciiAlpha(text[0]) && text[1] == ':') {
        const std::string drive = text.substr(0, 2);
        if (text.size() >= 3 && text[2] == '/') {
            const std::vector<std::string> parts = splitSegments(text.substr(3));
            return drive + "/" + joinSegments(parts);
        }
        const std::vector<std::string> parts = splitSegments(text.substr(2));
        return drive + joinSegments(parts);
    }
    if (text.size() >= 2 && text[0] == '/' && text[1] == '/') {
        if (text.size() < 3 || text[2] != '/') {
            const std::vector<std::string> segments = splitSegments(text.substr(2));
            if (segments.size() >= 2) {
                const std::string prefix = "//" + segments[0] + "/" + segments[1];
                const std::string rest = joinSegments(segments, 2);
                return rest.empty() ? prefix : prefix + "/" + rest;
            }
            if (segments.empty()) {
                return "/";
            }
            return "/" + joinSegments(segments);
        }
        const std::vector<std::string> parts = splitSegments(text.substr(1));
        return "/" + joinSegments(parts);
    }
    if (!text.empty() && text[0] == '/') {
        const std::vector<std::string> parts = splitSegments(text.substr(1));
        return "/" + joinSegments(parts);
    }
    const std::vector<std::string> parts = splitSegments(text);
    if (parts.empty()) {
        return ".";
    }
    return joinSegments(parts);
}

inline std::string computeSuffix(const std::string& name) {
    if (name.empty() || name.back() == '.') {
        return std::string();
    }
    const std::size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) {
        return std::string();
    }
    return name.substr(dot);
}

inline std::vector<std::string> computeSuffixes(const std::string& name) {
    std::vector<std::string> result;
    if (name.empty() || name.back() == '.') {
        return result;
    }
    std::size_t first = 0;
    while (first < name.size() && name[first] == '.') {
        ++first;
    }
    std::vector<std::size_t> dots;
    for (std::size_t i = first; i < name.size(); ++i) {
        if (name[i] == '.') {
            dots.push_back(i);
        }
    }
    for (std::size_t i = 0; i < dots.size(); ++i) {
        const std::size_t begin = dots[i];
        const std::size_t end = (i + 1 < dots.size()) ? dots[i + 1] : name.size();
        result.push_back(name.substr(begin, end - begin));
    }
    return result;
}

inline bool isGlobSeparator(char ch) { return ch == '/' || ch == '\\'; }

struct GlobToken {
    enum class Kind { Literal, AnyChar, Star, DoubleStar, DoubleStarSlash, Class };

    Kind kind = Kind::Literal;
    char literal = '\0';
    bool negated = false;
    std::vector<std::pair<char, char>> ranges;
};

inline bool globClassMatches(const GlobToken& token, char ch) {
    bool matched = false;
    const unsigned char code = static_cast<unsigned char>(ch);
    for (const std::pair<char, char>& range : token.ranges) {
        const unsigned char low = static_cast<unsigned char>(range.first);
        const unsigned char high = static_cast<unsigned char>(range.second);
        if (code >= low && code <= high) {
            matched = true;
            break;
        }
    }
    return token.negated ? !matched : matched;
}

inline std::vector<GlobToken> globTokenize(StringView pattern) {
    std::vector<GlobToken> tokens;
    std::size_t i = 0;
    while (i < pattern.size()) {
        const char ch = pattern[i];
        if (isGlobSeparator(ch)) {
            GlobToken token;
            token.kind = GlobToken::Kind::Literal;
            token.literal = '/';
            tokens.push_back(token);
            ++i;
            continue;
        }
        if (ch == '*') {
            if (i + 1 < pattern.size() && pattern[i + 1] == '*') {
                const bool atSegmentStart = i == 0 || isGlobSeparator(pattern[i - 1]);
                if (atSegmentStart && i + 2 < pattern.size() &&
                    isGlobSeparator(pattern[i + 2])) {
                    GlobToken token;
                    token.kind = GlobToken::Kind::DoubleStarSlash;
                    tokens.push_back(token);
                    i += 3;
                } else {
                    GlobToken token;
                    token.kind = GlobToken::Kind::DoubleStar;
                    tokens.push_back(token);
                    i += 2;
                }
            } else {
                GlobToken token;
                token.kind = GlobToken::Kind::Star;
                tokens.push_back(token);
                ++i;
                while (i < pattern.size() && pattern[i] == '*') {
                    ++i;
                }
            }
            continue;
        }
        if (ch == '?') {
            GlobToken token;
            token.kind = GlobToken::Kind::AnyChar;
            tokens.push_back(token);
            ++i;
            continue;
        }
        if (ch == '[') {
            std::size_t j = i + 1;
            GlobToken token;
            token.kind = GlobToken::Kind::Class;
            if (j < pattern.size() && (pattern[j] == '!' || pattern[j] == '^')) {
                token.negated = true;
                ++j;
            }
            bool closed = false;
            while (j < pattern.size()) {
                if (pattern[j] == ']' && !token.ranges.empty()) {
                    closed = true;
                    break;
                }
                char low = pattern[j];
                if (j + 2 < pattern.size() && pattern[j + 1] == '-' && pattern[j + 2] != ']') {
                    char high = pattern[j + 2];
                    if (low > high) {
                        const char swap = low;
                        low = high;
                        high = swap;
                    }
                    token.ranges.push_back(std::make_pair(low, high));
                    j += 3;
                } else {
                    token.ranges.push_back(std::make_pair(low, low));
                    ++j;
                }
            }
            if (!closed) {
                GlobToken literal;
                literal.kind = GlobToken::Kind::Literal;
                literal.literal = '[';
                tokens.push_back(literal);
                ++i;
                continue;
            }
            tokens.push_back(token);
            i = j + 1;
            continue;
        }
        GlobToken token;
        token.kind = GlobToken::Kind::Literal;
        token.literal = ch;
        tokens.push_back(token);
        ++i;
    }
    return tokens;
}

} // namespace detail

// Matches `text` against a glob pattern. See `Path::matches` for the syntax.
inline bool globMatch(StringView pattern, StringView text) {
    std::string normalizedText;
    normalizedText.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        normalizedText.push_back(detail::isGlobSeparator(text[i]) ? '/' : text[i]);
    }
    const std::vector<detail::GlobToken> tokens = detail::globTokenize(pattern);
    const std::size_t tokenCount = tokens.size();
    const std::size_t textSize = normalizedText.size();
    // Guard the DP table size against multiplication overflow.
    if (tokenCount + 1 > (std::numeric_limits<std::size_t>::max)() / (textSize + 1)) {
        return false;
    }
    std::vector<unsigned char> table((tokenCount + 1) * (textSize + 1), 0);
    auto cell = [&](std::size_t tokenIndex, std::size_t textIndex) -> unsigned char& {
        return table[tokenIndex * (textSize + 1) + textIndex];
    };
    cell(tokenCount, textSize) = 1;
    for (std::size_t i = tokenCount; i-- > 0;) {
        for (std::size_t j = textSize + 1; j-- > 0;) {
            const detail::GlobToken& token = tokens[i];
            bool matched = false;
            switch (token.kind) {
            case detail::GlobToken::Kind::Literal:
                matched = j < textSize && normalizedText[j] == token.literal &&
                          cell(i + 1, j + 1) != 0;
                break;
            case detail::GlobToken::Kind::AnyChar:
                matched = j < textSize && normalizedText[j] != '/' &&
                          cell(i + 1, j + 1) != 0;
                break;
            case detail::GlobToken::Kind::Star:
                matched = cell(i + 1, j) != 0 ||
                          (j < textSize && normalizedText[j] != '/' &&
                           cell(i, j + 1) != 0);
                break;
            case detail::GlobToken::Kind::DoubleStar:
                matched = cell(i + 1, j) != 0 || (j < textSize && cell(i, j + 1) != 0);
                break;
            case detail::GlobToken::Kind::DoubleStarSlash: {
                matched = cell(i + 1, j) != 0;
                if (!matched) {
                    std::size_t slash = normalizedText.find('/', j);
                    while (slash != std::string::npos) {
                        if (cell(i, slash + 1) != 0) {
                            matched = true;
                            break;
                        }
                        slash = normalizedText.find('/', slash + 1);
                    }
                }
                break;
            }
            case detail::GlobToken::Kind::Class:
                matched = j < textSize && normalizedText[j] != '/' &&
                          detail::globClassMatches(token, normalizedText[j]) &&
                          cell(i + 1, j + 1) != 0;
                break;
            }
            cell(i, j) = matched ? 1 : 0;
        }
    }
    return cell(0, 0) != 0;
}

inline std::string Path::detailNormalize(const std::string& raw) {
    return detail::normalizeRaw(raw);
}

inline std::string Path::string() const {
#ifdef _WIN32
    std::string native = m_path;
    for (char& c : native) {
        if (c == '/') {
            c = '\\';
        }
    }
    return native;
#else
    return m_path;
#endif
}

inline bool Path::isAbsolute() const noexcept {
    if (m_path.empty()) {
        return false;
    }
    if (m_path.size() >= 3 && detail::isAsciiAlpha(m_path[0]) && m_path[1] == ':' &&
        m_path[2] == '/') {
        return true;
    }
    return m_path[0] == '/';
}

inline Path Path::join(const Path& other) const {
    if (other.m_path == ".") {
        return *this;
    }
    const detail::PathParts rhs = detail::parseNormalized(other.m_path);
    switch (rhs.kind) {
    case detail::PathKind::Root:
    case detail::PathKind::Unc:
    case detail::PathKind::DriveAbsolute:
        return other;
    case detail::PathKind::DriveRelative: {
        const detail::PathParts lhs = detail::parseNormalized(m_path);
        const bool lhsHasDrive = lhs.kind == detail::PathKind::DriveAbsolute ||
                                 lhs.kind == detail::PathKind::DriveRelative;
        if (lhsHasDrive && lhs.prefix.size() >= 2 &&
            lhs.prefix.compare(0, 2, rhs.prefix) == 0) {
            detail::PathParts combined = lhs;
            combined.parts.insert(combined.parts.end(), rhs.parts.begin(), rhs.parts.end());
            return Path(detail::buildPath(combined));
        }
        return other;
    }
    case detail::PathKind::Relative:
    default:
        break;
    }
    if (m_path == ".") {
        return other;
    }
    detail::PathParts lhs = detail::parseNormalized(m_path);
    lhs.parts.insert(lhs.parts.end(), rhs.parts.begin(), rhs.parts.end());
    return Path(detail::buildPath(lhs));
}

inline Path Path::parent() const {
    detail::PathParts parts = detail::parseNormalized(m_path);
    if (parts.parts.empty()) {
        if (parts.kind == detail::PathKind::Relative) {
            return Path(".");
        }
        return *this;
    }
    parts.parts.pop_back();
    if (parts.kind == detail::PathKind::Relative && parts.parts.empty()) {
        return Path(".");
    }
    return Path(detail::buildPath(parts));
}

inline std::vector<Path> Path::parents() const {
    std::vector<Path> result;
    Path current = parent();
    while (current != *this) {
        result.push_back(current);
        const Path next = current.parent();
        if (next == current) {
            break;
        }
        current = next;
    }
    return result;
}

inline std::string Path::name() const {
    const detail::PathParts parts = detail::parseNormalized(m_path);
    return parts.parts.empty() ? std::string() : parts.parts.back();
}

inline std::string Path::suffix() const {
    return detail::computeSuffix(name());
}

inline std::string Path::stem() const {
    const std::string fileName = name();
    const std::string fileSuffix = detail::computeSuffix(fileName);
    return fileName.substr(0, fileName.size() - fileSuffix.size());
}

inline std::vector<std::string> Path::suffixes() const {
    return detail::computeSuffixes(name());
}

inline Path Path::withName(const std::string& name) const {
    if (name.empty() || name == "." || name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos) {
        return *this;
    }
    detail::PathParts parts = detail::parseNormalized(m_path);
    if (parts.parts.empty()) {
        return *this;
    }
    parts.parts.back() = name;
    return Path(detail::buildPath(parts));
}

inline Path Path::withSuffix(const std::string& suffix) const {
    if (!suffix.empty()) {
        if (suffix == "." || suffix[0] != '.' || suffix.find('/') != std::string::npos ||
            suffix.find('\\') != std::string::npos) {
            return *this;
        }
    }
    detail::PathParts parts = detail::parseNormalized(m_path);
    if (parts.parts.empty()) {
        return *this;
    }
    const std::string& current = parts.parts.back();
    const std::string currentSuffix = detail::computeSuffix(current);
    const std::string stem = current.substr(0, current.size() - currentSuffix.size());
    parts.parts.back() = stem + suffix;
    return Path(detail::buildPath(parts));
}

inline Path Path::lexicallyNormal() const {
    detail::PathParts parts = detail::parseNormalized(m_path);
    const bool absolute = parts.kind == detail::PathKind::Root ||
                          parts.kind == detail::PathKind::DriveAbsolute ||
                          parts.kind == detail::PathKind::Unc;
    std::vector<std::string> stack;
    for (const std::string& part : parts.parts) {
        if (part == "..") {
            if (!stack.empty() && stack.back() != "..") {
                stack.pop_back();
            } else if (!absolute) {
                stack.push_back(part);
            }
        } else if (!part.empty() && part != ".") {
            stack.push_back(part);
        }
    }
    parts.parts = std::move(stack);
    return Path(detail::buildPath(parts));
}

inline Result<Path, std::string> Path::relativeTo(const Path& base) const {
    const detail::PathParts self = detail::parseNormalized(lexicallyNormal().asPosix());
    const detail::PathParts root = detail::parseNormalized(base.lexicallyNormal().asPosix());
    if (self.kind != root.kind || self.prefix != root.prefix) {
        return Result<Path, std::string>::Err("fs::relativeTo: " + string() +
                                              ": different root than " + base.string());
    }
    std::size_t common = 0;
    while (common < root.parts.size() && common < self.parts.size() &&
           root.parts[common] == self.parts[common]) {
        ++common;
    }
    if (common != root.parts.size()) {
        return Result<Path, std::string>::Err("fs::relativeTo: " + string() +
                                              ": not under " + base.string());
    }
    if (common == self.parts.size()) {
        return Result<Path, std::string>::Ok(Path("."));
    }
    return Result<Path, std::string>::Ok(Path(detail::joinSegments(self.parts, common)));
}

inline Path Path::commonPrefix(const Path& other) const {
    const detail::PathParts lhs = detail::parseNormalized(lexicallyNormal().asPosix());
    const detail::PathParts rhs = detail::parseNormalized(other.lexicallyNormal().asPosix());
    std::size_t common = 0;
    while (common < lhs.parts.size() && common < rhs.parts.size() &&
           lhs.parts[common] == rhs.parts[common]) {
        ++common;
    }
    if (common == 0) {
        return Path();
    }
    detail::PathParts result;
    if (lhs.kind == rhs.kind && lhs.prefix == rhs.prefix) {
        result.kind = lhs.kind;
        result.prefix = lhs.prefix;
    }
    for (std::size_t i = 0; i < common; ++i) {
        result.parts.push_back(lhs.parts[i]);
    }
    return Path(detail::buildPath(result));
}

inline bool Path::isWithin(const Path& base) const {
    const detail::PathParts self = detail::parseNormalized(lexicallyNormal().asPosix());
    const detail::PathParts root = detail::parseNormalized(base.lexicallyNormal().asPosix());
    if (self.kind != root.kind || self.prefix != root.prefix) {
        return false;
    }
    if (self.parts.size() < root.parts.size()) {
        return false;
    }
    for (std::size_t i = 0; i < root.parts.size(); ++i) {
        if (self.parts[i] != root.parts[i]) {
            return false;
        }
    }
    return true;
}

inline bool Path::matches(StringView pattern) const {
    return globMatch(pattern, StringView(m_path));
}

} // namespace fs
} // namespace bbcore
