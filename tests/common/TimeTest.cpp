#include "bbcore/common/Time.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

using namespace bbcore::common;

namespace {

// parseIso8601 uses the module's bool + out + error convention; these helpers
// keep the assertions readable.
SystemClock::time_point ParseIso(const std::string& text) {
    SystemClock::time_point parsed;
    std::string error;
    EXPECT_TRUE(parseIso8601(text, parsed, error)) << text << ": " << error;
    return parsed;
}

bool ParseIsoFails(const std::string& text) {
    SystemClock::time_point parsed;
    std::string error;
    return !parseIso8601(text, parsed, error);
}

}  // namespace

TEST(TimeTest, UnixTimestamps) {
    const std::int64_t nowMs = unixMillis();
    const std::int64_t nowSeconds = unixSeconds();
    EXPECT_GT(nowMs, static_cast<std::int64_t>(1700000000000LL));
    EXPECT_GT(nowSeconds, static_cast<std::int64_t>(1700000000LL));
    EXPECT_NEAR(static_cast<double>(nowMs) / 1000.0, static_cast<double>(nowSeconds), 2.0);
}

TEST(TimeTest, MonotonicClockIsNonDecreasing) {
    const std::int64_t first = monotonicMillis();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const std::int64_t second = monotonicMillis();
    EXPECT_GE(second, first);
    EXPECT_GE(monotonicNanos(), static_cast<std::int64_t>(0));
}

TEST(TimeTest, StopwatchMeasuresElapsed) {
    Stopwatch watch;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const double elapsedMs = watch.elapsedMillis();
    EXPECT_GE(elapsedMs, 4.0);
    EXPECT_GT(watch.elapsedSeconds() * 1000.0, 0.0);
    EXPECT_GE(watch.elapsed().count(), static_cast<std::int64_t>(0));

    watch.reset();
    EXPECT_LT(watch.elapsedMillis(), elapsedMs);
}

TEST(TimeTest, FormatIso8601) {
    using std::chrono::milliseconds;
    const auto epoch = SystemClock::time_point();
    EXPECT_EQ(formatIso8601(epoch), "1970-01-01T00:00:00.000Z");

    const auto negative = epoch + milliseconds(-500);
    EXPECT_EQ(formatIso8601(negative), "1969-12-31T23:59:59.500Z");

    const auto known = SystemClock::time_point(milliseconds(1704164645678LL));
    EXPECT_EQ(formatIso8601(known), "2024-01-02T03:04:05.678Z");

    const std::string now = formatNowIso8601();
    EXPECT_EQ(now.size(), 24u);
    EXPECT_EQ(now.back(), 'Z');
}

TEST(TimeTest, FormatDuration) {
    EXPECT_EQ(formatDuration(std::chrono::nanoseconds(500)), "500 ns");
    EXPECT_EQ(formatDuration(std::chrono::nanoseconds(1500)), "1.500 us");
    EXPECT_EQ(formatDuration(std::chrono::nanoseconds(2500000)), "2.500 ms");
    EXPECT_EQ(formatDuration(std::chrono::nanoseconds(1500000000LL)), "1.500 s");
    EXPECT_EQ(formatDuration(std::chrono::nanoseconds(-2500000)), "-2.500 ms");
}

TEST(TimeTest, ParseIso8601RoundTripsFormat) {
    using std::chrono::milliseconds;
    const SystemClock::time_point epoch;
    const SystemClock::time_point negative = epoch + milliseconds(-500);
    const SystemClock::time_point previousDay = epoch + milliseconds(-86400000LL);
    const SystemClock::time_point known(milliseconds(1704164645678LL));

    const SystemClock::time_point points[] = {epoch, negative, previousDay, known};
    for (const SystemClock::time_point& point : points) {
        const std::string text = formatIso8601(point);
        const SystemClock::time_point parsed = ParseIso(text);
        EXPECT_EQ(unixMillis(point), unixMillis(parsed)) << text;
        EXPECT_EQ(text, formatIso8601(parsed));
    }
}

TEST(TimeTest, ParseIso8601KnownValues) {
    EXPECT_EQ(1704164645678LL, unixMillis(ParseIso("2024-01-02T03:04:05.678Z")));
    EXPECT_EQ(0, unixMillis(ParseIso("1970-01-01T00:00:00.000Z")));
    EXPECT_EQ(-500, unixMillis(ParseIso("1969-12-31T23:59:59.500Z")));

    // 1900-01-01T00:00:00.123Z, the NTP epoch plus 123 ms: exercises the
    // days-from-civil path for a large negative timestamp.
    EXPECT_EQ(-2208988799877LL, unixMillis(ParseIso("1900-01-01T00:00:00.123Z")));

    const SystemClock::time_point leapDay = ParseIso("2024-02-29T12:00:00.000Z");
    EXPECT_EQ(std::string("2024-02-29T12:00:00.000Z"), formatIso8601(leapDay));
}

