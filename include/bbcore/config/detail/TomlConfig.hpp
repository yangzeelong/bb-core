#pragma once

// TomlConfig.hpp - built-in TOML implementation (TomlConfig), no third-party
// dependency.
//
// Supported subset (TOML 1.0):
//   - Comments (`# ...` to end of line), blank lines and surrounding
//     whitespace.
//   - Keys: bare keys (`A-Za-z0-9_-`), quoted keys (basic `"..."` and literal
//     `'...'`) and dotted keys (`a.b = 1`). Quoted keys are stored verbatim;
//     a quoted key containing a dot is parsed and stored literally, but the
//     public dotted-path lookup API cannot address it.
//   - Tables: `[table]`, nested `[a.b]` (super-tables are created implicitly),
//     and arrays of tables `[[products]]` (including `[products.details]`
//     addressing the last element of the array).
//   - Values: basic strings with escapes (\b \t \n \f \r \" \\ \uXXXX
//     \UXXXXXXXX), literal strings, multi-line basic `"""..."""` and literal
//     `'''...'''` strings (leading newline trimmed, line-ending backslash
//     supported in basic strings), decimal/hex/octal/binary integers with
//     underscores, floats with exponent and underscores, booleans, arrays
//     (nested, multi-line, trailing comma allowed, comments allowed inside),
//     and inline tables.
//   - Duplicate keys, duplicate tables, re-rooting a key that already has a
//     different kind, and syntax errors are reported as ParseError with the
//     line number; a failed parse drops the previous document.
//   - Not supported: date/time values, non-finite floats (`inf`/`nan`), and
//     newlines inside inline tables (both rejected with a ParseError).
//   - Relaxation: a table created by a dotted key may still be extended by a
//     later `[a.b]` header (TOML 1.0 rejects that); only redefining the exact
//     dotted leaf is reported as an error.
//   - save() writes the target file directly, so a write failure can leave a
//     truncated file behind; callers that need atomic replacement should write
//     to a temporary path and rename it themselves.
//
// Values are stored typed (string/bool/int/uint/double/array/table). Reading
// through IConfig returns the scalar text form (decimal integers, bool as
// "true"/"false", floats in round-trip-safe form), so ConfigValue<T> and the
// rest of the parser layer behave the same as with the JSON/YAML backends.
// Arrays of tables and tables are not addressable as scalars; `has(key)`
// reports them as present. Write-back stores insertion order; tables and
// arrays of tables are emitted as sections after the current table's keys.

#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

#include "bbcore/common/StringUtils.hpp"
#include "bbcore/config/ConfigTypes.hpp"
#include "bbcore/config/detail/FileIo.hpp"
#include "bbcore/config/IConfig.hpp"
#include "bbcore/config/detail/KeyPath.hpp"

namespace bbcore {
namespace config {

class TomlConfig : public IConfig {
private:
    struct Node {
        enum class Kind { Scalar, Array, Table };

        Kind kind;
        ConfigNodeType scalarType;
        std::string text;
        std::vector<Node> items;
        bool arrayOfTables;
        std::vector<std::pair<std::string, Node>> entries;
        std::map<std::string, std::size_t> index;
        bool tableDefined;
        bool tableDotted;

        Node()
            : kind(Kind::Scalar),
              scalarType(ConfigNodeType::String),
              arrayOfTables(false),
              tableDefined(false),
              tableDotted(false) {}

        static Node makeTable() {
            Node node;
            node.kind = Kind::Table;
            return node;
        }

        static Node makeArray(bool ofTables) {
            Node node;
            node.kind = Kind::Array;
            node.arrayOfTables = ofTables;
            return node;
        }
    };

    // Character-level parser over the whole document; tracks the current line
    // for error messages and skips newlines/comments inside arrays itself.
    class Parser {
    public:
        explicit Parser(const std::string& source)
            : m_source(source), m_pos(0), m_line(1), m_error() {}

        bool parse(Node& root, std::string& error) {
            Node* current = &root;
            for (;;) {
                skipWhitespaceNewlinesAndComments();
                if (atEnd()) {
                    break;
                }
                if (peek() == '[') {
                    if (!parseTableHeader(root, current)) {
                        error = m_error;
                        return false;
                    }
                    if (!expectLineEnd()) {
                        error = m_error;
                        return false;
                    }
                } else {
                    if (!parseKeyValue(*current)) {
                        error = m_error;
                        return false;
                    }
                    if (!expectLineEnd()) {
                        error = m_error;
                        return false;
                    }
                }
            }
            error.clear();
            return true;
        }

    private:
        // ---------------------------------------------------------------
        // Low-level cursor and error helpers
        // ---------------------------------------------------------------
        bool fail(const std::string& message) {
            if (m_error.empty()) {
                m_error = "line " + std::to_string(m_line) + ": " + message;
            }
            return false;
        }

        Node* failNode(const std::string& message) {
            fail(message);
            return nullptr;
        }

        bool atEnd() const { return m_pos >= m_source.size(); }

        char peek(std::size_t offset = 0) const {
            const std::size_t position = m_pos + offset;
            return position < m_source.size() ? m_source[position] : '\0';
        }

        void advance() {
            if (m_pos >= m_source.size()) {
                return;
            }
            if (m_source[m_pos] == '\n') {
                ++m_line;
            }
            ++m_pos;
        }

        void skipSpaces() {
            while (!atEnd() && (peek() == ' ' || peek() == '\t')) {
                advance();
            }
        }

        void skipComment() {
            if (peek() != '#') {
                return;
            }
            while (!atEnd() && peek() != '\n') {
                advance();
            }
        }

        bool consumeNewline() {
            if (peek() == '\r' && peek(1) == '\n') {
                advance();
                advance();
                return true;
            }
            if (peek() == '\n') {
                advance();
                return true;
            }
            return false;
        }

