#pragma once

// Time.hpp — monotonic clock helpers, Stopwatch, Unix timestamps, and
// ISO-8601 UTC formatting built on std::chrono.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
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
// Returns an empty string when the time point is outside the range the C
// library can convert.
inline std::string formatIso8601(const SystemClock::time_point& timePoint) {
    std::int64_t totalMillis = unixMillis(timePoint);
    std::int64_t seconds = totalMillis / 1000;
    std::int64_t millis = totalMillis % 1000;
    if (millis < 0) {
        millis += 1000;
        --seconds;
    }
    const std::time_t raw = static_cast<std::time_t>(seconds);
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &raw) != 0) {
        return std::string();
    }
#else
    if (gmtime_r(&raw, &utc) == nullptr) {
        return std::string();
    }
#endif
    // 64 bytes: GCC's -Wformat-truncation assumes an int year can take up to
    // 11 characters, so the 32-byte worst case needs headroom.
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02d.%03lldZ",
                  utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min,
                  utc.tm_sec, static_cast<long long>(millis));
    return std::string(buffer);
}

inline std::string formatNowIso8601() { return formatIso8601(SystemClock::now()); }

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
