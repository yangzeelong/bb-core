#include "bbcore/common/Random.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using bbcore::common::Random;

TEST(RandomTest, SameSeedIsDeterministic) {
    Random first(12345);
    Random second(12345);
    for (int i = 0; i < 16; ++i) {
        EXPECT_EQ(first.nextU64(), second.nextU64());
        EXPECT_EQ(first.nextU32(), second.nextU32());
        EXPECT_DOUBLE_EQ(first.nextDouble(), second.nextDouble());
        EXPECT_EQ(first.nextInt(-100, 100), second.nextInt(-100, 100));
        EXPECT_EQ(first.nextBool(), second.nextBool());
    }
}

TEST(RandomTest, DifferentSeedsDiverge) {
    Random first(1);
    Random second(2);
    bool differs = false;
    for (int i = 0; i < 8; ++i) {
        if (first.nextU64() != second.nextU64()) {
            differs = true;
            break;
        }
    }
    EXPECT_TRUE(differs);
}

TEST(RandomTest, BoundsAreRespected) {
    Random random(7);
    EXPECT_EQ(random.nextBelow(0), 0u);
    EXPECT_EQ(random.nextBelow(1), 0u);

    int minSeen = 1000;
    int maxSeen = -1000;
    for (int i = 0; i < 5000; ++i) {
        const std::uint64_t below = random.nextBelow(10);
        EXPECT_LT(below, 10u);
        const double unit = random.nextDouble();
        EXPECT_GE(unit, 0.0);
        EXPECT_LT(unit, 1.0);
        const int bounded = static_cast<int>(random.nextInt(-5, 5));
        EXPECT_GE(bounded, -5);
        EXPECT_LE(bounded, 5);
        minSeen = std::min(minSeen, bounded);
        maxSeen = std::max(maxSeen, bounded);
    }
    EXPECT_EQ(minSeen, -5);
    EXPECT_EQ(maxSeen, 5);
}

TEST(RandomTest, NextIntHandlesWideSignedRanges) {
    const std::int64_t minValue = (std::numeric_limits<std::int64_t>::min)();
    const std::int64_t maxValue = (std::numeric_limits<std::int64_t>::max)();

    // The full int64 range is deterministic for a fixed seed and does not
    // collapse to the lower bound.
    Random first(4242);
    Random second(4242);
    bool sawDifferent = false;
    const std::int64_t firstValue = first.nextInt(minValue, maxValue);
    EXPECT_EQ(firstValue, second.nextInt(minValue, maxValue));
    for (int i = 0; i < 64; ++i) {
        const std::int64_t value = first.nextInt(minValue, maxValue);
        EXPECT_EQ(value, second.nextInt(minValue, maxValue));
        if (value != firstValue) {
            sawDifferent = true;
        }
    }
    EXPECT_TRUE(sawDifferent);

    // Wide ranges touching either end of the signed range stay in bounds.
    Random random(99);
    for (int i = 0; i < 5000; ++i) {
        const std::int64_t upperHalf = random.nextInt(-1, maxValue);
        EXPECT_GE(upperHalf, -1);
        EXPECT_LE(upperHalf, maxValue);

        const std::int64_t lowerHalf = random.nextInt(minValue, 0);
        EXPECT_GE(lowerHalf, minValue);
        EXPECT_LE(lowerHalf, 0);

        const std::int64_t single = random.nextInt(minValue, minValue);
        EXPECT_EQ(single, minValue);
    }
}

TEST(RandomTest, FillBytesAndBytes) {
    Random fillGenerator(99);
    Random stringGenerator(99);
    unsigned char buffer[13];
    std::memset(buffer, 0, sizeof(buffer));
    fillGenerator.fillBytes(buffer, sizeof(buffer));

    const std::string fromString = stringGenerator.bytes(13);
    ASSERT_EQ(fromString.size(), 13u);
    for (std::size_t i = 0; i < sizeof(buffer); ++i) {
        EXPECT_EQ(static_cast<unsigned char>(fromString[i]), buffer[i]);
    }
    bool anyNonZero = false;
    for (unsigned char byte : buffer) {
        if (byte != 0) {
            anyNonZero = true;
            break;
        }
    }
    EXPECT_TRUE(anyNonZero);
    EXPECT_TRUE(fillGenerator.bytes(0).empty());
}

TEST(RandomTest, ShuffleIsPermutationAndDeterministic) {
    std::vector<int> items;
    for (int i = 0; i < 20; ++i) {
        items.push_back(i);
    }
    Random random(2024);
    random.shuffle(items);
    std::vector<int> sorted = items;
    std::sort(sorted.begin(), sorted.end());
    for (int i = 0; i < 20; ++i) {
        EXPECT_EQ(sorted[static_cast<std::size_t>(i)], i);
    }

    std::vector<int> other;
    for (int i = 0; i < 20; ++i) {
        other.push_back(i);
    }
    Random sameSeed(2024);
    sameSeed.shuffle(other);
    EXPECT_EQ(items, other);

    std::vector<int> single(1, 5);
    random.shuffle(single);
    EXPECT_EQ(single[0], 5);
    std::vector<int> empty;
    random.shuffle(empty);
    EXPECT_TRUE(empty.empty());
}