        void skipWhitespaceNewlinesAndComments() {
            for (;;) {
                skipSpaces();
                if (peek() == '#') {
                    skipComment();
                    continue;
                }
                if (consumeNewline()) {
                    continue;
                }
                break;
            }
        }

        bool expectLineEnd() {
            skipSpaces();
            if (peek() == '#') {
                skipComment();
            }
            if (atEnd()) {
                return true;
            }
            if (consumeNewline()) {
                return true;
            }
            return fail("unexpected text at end of line");
        }

        // ---------------------------------------------------------------
        // Keys
        // ---------------------------------------------------------------
        static bool isBareKeyChar(char ch) {
            return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                   (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        }

        static std::string joinKeyPath(const std::vector<std::string>& segments) {
            std::string joined;
            for (std::size_t i = 0; i < segments.size(); ++i) {
                if (i != 0) {
                    joined += '.';
                }
                joined += segments[i];
            }
            return joined;
        }

        bool parseSingleKey(std::string& key) {
            skipSpaces();
            const char ch = peek();
            if (ch == '"') {
                return parseBasicString(key);
            }
            if (ch == '\'') {
                return parseLiteralString(key);
            }
            if (!isBareKeyChar(ch)) {
                return fail("expected a key");
            }
            key.clear();
            while (!atEnd() && isBareKeyChar(peek())) {
                key += peek();
                advance();
            }
            return true;
        }

        bool parseKeyPath(std::vector<std::string>& segments) {
            segments.clear();
            std::string key;
            if (!parseSingleKey(key)) {
                return false;
            }
            segments.push_back(key);
            for (;;) {
                skipSpaces();
                if (peek() != '.') {
                    break;
                }
                advance();
                skipSpaces();
                if (!parseSingleKey(key)) {
                    return false;
                }
                segments.push_back(key);
            }
            return true;
        }

        // Inserts `value` under the dotted path `segments` of `table`,
        // creating intermediate dotted tables and rejecting conflicts.
        bool insertDotted(Node& table, const std::vector<std::string>& segments, Node&& value) {
            Node* current = &table;
            for (std::size_t i = 0; i + 1 < segments.size(); ++i) {
                const std::string& segment = segments[i];
                std::map<std::string, std::size_t>::iterator found = current->index.find(segment);
                if (found == current->index.end()) {
                    Node child = Node::makeTable();
                    child.tableDotted = true;
                    // Push first, then index: if push_back throws, the index
                    // never points past the end of entries.
                    current->entries.push_back(std::make_pair(segment, std::move(child)));
                    const std::size_t position = current->entries.size() - 1;
                    current->index[segment] = position;
                    current = &current->entries[position].second;
                } else {
                    Node& child = current->entries[found->second].second;
                    if (child.kind != Node::Kind::Table) {
                        return fail("key '" + joinKeyPath(segments) +
                                    "' conflicts with a non-table value");
                    }
                    current = &child;
                }
            }
            const std::string& leaf = segments.back();
            if (current->index.find(leaf) != current->index.end()) {
                return fail("duplicate key '" + joinKeyPath(segments) + "'");
            }
            // Push first, then index: if push_back throws, the index never
            // points past the end of entries.
            current->entries.push_back(std::make_pair(leaf, std::move(value)));
            current->index[leaf] = current->entries.size() - 1;
            return true;
        }

        // ---------------------------------------------------------------
        // Strings
        // ---------------------------------------------------------------
        static bool isControlChar(char ch) {
            const unsigned char c = static_cast<unsigned char>(ch);
            return c < 0x20 || c == 0x7F;
        }

        static int hexValue(char ch) {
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

        static void appendUtf8(std::string& out, unsigned long codePoint) {
            if (codePoint <= 0x7Ful) {
                out += static_cast<char>(codePoint);
            } else if (codePoint <= 0x7FFul) {
                out += static_cast<char>(0xC0u | (codePoint >> 6));
                out += static_cast<char>(0x80u | (codePoint & 0x3Fu));
            } else if (codePoint <= 0xFFFFul) {
                out += static_cast<char>(0xE0u | (codePoint >> 12));
                out += static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu));
                out += static_cast<char>(0x80u | (codePoint & 0x3Fu));
            } else {
                out += static_cast<char>(0xF0u | (codePoint >> 18));
                out += static_cast<char>(0x80u | ((codePoint >> 12) & 0x3Fu));
                out += static_cast<char>(0x80u | ((codePoint >> 6) & 0x3Fu));
                out += static_cast<char>(0x80u | (codePoint & 0x3Fu));
            }
        }

        bool parseUnicodeEscape(int digits, std::string& out) {
            unsigned long codePoint = 0;
            for (int i = 0; i < digits; ++i) {
                if (atEnd()) {
                    return fail("unterminated unicode escape");
                }
                const int value = hexValue(peek());
                if (value < 0) {
                    return fail("invalid unicode escape");
                }
                codePoint = codePoint * 16 + static_cast<unsigned long>(value);
                advance();
            }
            if (codePoint > 0x10FFFFul || (codePoint >= 0xD800ul && codePoint <= 0xDFFFul)) {
                return fail("invalid unicode code point");
            }
            appendUtf8(out, codePoint);
            return true;
        }

        bool parseEscape(std::string& out) {
            if (atEnd()) {
                return fail("unterminated escape sequence");
            }
            const char esc = peek();
            advance();
            switch (esc) {
                case 'b':
                    out += '\b';
                    return true;
                case 't':
                    out += '\t';
                    return true;
                case 'n':
                    out += '\n';
                    return true;
                case 'f':
                    out += '\f';
                    return true;
                case 'r':
                    out += '\r';
                    return true;
                case '"':
                    out += '"';
                    return true;
                case '\\':
                    out += '\\';
                    return true;
                case 'u':
                    return parseUnicodeEscape(4, out);
                case 'U':
                    return parseUnicodeEscape(8, out);
                default:
                    break;
            }
            return fail("invalid escape sequence '\\" + std::string(1, esc) + "'");
        }

