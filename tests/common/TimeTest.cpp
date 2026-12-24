#include "bbcore/common/Time.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

using namespace bbcore::common;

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
