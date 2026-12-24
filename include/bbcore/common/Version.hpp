#pragma once

// Version.hpp — semantic version 2.0.0 value type: parsing, formatting, and
// precedence comparison. Build metadata is preserved for round-tripping but
// ignored when comparing, as the specification requires.

#include "bbcore/common/StringUtils.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bbcore {
namespace common {

namespace detail {

inline bool versionIsAllDigits(const std::string& text) {
    if (text.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
    }
    return true;
}

// A numeric identifier is digits only and has no leading zero unless it is
// exactly "0".
inline bool versionIsNumericIdentifier(const std::string& text) {
    if (!versionIsAllDigits(text)) {
        return false;
    }
    return text.size() == 1 || text[0] != '0';
}

// Validates a dot-separated identifier list (prerelease or build metadata):
// every identifier is non-empty and uses only [0-9A-Za-z-]. Prerelease numeric
// identifiers additionally reject leading zeros; build identifiers may keep
// them.
inline bool versionIsIdentifierList(const std::string& text, bool rejectNumericLeadingZero) {
    if (text.empty()) {
        return false;
    }
    const std::vector<std::string> parts = split(text, '.');
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const std::string& part = parts[i];
        if (part.empty()) {
            return false;
        }
        for (std::size_t j = 0; j < part.size(); ++j) {
            const char ch = part[j];
            const bool allowed = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') ||
                                 (ch >= 'A' && ch <= 'Z') || ch == '-';
            if (!allowed) {
                return false;
            }
        }
        if (rejectNumericLeadingZero && versionIsAllDigits(part) && part.size() > 1 &&
            part[0] == '0') {
            return false;
        }
    }
    return true;
}

// Compares two prerelease identifiers: numeric identifiers compare by value and
// rank below alphanumeric ones, which compare by ASCII order.
inline int versionCompareIdentifier(const std::string& lhs, const std::string& rhs) {
    const bool lhsNumeric = versionIsAllDigits(lhs);
    const bool rhsNumeric = versionIsAllDigits(rhs);
    if (lhsNumeric && rhsNumeric) {
        // Valid numeric identifiers have no leading zeros, so a longer string is
        // a larger number; equal lengths fall through to the lexicographic
        // comparison below. This avoids overflowing an integer type on huge
        // identifiers.
        if (lhs.size() != rhs.size()) {
            return lhs.size() < rhs.size() ? -1 : 1;
        }
    } else if (lhsNumeric) {
        return -1;
    } else if (rhsNumeric) {
        return 1;
    }
    const int result = lhs.compare(rhs);
    return result < 0 ? -1 : (result > 0 ? 1 : 0);
}

}  // namespace detail

// A semantic version: MAJOR.MINOR.PATCH[-prerelease][+build].
class Version {
public:
    Version(std::uint64_t majorValue = 0, std::uint64_t minorValue = 0,
            std::uint64_t patchValue = 0)
        : m_major(majorValue), m_minor(minorValue), m_patch(patchValue) {}

    // Parses `text` into `out`. Returns false and fills `error` on failure, so
    // this header stays free of any dependency on stdx/Result (the same
    // convention as IntegerParser and parseBool/parseFloat).
    static bool parse(const std::string& text, Version& out, std::string& error) {
        if (text.empty()) {
            error = "Version::parse: empty input";
            return false;
        }

        std::string core = text;
        std::string build;
        const std::size_t plus = core.find('+');
        if (plus != std::string::npos) {
            build = core.substr(plus + 1);
            core = core.substr(0, plus);
            if (!detail::versionIsIdentifierList(build, false)) {
                error = "Version::parse: invalid build metadata";
                return false;
            }
        }

        std::vector<std::string> prerelease;
        const std::size_t dash = core.find('-');
        if (dash != std::string::npos) {
            const std::string pre = core.substr(dash + 1);
            core = core.substr(0, dash);
            if (!detail::versionIsIdentifierList(pre, true)) {
                error = "Version::parse: invalid prerelease";
                return false;
            }
            prerelease = split(pre, '.');
        }

        const std::vector<std::string> numbers = split(core, '.');
        if (numbers.size() != 3) {
            error = "Version::parse: expected MAJOR.MINOR.PATCH";
            return false;
        }
        std::uint64_t values[3] = {0, 0, 0};
        for (std::size_t i = 0; i < 3; ++i) {
            if (!detail::versionIsNumericIdentifier(numbers[i])) {
                error = "Version::parse: invalid numeric segment";
                return false;
            }
            std::string parseError;
            if (!IntegerParser<std::uint64_t>::parse(numbers[i], values[i], parseError)) {
                error = "Version::parse: " + parseError;
                return false;
            }
        }

        out = Version(values[0], values[1], values[2]);
        out.m_prerelease = prerelease;
        out.m_build = build;
        return true;
    }

    std::uint64_t major() const noexcept { return m_major; }
    std::uint64_t minor() const noexcept { return m_minor; }
    std::uint64_t patch() const noexcept { return m_patch; }

    std::string toString() const {
        std::string out = std::to_string(m_major) + "." + std::to_string(m_minor) + "." +
                          std::to_string(m_patch);
        if (!m_prerelease.empty()) {
            out += "-";
            out += join(m_prerelease, ".");
        }
        if (!m_build.empty()) {
            out += "+";
            out += m_build;
        }
        return out;
    }

    // Semver precedence: numeric segments compare by value; a version with a
    // prerelease ranks below the same version without one; prerelease
    // identifiers compare pairwise. Build metadata is ignored.
    int compare(const Version& other) const {
        if (m_major != other.m_major) {
            return m_major < other.m_major ? -1 : 1;
        }
        if (m_minor != other.m_minor) {
            return m_minor < other.m_minor ? -1 : 1;
        }
        if (m_patch != other.m_patch) {
            return m_patch < other.m_patch ? -1 : 1;
        }
        const bool lhsPrerelease = !m_prerelease.empty();
        const bool rhsPrerelease = !other.m_prerelease.empty();
        if (!lhsPrerelease && !rhsPrerelease) {
            return 0;
        }
        if (!lhsPrerelease) {
            return 1;
        }
        if (!rhsPrerelease) {
            return -1;
        }
        const std::size_t common = m_prerelease.size() < other.m_prerelease.size()
                                       ? m_prerelease.size()
                                       : other.m_prerelease.size();
        for (std::size_t i = 0; i < common; ++i) {
            const int result =
                detail::versionCompareIdentifier(m_prerelease[i], other.m_prerelease[i]);
            if (result != 0) {
                return result;
            }
        }
        if (m_prerelease.size() == other.m_prerelease.size()) {
            return 0;
        }
        return m_prerelease.size() < other.m_prerelease.size() ? -1 : 1;
    }

    bool operator==(const Version& other) const { return compare(other) == 0; }
    bool operator!=(const Version& other) const { return compare(other) != 0; }
    bool operator<(const Version& other) const { return compare(other) < 0; }
    bool operator<=(const Version& other) const { return compare(other) <= 0; }
    bool operator>(const Version& other) const { return compare(other) > 0; }
    bool operator>=(const Version& other) const { return compare(other) >= 0; }

private:
    std::uint64_t m_major;
    std::uint64_t m_minor;
    std::uint64_t m_patch;
    std::vector<std::string> m_prerelease;
    std::string m_build;
};

}  // namespace common
}  // namespace bbcore