        bool parseBasicString(std::string& out) {
            advance(); // opening quote
            out.clear();
            for (;;) {
                if (atEnd()) {
                    return fail("unterminated string");
                }
                const char ch = peek();
                if (ch == '"') {
                    advance();
                    return true;
                }
                if (ch == '\n' || ch == '\r') {
                    return fail("newline is not allowed in a basic string");
                }
                if (ch == '\\') {
                    advance();
                    if (!parseEscape(out)) {
                        return false;
                    }
                    continue;
                }
                if (ch != '\t' && isControlChar(ch)) {
                    return fail("control character is not allowed in a string");
                }
                out += ch;
                advance();
            }
        }

        bool parseLiteralString(std::string& out) {
            advance(); // opening quote
            out.clear();
            for (;;) {
                if (atEnd()) {
                    return fail("unterminated literal string");
                }
                const char ch = peek();
                if (ch == '\'') {
                    advance();
                    return true;
                }
                if (ch == '\n' || ch == '\r') {
                    return fail("newline is not allowed in a literal string");
                }
                if (ch != '\t' && isControlChar(ch)) {
                    return fail("control character is not allowed in a string");
                }
                out += ch;
                advance();
            }
        }

        bool parseMultilineBasicString(std::string& out) {
            advance();
            advance();
            advance();
            out.clear();
            // A newline immediately following the opening delimiter is trimmed.
            if (peek() == '\r' && peek(1) == '\n') {
                advance();
                advance();
            } else if (peek() == '\n') {
                advance();
            }
            for (;;) {
                if (atEnd()) {
                    return fail("unterminated multi-line basic string");
                }
                const char ch = peek();
                if (ch == '"') {
                    std::size_t count = 0;
                    while (peek(count) == '"') {
                        ++count;
                    }
                    if (count >= 3) {
                        // Up to two quotes may precede the closing delimiter.
                        if (count > 5) {
                            return fail("too many quotes at the end of a multi-line basic string");
                        }
                        for (std::size_t i = 0; i + 3 < count; ++i) {
                            out += '"';
                        }
                        for (std::size_t i = 0; i < count; ++i) {
                            advance();
                        }
                        return true;
                    }
                    for (std::size_t i = 0; i < count; ++i) {
                        out += '"';
                        advance();
                    }
                    continue;
                }
                if (ch == '\\') {
                    advance();
                    // Line-ending backslash: the backslash must be the last
                    // non-whitespace character on its line; the following
                    // whitespace and newlines are trimmed.
                    if (peek() == ' ' || peek() == '\t' || peek() == '\n' || peek() == '\r') {
                        std::size_t lookahead = 0;
                        while (peek(lookahead) == ' ' || peek(lookahead) == '\t') {
                            ++lookahead;
                        }
                        if (peek(lookahead) != '\n' && peek(lookahead) != '\r') {
                            return fail("backslash must be followed by a newline");
                        }
                        while (peek() == ' ' || peek() == '\t' || peek() == '\n' ||
                               peek() == '\r') {
                            advance();
                        }
                        continue;
                    }
                    if (!parseEscape(out)) {
                        return false;
                    }
                    continue;
                }
                if (ch == '\r') {
                    if (peek(1) == '\n') {
                        out += '\n';
                        advance();
                        advance();
                        continue;
                    }
                    return fail("invalid carriage return in multi-line string");
                }
                if (ch == '\n') {
                    out += '\n';
                    advance();
                    continue;
                }
                if (ch != '\t' && isControlChar(ch)) {
                    return fail("control character is not allowed in a string");
                }
                out += ch;
                advance();
            }
        }

        bool parseMultilineLiteralString(std::string& out) {
            advance();
            advance();
            advance();
            out.clear();
            if (peek() == '\r' && peek(1) == '\n') {
                advance();
                advance();
            } else if (peek() == '\n') {
                advance();
            }
            for (;;) {
                if (atEnd()) {
                    return fail("unterminated multi-line literal string");
                }
                const char ch = peek();
                if (ch == '\'') {
                    std::size_t count = 0;
                    while (peek(count) == '\'') {
                        ++count;
                    }
                    if (count >= 3) {
                        if (count > 5) {
                            return fail(
                                "too many quotes at the end of a multi-line literal string");
                        }
                        for (std::size_t i = 0; i + 3 < count; ++i) {
                            out += '\'';
                        }
                        for (std::size_t i = 0; i < count; ++i) {
                            advance();
                        }
                        return true;
                    }
                    for (std::size_t i = 0; i < count; ++i) {
                        out += '\'';
                        advance();
                    }
                    continue;
                }
                if (ch == '\r') {
                    if (peek(1) == '\n') {
                        out += '\n';
                        advance();
                        advance();
                        continue;
                    }
                    return fail("invalid carriage return in multi-line literal string");
                }
                if (ch == '\n') {
                    out += '\n';
                    advance();
                    continue;
                }
                if (ch != '\t' && isControlChar(ch)) {
                    return fail("control character is not allowed in a string");
                }
                out += ch;
                advance();
            }
        }

