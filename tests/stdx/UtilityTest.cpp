#include <bbcore/stdx/Utility.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

TEST(UtilityTest, ClampKeepsValueInsideRange) {
    // Named arguments keep the returned reference from pointing at a temporary,
    // which would trip -Wdangling-reference on newer GCC.
    const int low = 1;
    const int high = 10;
    const int below = 0;
    const int above = 11;
    const int inside = 5;
    const int atLow = 1;
    const int atHigh = 10;
    const int single = 7;

    EXPECT_EQ(5, bbcore::clamp(inside, low, high));
    EXPECT_EQ(1, bbcore::clamp(below, low, high));
    EXPECT_EQ(10, bbcore::clamp(above, low, high));
    EXPECT_EQ(1, bbcore::clamp(atLow, low, high));
    EXPECT_EQ(10, bbcore::clamp(atHigh, low, high));
    EXPECT_EQ(7, bbcore::clamp(single, single, single));
}

TEST(UtilityTest, ClampReturnsReferenceToArgument) {
    const int low = 1;
    const int high = 10;
    const int below = 0;
    const int& clamped = bbcore::clamp(below, low, high);

    EXPECT_EQ(&low, &clamped);
}

TEST(UtilityTest, MidpointHandlesExtremes) {
    EXPECT_EQ(0, bbcore::midpoint(0, 0));
    EXPECT_EQ(5, bbcore::midpoint(4, 6));
    EXPECT_EQ(4, bbcore::midpoint(4, 5));  // rounds toward a
    EXPECT_EQ(5, bbcore::midpoint(5, 4));  // rounds toward a
    EXPECT_EQ(-1, bbcore::midpoint(std::numeric_limits<int>::min(),
                                   std::numeric_limits<int>::max()));
    EXPECT_EQ(0, bbcore::midpoint(std::numeric_limits<int>::max(),
                                  std::numeric_limits<int>::min()));
    EXPECT_EQ(std::numeric_limits<int>::min(),
              bbcore::midpoint(std::numeric_limits<int>::min(),
                               std::numeric_limits<int>::min()));
    EXPECT_EQ(std::numeric_limits<int>::max(),
              bbcore::midpoint(std::numeric_limits<int>::max(),
                               std::numeric_limits<int>::max()));
}

TEST(UtilityTest, MidpointHandlesUnsigned) {
    EXPECT_EQ(150u, bbcore::midpoint(100u, 200u));
    EXPECT_EQ(100u, bbcore::midpoint(100u, 101u));
    EXPECT_EQ(101u, bbcore::midpoint(101u, 100u));
    EXPECT_EQ(0u, bbcore::midpoint(0u, 0u));
    EXPECT_EQ(0u, bbcore::midpoint(0u, 1u));
    EXPECT_EQ(1u, bbcore::midpoint(1u, 0u));
    EXPECT_EQ(std::numeric_limits<unsigned>::max(),
              bbcore::midpoint(std::numeric_limits<unsigned>::max(),
                               std::numeric_limits<unsigned>::max()));
}

TEST(UtilityTest, MidpointHandlesNarrowTypes) {
    // Types narrower than int are promoted during arithmetic; the wrap-around
    // must still be computed at the type's own width.
    EXPECT_EQ(-1, static_cast<int>(bbcore::midpoint(std::numeric_limits<std::int8_t>::min(),
                                                    std::numeric_limits<std::int8_t>::max())));
    EXPECT_EQ(0, static_cast<int>(bbcore::midpoint(std::numeric_limits<std::int8_t>::max(),
                                                   std::numeric_limits<std::int8_t>::min())));
    EXPECT_EQ(255, static_cast<int>(bbcore::midpoint(std::numeric_limits<std::uint8_t>::max(),
                                                     std::numeric_limits<std::uint8_t>::max())));
}

TEST(UtilityTest, BitCastRoundTripsFloat) {
    const float original = 3.5f;
    const std::uint32_t bits = bbcore::bitCast<std::uint32_t>(original);

    EXPECT_EQ(0x40600000u, bits);
    EXPECT_EQ(original, bbcore::bitCast<float>(bits));
}

TEST(UtilityTest, BitCastRoundTripsDouble) {
    const double original = -2.5;
    const std::uint64_t bits = bbcore::bitCast<std::uint64_t>(original);

    EXPECT_EQ(0xC004000000000000ULL, bits);
    EXPECT_EQ(original, bbcore::bitCast<double>(bits));
}

TEST(UtilityTest, SizeAndDataWorkForArrays) {
    int values[4] = {1, 2, 3, 4};

    EXPECT_EQ(std::size_t(4), bbcore::size(values));
    EXPECT_EQ(&values[0], bbcore::data(values));
    EXPECT_EQ(1, *bbcore::data(values));

    const int constValues[3] = {5, 6, 7};

    EXPECT_EQ(std::size_t(3), bbcore::size(constValues));
    EXPECT_EQ(&constValues[0], bbcore::data(constValues));
}

TEST(UtilityTest, SizeAndDataWorkForContainers) {
    std::vector<int> values;
    values.push_back(10);
    values.push_back(20);

    EXPECT_EQ(std::size_t(2), bbcore::size(values));
    EXPECT_EQ(values.data(), bbcore::data(values));
    EXPECT_EQ(10, *bbcore::data(values));

    const std::vector<int>& constValues = values;

    EXPECT_EQ(std::size_t(2), bbcore::size(constValues));
    EXPECT_EQ(constValues.data(), bbcore::data(constValues));
}

TEST(UtilityTest, BranchHintsPreserveValue) {
    EXPECT_TRUE(bbcore::Likely(true));
    EXPECT_FALSE(bbcore::Likely(false));
    EXPECT_TRUE(bbcore::Unlikely(true));
    EXPECT_FALSE(bbcore::Unlikely(false));
}

TEST(UtilityTest, AssumeAlignedReturnsSamePointer) {
    alignas(16) int storage[4] = {0, 0, 0, 0};
    int* pointer = bbcore::assumeAligned<16>(&storage[0]);

    EXPECT_EQ(&storage[0], pointer);
}

TEST(UtilityTest, UnreachableIsCallable) {
    // Unreachable() is [[noreturn]]; taking its address proves the signature
    // without invoking it.
    void (*fn)() = &bbcore::Unreachable;
    static_assert(std::is_same<decltype(fn), void (*)()>::value,
                  "Unreachable must be a void() function");
    (void)fn;
}
