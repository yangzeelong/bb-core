#pragma once

// Time.hpp — monotonic clock helpers, Stopwatch, Unix timestamps, and
// ISO-8601 UTC formatting built on std::chrono.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

namespace bbcore {
namespace common {

using SteadyClock = std::chrono::steady_clock;
using SystemClock = std::chrono::system_clock;

inline SteadyClock::time_point steadyNow() noexcept { return SteadyClock::now(); }
inline SystemClock::time_point systemNow() noexcept { return SystemClock::now(); }

// Milliseconds / seconds since the Unix epoch on the system clock.
inline std::int64_t unixMillis(const SystemClock::time_point& timePoint) noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(timePoint.time_since_epoch())
        .count();
}

inline std::int64_t unixMillis() noexcept { return unixMillis(SystemClock::now()); }

inline std::int64_t unixSeconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(SystemClock::now().time_since_epoch())
        .count();
}

// Monotonic nanoseconds since an unspecified epoch; only differences are
// meaningful.
inline std::int64_t monotonicNanos() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(SteadyClock::now().time_since_epoch())
        .count();
}

inline std::int64_t monotonicMillis() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(SteadyClock::now().time_since_epoch())
        .count();
}

// Measures elapsed steady-clock time; reset() restarts the measurement.
class Stopwatch {
public:
    Stopwatch() noexcept : m_start(SteadyClock::now()) {}

    void reset() noexcept { m_start = SteadyClock::now(); }

    std::chrono::nanoseconds elapsed() const noexcept {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(SteadyClock::now() - m_start);
    }

    double elapsedMillis() const noexcept {
        return static_cast<double>(elapsed().count()) / 1000000.0;
    }

    double elapsedSeconds() const noexcept {
        return static_cast<double>(elapsed().count()) / 1000000000.0;
    }

private:
    SteadyClock::time_point m_start;
};

// Formats a system-clock time point as "YYYY-MM-DDTHH:MM:SS.mmmZ" in UTC.
// The conversion is pure integer arithmetic (Howard Hinnant's civil-from-days),
// so it does not depend on the C library's timezone handling. (MSVC's gmtime_s
// rejects some pre-1970 values with EINVAL, which is why the CRT is not used
// here.) Returns an empty string when the year falls outside 0000-9999, the
// only range parseIso8601 accepts; within the intersection of 0000-9999 and
// SystemClock::duration's representable range, the two are exact inverses (to
// millisecond precision).
inline std::string formatIso8601(const SystemClock::time_point& timePoint) {
    std::int64_t totalMillis = unixMillis(timePoint);
    std::int64_t seconds = totalMillis / 1000;
    std::int64_t millis = totalMillis % 1000;
    if (millis < 0) {
        millis += 1000;
        --seconds;
    }
    std::int64_t days = seconds / 86400;
    std::int64_t secondsOfDay = seconds % 86400;
    if (secondsOfDay < 0) {
        secondsOfDay += 86400;
        --days;
    }

    // civil_from_days: proleptic Gregorian date for a day count since
    // 1970-01-01 (Howard Hinnant, "chrono-Compatible Low-Level Date
    // Algorithms").
    const std::int64_t shifted = days + 719468;
    const std::int64_t era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
    const unsigned dayOfEra = static_cast<unsigned>(shifted - era * 146097);
    const unsigned yearOfEra =
        (dayOfEra - dayOfEra / 1460u + dayOfEra / 36524u - dayOfEra / 146096u) / 365u;
    const std::int64_t yearBase = static_cast<std::int64_t>(yearOfEra) + era * 400;
    const unsigned dayOfYear =
        dayOfEra - (365u * yearOfEra + yearOfEra / 4u - yearOfEra / 100u);
    const unsigned monthPrime = (5u * dayOfYear + 2u) / 153u;
    const unsigned day = dayOfYear - (153u * monthPrime + 2u) / 5u + 1u;
    const unsigned month = monthPrime < 10u ? monthPrime + 3u : monthPrime - 9u;
    const std::int64_t year = yearBase + (month <= 2u ? 1 : 0);

    const int hour = static_cast<int>(secondsOfDay / 3600);
    const int minute = static_cast<int>((secondsOfDay % 3600) / 60);
    const int second = static_cast<int>(secondsOfDay % 60);

    // parseIso8601 only accepts a four-digit year, so anything outside
    // 0000-9999 has no round-trippable text form.
    if (year < 0 || year > 9999) {
        return std::string();
    }

    // 64 bytes: the realistic worst case is 24 characters; the extra room
    // keeps GCC's -Wformat-truncation happy about a 20-character long long.
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%04lld-%02u-%02uT%02d:%02d:%02d.%03lldZ",
                  static_cast<long long>(year), month, day, hour, minute, second,
                  static_cast<long long>(millis));
    return std::string(buffer);
}

inline std::string formatNowIso8601() { return formatIso8601(SystemClock::now()); }