        // ---------------------------------------------------------------
        // Numbers
        // ---------------------------------------------------------------
        static bool isDigitOfBase(char ch, int base) {
            if (ch >= '0' && ch <= '9') {
                return (ch - '0') < base;
            }
            if (base == 16) {
                return (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
            }
            return false;
        }

        static bool validateDigitRun(const std::string& digits, int base) {
            if (digits.empty()) {
                return false;
            }
            if (digits.front() == '_' || digits.back() == '_') {
                return false;
            }
            bool previousUnderscore = false;
            for (char ch : digits) {
                if (ch == '_') {
                    if (previousUnderscore) {
                        return false;
                    }
                    previousUnderscore = true;
                    continue;
                }
                if (!isDigitOfBase(ch, base)) {
                    return false;
                }
                previousUnderscore = false;
            }
            return true;
        }

        static std::string stripUnderscores(const std::string& text) {
            std::string result;
            result.reserve(text.size());
            for (char ch : text) {
                if (ch != '_') {
                    result += ch;
                }
            }
            return result;
        }

        static bool validateFloatBody(const std::string& body) {
            // `body` is the token without its leading sign.
            std::size_t exponentPos = std::string::npos;
            for (std::size_t i = 0; i < body.size(); ++i) {
                if (body[i] == 'e' || body[i] == 'E') {
                    if (exponentPos != std::string::npos) {
                        return false;
                    }
                    exponentPos = i;
                }
            }
            const std::string mantissa =
                exponentPos == std::string::npos ? body : body.substr(0, exponentPos);
            std::string intPart = mantissa;
            const std::size_t dot = mantissa.find('.');
            if (dot != std::string::npos) {
                intPart = mantissa.substr(0, dot);
                const std::string fracPart = mantissa.substr(dot + 1);
                if (fracPart.find('.') != std::string::npos) {
                    return false;
                }
                if (!validateDigitRun(fracPart, 10)) {
                    return false;
                }
            }
            if (!validateDigitRun(intPart, 10)) {
                return false;
            }
            if (intPart.size() > 1 && intPart[0] == '0') {
                return false;
            }
            if (exponentPos != std::string::npos) {
                const std::string exponent = body.substr(exponentPos + 1);
                std::size_t start = 0;
                if (!exponent.empty() && (exponent[0] == '+' || exponent[0] == '-')) {
                    start = 1;
                }
                if (!validateDigitRun(exponent.substr(start), 10)) {
                    return false;
                }
            }
            return true;
        }

        bool parseNumberValue(const std::string& token, Node& out) {
            if (token.empty()) {
                return fail("invalid number");
            }
            std::size_t start = 0;
            bool hasSign = false;
            if (token[0] == '+' || token[0] == '-') {
                hasSign = true;
                start = 1;
            }
            if (start >= token.size()) {
                return fail("invalid number '" + token + "'");
            }

            // Prefixed integers (no sign allowed).
            if (!hasSign && token.size() >= 2 && token[0] == '0' &&
                (token[1] == 'x' || token[1] == 'o' || token[1] == 'b')) {
                const char prefix = token[1];
                const int base = prefix == 'x' ? 16 : (prefix == 'o' ? 8 : 2);
                const std::string digits = token.substr(2);
                if (!validateDigitRun(digits, base)) {
                    return fail("invalid integer '" + token + "'");
                }
                const std::string cleaned = stripUnderscores(digits);
                errno = 0;
                char* end = nullptr;
                const unsigned long long value = std::strtoull(cleaned.c_str(), &end, base);
                if (errno == ERANGE || end == cleaned.c_str() || *end != '\0' ||
                    value > 9223372036854775807ULL) {
                    return fail("integer out of range: '" + token + "'");
                }
                out.kind = Node::Kind::Scalar;
                out.scalarType = ConfigNodeType::Int;
                out.text = std::to_string(static_cast<long long>(value));
                return true;
            }

            const std::string rest = token.substr(start);
            const bool isFloat = rest.find('.') != std::string::npos ||
                                 rest.find('e') != std::string::npos ||
                                 rest.find('E') != std::string::npos;
            if (isFloat) {
                if (!validateFloatBody(rest)) {
                    return fail("invalid float '" + token + "'");
                }
                const std::string cleaned = stripUnderscores(token);
                errno = 0;
                char* end = nullptr;
                const double value = std::strtod(cleaned.c_str(), &end);
                if (end == cleaned.c_str() || *end != '\0') {
                    return fail("invalid float '" + token + "'");
                }
                if (errno == ERANGE || !std::isfinite(value)) {
                    return fail("float out of range: '" + token + "'");
                }
                out.kind = Node::Kind::Scalar;
                out.scalarType = ConfigNodeType::Double;
                out.text = common::floatToText(value);
                return true;
            }

            if (!validateDigitRun(rest, 10)) {
                return fail("invalid integer '" + token + "'");
            }
            if (rest.size() > 1 && rest[0] == '0') {
                return fail("leading zeros are not allowed in '" + token + "'");
            }
            const std::string cleaned = stripUnderscores(token);
            errno = 0;
            char* end = nullptr;
            const long long value = std::strtoll(cleaned.c_str(), &end, 10);
            if (errno == ERANGE || end == cleaned.c_str() || *end != '\0') {
                return fail("integer out of range: '" + token + "'");
            }
            out.kind = Node::Kind::Scalar;
            out.scalarType = ConfigNodeType::Int;
            out.text = std::to_string(value);
            return true;
        }

        // ---------------------------------------------------------------
        // Values
        // ---------------------------------------------------------------
        static bool isValueDelimiter(char ch) {
            return ch == '\0' || ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' ||
                   ch == ',' || ch == ']' || ch == '}' || ch == '#';
        }

        std::string readToken() {
            std::string token;
            while (!atEnd() && !isValueDelimiter(peek())) {
                token += peek();
                advance();
            }
            return token;
        }

        static void attachString(Node& out, std::string&& text) {
            out = Node();
            out.kind = Node::Kind::Scalar;
            out.scalarType = ConfigNodeType::String;
            out.text = std::move(text);
        }

        bool parseValue(Node& out) {
            skipSpaces();
            if (atEnd()) {
                return fail("expected a value");
            }
            const char ch = peek();
            if (ch == '\n' || ch == '\r' || ch == '#') {
                return fail("expected a value");
            }
            if (ch == '"') {
                std::string text;
                if (peek(1) == '"' && peek(2) == '"') {
                    if (!parseMultilineBasicString(text)) {
                        return false;
                    }
                } else if (!parseBasicString(text)) {
                    return false;
                }
                attachString(out, std::move(text));
                return true;
            }
            if (ch == '\'') {
                std::string text;
                if (peek(1) == '\'' && peek(2) == '\'') {
                    if (!parseMultilineLiteralString(text)) {
                        return false;
                    }
                } else if (!parseLiteralString(text)) {
                    return false;
                }
                attachString(out, std::move(text));
                return true;
            }
            if (ch == '[') {
                return parseArrayValue(out);
            }
            if (ch == '{') {
                return parseInlineTableValue(out);
            }
            if (ch == 't' || ch == 'f') {
                const std::string token = readToken();
                if (token == "true" || token == "false") {
                    out.kind = Node::Kind::Scalar;
                    out.scalarType = ConfigNodeType::Bool;
                    out.text = token;
                    return true;
                }
                return fail("invalid value '" + token + "'");
            }
            if ((ch >= '0' && ch <= '9') || ch == '+' || ch == '-') {
                const std::string token = readToken();
                return parseNumberValue(token, out);
            }
            return fail(std::string("unexpected character '") + ch + "' in value");
        }

        bool parseArrayValue(Node& out) {
            advance(); // '['
            out = Node::makeArray(false);
            for (;;) {
                skipWhitespaceNewlinesAndComments();
                if (atEnd()) {
                    return fail("unterminated array");
                }
                if (peek() == ']') {
                    advance();
                    return true;
                }
                Node item;
                if (!parseValue(item)) {
                    return false;
                }
                out.items.push_back(std::move(item));
                skipWhitespaceNewlinesAndComments();
                if (atEnd()) {
                    return fail("unterminated array");
                }
                if (peek() == ',') {
                    advance();
                    continue;
                }
                if (peek() == ']') {
                    advance();
                    return true;
                }
                return fail("expected ',' or ']' in array");
            }
        }

        bool parseInlineTableValue(Node& out) {
            advance(); // '{'
            out = Node::makeTable();
            out.tableDefined = true;
            for (;;) {
                skipSpaces();
                if (atEnd()) {
                    return fail("unterminated inline table");
                }
                if (peek() == '\n' || peek() == '\r') {
                    return fail("newline is not allowed in an inline table");
                }
                if (peek() == '}') {
                    advance();
                    return true;
                }
                std::vector<std::string> segments;
                if (!parseKeyPath(segments)) {
                    return false;
                }
                skipSpaces();
                if (peek() != '=') {
                    return fail("expected '=' after key in inline table");
                }
                advance();
                skipSpaces();
                if (peek() == '\n' || peek() == '\r' || peek() == '\0') {
                    return fail("expected a value in inline table");
                }
                Node value;
                if (!parseValue(value)) {
                    return false;
                }
                if (!insertDotted(out, segments, std::move(value))) {
                    return false;
                }
                skipSpaces();
                if (atEnd()) {
                    return fail("unterminated inline table");
                }
                if (peek() == '\n' || peek() == '\r') {
                    return fail("newline is not allowed in an inline table");
                }
                if (peek() == ',') {
                    advance();
                    skipSpaces();
                    if (peek() == '}') {
                        return fail("trailing comma is not allowed in an inline table");
                    }
                    continue;
                }
                if (peek() == '}') {
                    advance();
                    return true;
                }
                return fail("expected ',' or '}' in inline table");
            }
        }

        // ---------------------------------------------------------------
        // Tables and key/value statements
        // ---------------------------------------------------------------
        bool parseKeyValue(Node& table) {
            std::vector<std::string> segments;
            if (!parseKeyPath(segments)) {
                return false;
            }
            skipSpaces();
            if (peek() != '=') {
                return fail("expected '=' after key");
            }
            advance();
            skipSpaces();
            if (atEnd() || peek() == '\n' || peek() == '\r' || peek() == '#') {
                return fail("expected a value");
            }
            Node value;
            if (!parseValue(value)) {
                return false;
            }
            return insertDotted(table, segments, std::move(value));
        }

        Node* resolveHeaderTable(Node& root, const std::vector<std::string>& segments,
                                 bool arrayTable) {
            Node* current = &root;
            for (std::size_t i = 0; i + 1 < segments.size(); ++i) {
                const std::string& segment = segments[i];
                std::map<std::string, std::size_t>::iterator found = current->index.find(segment);
                if (found == current->index.end()) {
                    // Super-tables are created implicitly, not explicitly defined.
                    Node child = Node::makeTable();
                    // Push first, then index (see setLeaf).
                    current->entries.push_back(std::make_pair(segment, std::move(child)));
                    const std::size_t position = current->entries.size() - 1;
                    current->index[segment] = position;
                    current = &current->entries[position].second;
                    continue;
                }
                Node& child = current->entries[found->second].second;
                if (child.kind == Node::Kind::Table) {
                    current = &child;
                } else if (child.kind == Node::Kind::Array && child.arrayOfTables) {
                    if (child.items.empty()) {
                        return failNode("array of tables '" + joinKeyPath(segments) +
                                        "' has no table element");
                    }
                    current = &child.items.back();
                } else {
                    return failNode("key '" + joinKeyPath(segments) +
                                    "' conflicts with a non-table value");
                }
            }

            const std::string& leaf = segments.back();
            const std::string joined = joinKeyPath(segments);
            std::map<std::string, std::size_t>::iterator found = current->index.find(leaf);
            if (found == current->index.end()) {
                if (arrayTable) {
                    Node array = Node::makeArray(true);
                    Node element = Node::makeTable();
                    element.tableDefined = true;
                    array.items.push_back(std::move(element));
                    // Push first, then index (see setLeaf).
                    current->entries.push_back(std::make_pair(leaf, std::move(array)));
                    const std::size_t position = current->entries.size() - 1;
                    current->index[leaf] = position;
                    Node& created = current->entries[position].second;
                    return &created.items.back();
                }
                Node table = Node::makeTable();
                table.tableDefined = true;
                // Push first, then index (see setLeaf).
                current->entries.push_back(std::make_pair(leaf, std::move(table)));
                const std::size_t position = current->entries.size() - 1;
                current->index[leaf] = position;
                return &current->entries[position].second;
            }

            Node& existing = current->entries[found->second].second;
            if (arrayTable) {
                if (existing.kind == Node::Kind::Array && existing.arrayOfTables) {
                    Node element = Node::makeTable();
                    element.tableDefined = true;
                    existing.items.push_back(std::move(element));
                    return &existing.items.back();
                }
                if (existing.kind == Node::Kind::Table) {
                    return failNode("key '" + joined + "' is a table, not an array of tables");
                }
                return failNode("key '" + joined +
                                "' is already defined and is not an array of tables");
            }
            if (existing.kind == Node::Kind::Table) {
                if (existing.tableDefined) {
                    return failNode("duplicate table '[" + joined + "]'");
                }
                if (existing.tableDotted) {
                    return failNode("table '" + joined + "' is already defined by a dotted key");
                }
                existing.tableDefined = true;
                return &existing;
            }
            if (existing.kind == Node::Kind::Array) {
                if (existing.arrayOfTables) {
                    return failNode("key '" + joined + "' is an array of tables, not a table");
                }
                return failNode("key '" + joined + "' is an array, not a table");
            }
            return failNode("key '" + joined + "' is a value, not a table");
        }

        bool parseTableHeader(Node& root, Node*& current) {
            bool isArrayTable = false;
            advance(); // '['
            if (peek() == '[') {
                isArrayTable = true;
                advance();
            }
            std::vector<std::string> segments;
            if (!parseKeyPath(segments)) {
                return false;
            }
            skipSpaces();
            if (isArrayTable) {
                if (peek() != ']' || peek(1) != ']') {
                    return fail("expected ']]' to close array table header");
                }
                advance();
                advance();
            } else {
                if (peek() != ']') {
                    return fail("expected ']' to close table header");
                }
                advance();
            }
            Node* table = resolveHeaderTable(root, segments, isArrayTable);
            if (table == nullptr) {
                return false;
            }
            current = table;
            return true;
        }

        const std::string& m_source;
        std::size_t m_pos;
        std::size_t m_line;
        std::string m_error;
    };

public:
    TomlConfig() { m_root = Node::makeTable(); }

