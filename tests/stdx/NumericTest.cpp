#include <bbcore/stdx/Numeric.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

TEST(NumericTest, GcdHandlesZeroAndNegatives) {
    EXPECT_EQ(6, bbcore::gcd(54, 24));
    EXPECT_EQ(6, bbcore::gcd(-54, 24));
    EXPECT_EQ(6, bbcore::gcd(54, -24));
    EXPECT_EQ(6, bbcore::gcd(-54, -24));
    EXPECT_EQ(7, bbcore::gcd(7, 0));
    EXPECT_EQ(7, bbcore::gcd(0, 7));
    EXPECT_EQ(0, bbcore::gcd(0, 0));
    EXPECT_EQ(1, bbcore::gcd(1, 1));
    EXPECT_EQ(4u, bbcore::gcd(12u, 8u));
}

TEST(NumericTest, LcmHandlesZeroAndNegatives) {
    EXPECT_EQ(12, bbcore::lcm(4, 6));
    EXPECT_EQ(12, bbcore::lcm(-4, 6));
    EXPECT_EQ(12, bbcore::lcm(4, -6));
    EXPECT_EQ(12, bbcore::lcm(-4, -6));
    EXPECT_EQ(0, bbcore::lcm(0, 5));
    EXPECT_EQ(0, bbcore::lcm(5, 0));
    EXPECT_EQ(5, bbcore::lcm(5, 5));
    EXPECT_EQ(24u, bbcore::lcm(8u, 12u));
}

TEST(NumericTest, LcmReportsOverflowAsZero) {
    const int big = std::numeric_limits<int>::max();

    EXPECT_EQ(0, bbcore::lcm(big, big - 1));
}

TEST(NumericTest, CheckedCastAcceptsRepresentableValues) {
    const auto narrowed = bbcore::checkedCast<std::int16_t>(1000);
    ASSERT_TRUE(narrowed.isOk());
    EXPECT_EQ(1000, narrowed.value());

    const auto sameType = bbcore::checkedCast<int>(42);
    ASSERT_TRUE(sameType.isOk());
    EXPECT_EQ(42, sameType.value());

    const auto unsignedOk = bbcore::checkedCast<std::uint8_t>(255);
    ASSERT_TRUE(unsignedOk.isOk());
    EXPECT_EQ(255, static_cast<int>(unsignedOk.value()));
}

TEST(NumericTest, CheckedCastAcceptsExactBoundaries) {
    const auto maxInt8 = bbcore::checkedCast<std::int8_t>(127);
    ASSERT_TRUE(maxInt8.isOk());
    EXPECT_EQ(127, static_cast<int>(maxInt8.value()));

    const auto minInt8 = bbcore::checkedCast<std::int8_t>(-128);
    ASSERT_TRUE(minInt8.isOk());
    EXPECT_EQ(-128, static_cast<int>(minInt8.value()));

    const auto maxUint8 = bbcore::checkedCast<std::uint8_t>(255);
    ASSERT_TRUE(maxUint8.isOk());
    EXPECT_EQ(255, static_cast<int>(maxUint8.value()));

    const auto zeroToUnsigned = bbcore::checkedCast<std::uint8_t>(0);
    ASSERT_TRUE(zeroToUnsigned.isOk());
    EXPECT_EQ(0, static_cast<int>(zeroToUnsigned.value()));
}

TEST(NumericTest, CheckedCastRejectsOutOfRangeValues) {
    const auto tooBig = bbcore::checkedCast<std::int8_t>(128);
    EXPECT_TRUE(tooBig.isErr());
    EXPECT_FALSE(tooBig.error().empty());

    const auto tooSmall = bbcore::checkedCast<std::int8_t>(-129);
    EXPECT_TRUE(tooSmall.isErr());

    const auto negativeToUnsigned = bbcore::checkedCast<std::uint32_t>(-1);
    EXPECT_TRUE(negativeToUnsigned.isErr());

    const auto unsignedTooBig = bbcore::checkedCast<std::uint8_t>(256);
    EXPECT_TRUE(unsignedTooBig.isErr());

    const auto wideToNarrow =
        bbcore::checkedCast<std::int32_t>(std::numeric_limits<std::int64_t>::max());
    EXPECT_TRUE(wideToNarrow.isErr());
}

TEST(NumericTest, NarrowCastCompilesForWideningConversions) {
    EXPECT_EQ(1000, bbcore::narrowCast<std::int32_t>(std::int16_t(1000)));
    EXPECT_EQ(255, static_cast<int>(bbcore::narrowCast<std::uint16_t>(std::uint8_t(255))));
    EXPECT_EQ(-5, bbcore::narrowCast<std::int64_t>(-5));
}

TEST(NumericTest, SaturatingCastClampsToBounds) {
    EXPECT_EQ(127, static_cast<int>(bbcore::saturatingCast<std::int8_t>(1000)));
    EXPECT_EQ(-128, static_cast<int>(bbcore::saturatingCast<std::int8_t>(-1000)));
    EXPECT_EQ(255, static_cast<int>(bbcore::saturatingCast<std::uint8_t>(1000)));
    EXPECT_EQ(0, static_cast<int>(bbcore::saturatingCast<std::uint8_t>(-1000)));
    EXPECT_EQ(42, static_cast<int>(bbcore::saturatingCast<std::int8_t>(42)));
    EXPECT_EQ(std::numeric_limits<std::int32_t>::max(),
              bbcore::saturatingCast<std::int32_t>(std::numeric_limits<std::int64_t>::max()));
    EXPECT_EQ(std::numeric_limits<std::int32_t>::min(),
              bbcore::saturatingCast<std::int32_t>(std::numeric_limits<std::int64_t>::min()));
}