// Parses the inverse of formatIso8601: "YYYY-MM-DDTHH:MM:SS.mmmZ" in UTC.
// The `Z` suffix is mandatory and the fraction is exactly three digits, so
// timezone offsets ("+08:00"), leap seconds (SS == 60) and variable-length
// fractions are rejected instead of being silently reinterpreted. The date is
// converted with Howard Hinnant's days-from-civil algorithm, which keeps the
// result independent of the C library's timezone handling (no timegm /
// _mkgmtime). Valid timestamps are bounded by both the four-digit year range
// 0000-9999 and the representable range of SystemClock::duration (for example,
// 1677-09-21 to 2262-04-11 on platforms with 64-bit nanosecond system_clock).
// Returns false, fills `error`, and leaves `out` untouched on failure, so this
// header stays free of any dependency on stdx/Result (the same convention as
// IntegerParser).
inline bool parseIso8601(const std::string& text, SystemClock::time_point& out,
                         std::string& error) {
    const auto fail = [&text, &error](const std::string& reason) {
        error = "parseIso8601: " + reason + " in '" + text + "'";
        return false;
    };
    const auto digits = [&text](std::size_t offset, std::size_t count, int& value) {
        int parsed = 0;
        for (std::size_t index = 0; index < count; ++index) {
            const char ch = text[offset + index];
            if (ch < '0' || ch > '9') {
                return false;
            }
            parsed = parsed * 10 + (ch - '0');
        }
        value = parsed;
        return true;
    };

    // 24 characters: "YYYY-MM-DDTHH:MM:SS.mmmZ". Anything else (a timezone
    // offset, a missing `Z`, a variable-length fraction, trailing garbage) is
    // rejected by this single check.
    if (text.size() != 24) {
        return fail("expected 'YYYY-MM-DDTHH:MM:SS.mmmZ'");
    }
    if (text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' ||
        text[16] != ':' || text[19] != '.' || text[23] != 'Z') {
        return fail("expected 'YYYY-MM-DDTHH:MM:SS.mmmZ'");
    }

    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int millis = 0;
    if (!digits(0, 4, year) || !digits(5, 2, month) || !digits(8, 2, day) ||
        !digits(11, 2, hour) || !digits(14, 2, minute) || !digits(17, 2, second) ||
        !digits(20, 3, millis)) {
        return fail("expected 'YYYY-MM-DDTHH:MM:SS.mmmZ'");
    }

    // The fixed four-digit year field bounds the accepted range to 0000-9999.
    const auto isLeapYear = [](int value) {
        return (value % 4 == 0 && value % 100 != 0) || value % 400 == 0;
    };
    const auto daysInMonth = [&isLeapYear](int value, int monthIndex) {
        static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (monthIndex == 2 && isLeapYear(value)) {
            return 29;
        }
        return kDays[monthIndex - 1];
    };

    if (month < 1 || month > 12) {
        return fail("month out of range");
    }
    if (day < 1 || day > daysInMonth(year, month)) {
        return fail("day out of range");
    }
    if (hour > 23) {
        return fail("hour out of range");
    }
    if (minute > 59) {
        return fail("minute out of range");
    }
    if (second > 59) {
        return fail("second out of range (leap seconds are not supported)");
    }

    // days_from_civil: days since 1970-01-01 for a proleptic Gregorian date,
    // using pure integer arithmetic (Howard Hinnant, "chrono-Compatible
    // Low-Level Date Algorithms").
    const int adjustedYear = year - (month <= 2 ? 1 : 0);
    const int era = (adjustedYear >= 0 ? adjustedYear : adjustedYear - 399) / 400;
    const unsigned yearOfEra = static_cast<unsigned>(adjustedYear - era * 400);
    const unsigned dayOfYear =
        (153u * static_cast<unsigned>(month + (month > 2 ? -3 : 9)) + 2u) / 5u +
        static_cast<unsigned>(day) - 1u;
    const unsigned dayOfEra =
        yearOfEra * 365u + yearOfEra / 4u - yearOfEra / 100u + dayOfYear;
    const std::int64_t days =
        static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(dayOfEra) - 719468;

    const std::int64_t totalMillis =
        days * 86400000 + static_cast<std::int64_t>(hour) * 3600000 +
        static_cast<std::int64_t>(minute) * 60000 + static_cast<std::int64_t>(second) * 1000 +
        static_cast<std::int64_t>(millis);
    // duration_cast truncates toward zero, so converting SystemClock::duration's
    // extrema to milliseconds yields safe inclusive bounds: any totalMillis in
    // [minMillis, maxMillis] converts back to SystemClock::duration without
    // signed integer overflow.
    const std::int64_t minMillis =
        std::chrono::duration_cast<std::chrono::milliseconds>((SystemClock::duration::min)())
            .count();
    const std::int64_t maxMillis =
        std::chrono::duration_cast<std::chrono::milliseconds>((SystemClock::duration::max)())
            .count();
    if (totalMillis < minMillis || totalMillis > maxMillis) {
        return fail("timestamp out of SystemClock range");
    }
    out = SystemClock::time_point(
        std::chrono::duration_cast<SystemClock::duration>(std::chrono::milliseconds(totalMillis)));
    return true;
}

// Human-readable duration with an automatically chosen unit, e.g. "1.250 ms",
// "2.500 s", "3.000 us", "500 ns".
inline std::string formatDuration(std::chrono::nanoseconds duration) {
    const double nanos = static_cast<double>(duration.count());
    const double magnitude = nanos < 0 ? -nanos : nanos;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed;
    if (magnitude < 1000.0) {
        out << std::setprecision(0) << nanos << " ns";
    } else if (magnitude < 1000000.0) {
        out << std::setprecision(3) << nanos / 1000.0 << " us";
    } else if (magnitude < 1000000000.0) {
        out << std::setprecision(3) << nanos / 1000000.0 << " ms";
    } else {
        out << std::setprecision(3) << nanos / 1000000000.0 << " s";
    }
    return out.str();
}

}  // namespace common
}  // namespace bbcore