    ConfigStatus parseFile(const std::string& path) override {
#if !defined(_WIN32)
        struct stat info;
        if (::stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) {
            return ConfigStatus{ConfigStatus::Code::FileNotFound,
                                "is a directory: '" + path + "'"};
        }
#endif
        std::FILE* file = detail::openReadFile(path);
        if (file == nullptr) {
            return ConfigStatus{ConfigStatus::Code::FileNotFound, "cannot open '" + path + "'"};
        }
        std::string text;
        char buffer[8192];
        std::string error;
        for (;;) {
            const std::size_t count = std::fread(buffer, 1, sizeof(buffer), file);
            if (count > 0) {
                text.append(buffer, count);
            }
            if (count < sizeof(buffer)) {
                if (std::ferror(file) != 0) {
                    error = "cannot read '" + path + "'";
                }
                break;
            }
        }
        if (std::fclose(file) != 0 && error.empty()) {
            error = "cannot read '" + path + "'";
        }
        if (!error.empty()) {
            return ConfigStatus{ConfigStatus::Code::ParseError, std::move(error)};
        }
        return parseString(text);
    }

    ConfigStatus parseString(const std::string& text) override {
        std::string content = text;
        // Drop a UTF-8 BOM so the first key is not prefixed with it.
        if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
            static_cast<unsigned char>(content[1]) == 0xBB &&
            static_cast<unsigned char>(content[2]) == 0xBF) {
            content.erase(0, 3);
        }