TEST(TimeTest, ParseIso8601RejectsInvalidInput) {
    const char* const invalid[] = {
        "",                              // empty
        "2024-01-02T03:04:05.678",       // missing Z
        "2024-01-02T03:04:05.678+08:00", // timezone offset
        "2024-01-02T03:04:05.678z",      // lowercase z
        "2024-01-02 03:04:05.678Z",      // missing T
        "2024-01-02T03:04:60.678Z",      // leap second
        "2024-02-30T00:00:00.000Z",      // day out of range
        "2023-02-29T00:00:00.000Z",      // not a leap year
        "2024-13-01T00:00:00.000Z",      // month out of range
        "2024-01-02T24:00:00.000Z",      // hour out of range
        "2024-01-02T03:60:00.000Z",      // minute out of range
        "2024-01-02T03:04:05.67Z",       // variable-length fraction
        "2024-01-02T03:04:05.6789Z",     // variable-length fraction
        "2024-01-02T03:04:05.678ZZ",     // trailing garbage
        "2024-01-02T03:04:05.678Z ",     // trailing space
        "2024-1-02T03:04:05.678Z",       // unpadded month
        "abcd-01-02T03:04:05.678Z",      // non-digit year
    };
    for (const char* text : invalid) {
        EXPECT_TRUE(ParseIsoFails(text)) << text;
        const SystemClock::time_point sentinel(std::chrono::milliseconds(123456));
        SystemClock::time_point parsed = sentinel;
        std::string error;
        EXPECT_FALSE(parseIso8601(text, parsed, error)) << text;
        EXPECT_EQ(sentinel, parsed) << text;
        EXPECT_NE(std::string::npos, error.find("parseIso8601")) << text;
    }
}

TEST(TimeTest, ParseIso8601SystemClockRangeBounds) {
    // Dates well within every 64-bit SystemClock::duration (including 64-bit ns
    // clocks covering ~1677..2262) must round-trip on all platforms.
    const char* const portableDates[] = {
        "1700-01-01T00:00:00.000Z",
        "2200-12-31T23:59:59.999Z",
    };
    for (const char* text : portableDates) {
        const SystemClock::time_point parsed = ParseIso(text);
        EXPECT_EQ(std::string(text), formatIso8601(parsed)) << text;
    }

    // Extreme four-digit year boundaries: representable on e.g. MSVC (100 ns
    // ticks) and out of range on 64-bit nanosecond clocks. Verify the exact
    // platform-dependent contract without triggering signed overflow.
    const std::int64_t minMillis =
        std::chrono::duration_cast<std::chrono::milliseconds>((SystemClock::duration::min)())
            .count();
    const std::int64_t maxMillis =
        std::chrono::duration_cast<std::chrono::milliseconds>((SystemClock::duration::max)())
            .count();

    struct ExtremeCase {
        const char* text;
        std::int64_t expectedMillis;
    };
    const ExtremeCase extremes[] = {
        {"0000-01-01T00:00:00.000Z", -62167219200000LL},
        {"9999-12-31T23:59:59.999Z", 253402300799999LL},
    };
    for (const ExtremeCase& entry : extremes) {
        const SystemClock::time_point sentinel(std::chrono::milliseconds(987654));
        SystemClock::time_point parsed = sentinel;
        std::string error;
        const bool inRange =
            entry.expectedMillis >= minMillis && entry.expectedMillis <= maxMillis;
        if (inRange) {
            EXPECT_TRUE(parseIso8601(entry.text, parsed, error)) << entry.text << ": " << error;
            EXPECT_EQ(entry.expectedMillis, unixMillis(parsed)) << entry.text;
            EXPECT_EQ(std::string(entry.text), formatIso8601(parsed)) << entry.text;
        } else {
            EXPECT_FALSE(parseIso8601(entry.text, parsed, error)) << entry.text;
            EXPECT_EQ(sentinel, parsed) << entry.text;
            EXPECT_NE(std::string::npos, error.find("parseIso8601")) << entry.text;
        }
    }
}