        Node root = Node::makeTable();
        Parser parser(content);
        std::string error;
        if (!parser.parse(root, error)) {
            // Drop the previous document so a failed parse cannot leave stale values behind.
            m_root = Node::makeTable();
            return ConfigStatus{ConfigStatus::Code::ParseError, error};
        }
        m_root = std::move(root);
        return ConfigStatus{};
    }

    bool has(const std::string& key) const override {
        const std::vector<std::string> segments = detail::splitKeyPath(key);
        if (segments.empty()) {
            return false;
        }
        return navigate(segments) != nullptr;
    }

    ConfigStatus getString(const std::string& key, std::string& out) const override {
        const std::vector<std::string> segments = detail::splitKeyPath(key);
        const Node* node = segments.empty() ? nullptr : navigate(segments);
        if (node == nullptr) {
            return ConfigStatus{ConfigStatus::Code::KeyNotFound, "key not found: '" + key + "'"};
        }
        if (node->kind != Node::Kind::Scalar) {
            return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                "key is not a scalar: '" + key + "'"};
        }
        out = node->text;
        return ConfigStatus{};
    }

    ConfigStatus getArray(const std::string& key, std::vector<std::string>& out) const override {
        const std::vector<std::string> segments = detail::splitKeyPath(key);
        const Node* node = segments.empty() ? nullptr : navigate(segments);
        if (node == nullptr) {
            return ConfigStatus{ConfigStatus::Code::KeyNotFound, "key not found: '" + key + "'"};
        }
        if (node->kind != Node::Kind::Array) {
            return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                "key is not an array: '" + key + "'"};
        }
        std::vector<std::string> values;
        values.reserve(node->items.size());
        for (const Node& item : node->items) {
            if (item.kind != Node::Kind::Scalar) {
                return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                    "array item is not a scalar: '" + key + "'"};
            }
            values.push_back(item.text);
        }
        out.swap(values);
        return ConfigStatus{};
    }

    ConfigStatus setScalar(const std::string& key, ConfigNodeType type,
                           const std::string& text) override {
        Node value;
        const ConfigStatus status = buildScalar(type, text, key, value);
        if (!status.isOk()) {
            return status;
        }
        return setLeaf(key, value);
    }

    ConfigStatus setArray(
        const std::string& key,
        const std::vector<std::pair<ConfigNodeType, std::string>>& items) override {
        Node array = Node::makeArray(false);
        for (const std::pair<ConfigNodeType, std::string>& item : items) {
            if (item.first == ConfigNodeType::Array) {
                return ConfigStatus{ConfigStatus::Code::Unsupported,
                                    "nested arrays are not supported: '" + key + "'"};
            }
            Node value;
            const ConfigStatus status = buildScalar(item.first, item.second, key, value);
            if (!status.isOk()) {
                return status;
            }
            array.items.push_back(std::move(value));
        }
        return setLeaf(key, array);
    }

    ConfigStatus save(const std::string& path) const override {
        std::string out;
        bool wroteAny = false;
        const std::vector<std::string> pathSegments;
        appendTableBody(out, m_root, pathSegments, wroteAny);
        const detail::WriteFileStatus written = detail::writeFileText(path, out);
        if (written == detail::WriteFileStatus::CannotOpen) {
            return ConfigStatus{ConfigStatus::Code::FileNotFound, "cannot write '" + path + "'"};
        }
        if (written != detail::WriteFileStatus::Ok) {
            return ConfigStatus{ConfigStatus::Code::WriteError, "cannot write '" + path + "'"};
        }
        return ConfigStatus{};
    }

private:
    const Node* navigate(const std::vector<std::string>& segments) const {
        const Node* current = &m_root;
        for (const std::string& segment : segments) {
            // A path may descend into an array of tables: every segment after
            // the array addresses the most recently declared element, matching
            // how `[products.details]` is stored while parsing.
            if (current->kind == Node::Kind::Array && current->arrayOfTables &&
                !current->items.empty()) {
                current = &current->items.back();
            }
            if (current->kind != Node::Kind::Table) {
                return nullptr;
            }
            const std::map<std::string, std::size_t>::const_iterator found =
                current->index.find(segment);
            if (found == current->index.end()) {
                return nullptr;
            }
            current = &current->entries[found->second].second;
        }
        return current;
    }

    // Walks/creates the tables along `segments` (all but the leaf) and reports
    // the table that receives the leaf key.
    ConfigStatus navigateMutable(const std::string& key, const std::vector<std::string>& segments,
                                 Node*& parent) {
        if (m_root.kind != Node::Kind::Table) {
            m_root = Node::makeTable();
        }
        Node* current = &m_root;
        for (std::size_t i = 0; i + 1 < segments.size(); ++i) {
            const std::string& segment = segments[i];
            std::map<std::string, std::size_t>::iterator found = current->index.find(segment);
            if (found == current->index.end()) {
                Node child = Node::makeTable();
                child.tableDefined = true;
                // Push first, then index: this path mutates the live document,
                // so an index entry pointing past entries would be UB later.
                current->entries.push_back(std::make_pair(segment, std::move(child)));
                const std::size_t position = current->entries.size() - 1;
                current->index[segment] = position;
                current = &current->entries[position].second;
            } else {
                Node& child = current->entries[found->second].second;
                if (child.kind != Node::Kind::Table) {
                    return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                        "key path conflicts with a non-table value: '" + key +
                                            "'"};
                }
                current = &child;
            }
        }
        parent = current;
        return ConfigStatus{};
    }

    ConfigStatus setLeaf(const std::string& key, const Node& value) {
        const std::vector<std::string> segments = detail::splitKeyPath(key);
        if (segments.empty()) {
            return ConfigStatus{ConfigStatus::Code::KeyNotFound, "cannot set key: '" + key + "'"};
        }
        Node* parent = nullptr;
        const ConfigStatus status = navigateMutable(key, segments, parent);
        if (!status.isOk()) {
            return status;
        }
        const std::string& leaf = segments.back();
        std::map<std::string, std::size_t>::iterator found = parent->index.find(leaf);
        if (found != parent->index.end()) {
            Node& existing = parent->entries[found->second].second;
            if (existing.kind == Node::Kind::Table) {
                return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                    "key is a table: '" + key + "'"};
            }
            existing = value;
            return ConfigStatus{};
        }
        // Push first, then index: if push_back throws, the index never points
        // past the end of entries.
        parent->entries.push_back(std::make_pair(leaf, value));
        parent->index[leaf] = parent->entries.size() - 1;
        return ConfigStatus{};
    }

    // Validates and normalizes a scalar supplied through setScalar/setArray so
    // only values that survive a write/parse round-trip are stored.
    static ConfigStatus buildScalar(ConfigNodeType type, const std::string& text,
                                    const std::string& key, Node& out) {
        out = Node();
        out.kind = Node::Kind::Scalar;
        switch (type) {
            case ConfigNodeType::String:
                out.scalarType = ConfigNodeType::String;
                out.text = text;
                return ConfigStatus{};
            case ConfigNodeType::Bool: {
                bool value = false;
                std::string error;
                if (!common::parseBool(text, value, error)) {
                    return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                        "invalid boolean for '" + key + "': " + error};
                }
                out.scalarType = ConfigNodeType::Bool;
                out.text = value ? "true" : "false";
                return ConfigStatus{};
            }
            case ConfigNodeType::Int: {
                long long value = 0;
                std::string error;
                if (!common::IntegerParser<long long>::parse(text, value, error)) {
                    return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                        "invalid integer for '" + key + "': " + error};
                }
                out.scalarType = ConfigNodeType::Int;
                out.text = std::to_string(value);
                return ConfigStatus{};
            }
            case ConfigNodeType::UInt: {
                unsigned long long value = 0;
                std::string error;
                if (!common::IntegerParser<unsigned long long>::parse(text, value, error)) {
                    return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                        "invalid unsigned integer for '" + key + "': " + error};
                }
                // TOML 1.0 integers are signed 64-bit; anything larger would be
                // written out and then rejected on the next parse.
                if (value > static_cast<unsigned long long>(
                                (std::numeric_limits<long long>::max)())) {
                    return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                        "unsigned integer out of TOML range for '" + key +
                                            "': '" + text + "'"};
                }
                out.scalarType = ConfigNodeType::UInt;
                out.text = std::to_string(value);
                return ConfigStatus{};
            }
            case ConfigNodeType::Double: {
                double value = 0.0;
                std::string error;
                if (!common::parseFloat(text, value, error)) {
                    return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                                        "invalid number for '" + key + "': " + error};
                }
                out.scalarType = ConfigNodeType::Double;
                out.text = common::floatToText(value);
                return ConfigStatus{};
            }
            case ConfigNodeType::Array:
                return ConfigStatus{ConfigStatus::Code::Unsupported,
                                    "use setArray for array values: '" + key + "'"};
        }
        return ConfigStatus{ConfigStatus::Code::TypeMismatch,
                            "unsupported value type for '" + key + "'"};
    }

    // ---------------------------------------------------------------
    // Serialization
    // ---------------------------------------------------------------
    static bool isBareKey(const std::string& key) {
        if (key.empty()) {
            return false;
        }
        for (char ch : key) {
            if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                  (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
                return false;
            }
        }
        return true;
    }

    static void appendQuotedString(std::string& out, const std::string& text) {
        out += '"';
        for (char ch : text) {
            const unsigned char c = static_cast<unsigned char>(ch);
            switch (ch) {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\b':
                    out += "\\b";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\f':
                    out += "\\f";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                default:
                    if (c < 0x20 || c == 0x7F) {
                        const char* hex = "0123456789ABCDEF";
                        out += "\\u00";
                        out += hex[(c >> 4) & 0x0F];
                        out += hex[c & 0x0F];
                    } else {
                        out += ch;
                    }
                    break;
            }
        }
        out += '"';
    }

    static void appendKey(std::string& out, const std::string& key) {
        if (isBareKey(key)) {
            out += key;
        } else {
            appendQuotedString(out, key);
        }
    }

    static void appendScalar(std::string& out, const Node& node) {
        switch (node.scalarType) {
            case ConfigNodeType::String:
                appendQuotedString(out, node.text);
                break;
            case ConfigNodeType::Bool:
                out += (node.text == "true" ? "true" : "false");
                break;
            case ConfigNodeType::Int:
            case ConfigNodeType::UInt:
                out += node.text;
                break;
            case ConfigNodeType::Double: {
                std::string text = node.text;
                if (text.find('.') == std::string::npos &&
                    text.find('e') == std::string::npos &&
                    text.find('E') == std::string::npos) {
                    text += ".0";
                }
                out += text;
                break;
            }
            case ConfigNodeType::Array:
                out += "[]";
                break;
        }
    }

    static void appendValue(std::string& out, const Node& node) {
        if (node.kind == Node::Kind::Scalar) {
            appendScalar(out, node);
            return;
        }
        if (node.kind == Node::Kind::Array) {
            out += '[';
            for (std::size_t i = 0; i < node.items.size(); ++i) {
                if (i != 0) {
                    out += ", ";
                }
                appendValue(out, node.items[i]);
            }
            out += ']';
            return;
        }
        // Tables nested inside a value (e.g. parsed from an inline table or an
        // array of inline tables) are written as inline tables.
        out += '{';
        bool first = true;
        for (const std::pair<std::string, Node>& entry : node.entries) {
            if (!first) {
                out += ", ";
            }
            first = false;
            appendKey(out, entry.first);
            out += " = ";
            appendValue(out, entry.second);
        }
        out += '}';
    }

    static void appendSectionHeader(std::string& out, const std::vector<std::string>& path,
                                    bool arrayTable) {
        out += (arrayTable ? "[[" : "[");
        for (std::size_t i = 0; i < path.size(); ++i) {
            if (i != 0) {
                out += '.';
            }
            appendKey(out, path[i]);
        }
        out += (arrayTable ? "]]" : "]");
        out += '\n';
    }

    static void appendTableBody(std::string& out, const Node& table,
                                const std::vector<std::string>& path, bool& wroteAny) {
        if (table.kind != Node::Kind::Table) {
            return;
        }
        // Pass 1: scalar and non-table-array keys of this table.
        for (const std::pair<std::string, Node>& entry : table.entries) {
            const Node& value = entry.second;
            if (value.kind == Node::Kind::Table) {
                continue;
            }
            if (value.kind == Node::Kind::Array && value.arrayOfTables) {
                continue;
            }
            appendKey(out, entry.first);
            out += " = ";
            appendValue(out, value);
            out += '\n';
            wroteAny = true;
        }
        // Pass 2: child tables and arrays of tables in insertion order.
        for (const std::pair<std::string, Node>& entry : table.entries) {
            const Node& value = entry.second;
            const bool isTable = value.kind == Node::Kind::Table;
            const bool isArrayTable = value.kind == Node::Kind::Array && value.arrayOfTables;
            if (!isTable && !isArrayTable) {
                continue;
            }
            std::vector<std::string> childPath = path;
            childPath.push_back(entry.first);
            if (isTable) {
                if (wroteAny) {
                    out += '\n';
                }
                appendSectionHeader(out, childPath, false);
                wroteAny = true;
                appendTableBody(out, value, childPath, wroteAny);
            } else {
                for (const Node& item : value.items) {
                    if (item.kind != Node::Kind::Table) {
                        continue;
                    }
                    if (wroteAny) {
                        out += '\n';
                    }
                    appendSectionHeader(out, childPath, true);
                    wroteAny = true;
                    appendTableBody(out, item, childPath, wroteAny);
                }
            }
        }
    }

    Node m_root;
};

} // namespace config
} // namespace bbcore
