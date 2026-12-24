#include "bbcore/stdx/Bits.hpp"

#include <gtest/gtest.h>

#include <cstdint>

using namespace bbcore;

TEST(BitsTest, RotateLeftAndRight) {
    EXPECT_EQ(rotl<std::uint8_t>(0x81u, 1u), 0x03u);
    EXPECT_EQ(rotl<std::uint8_t>(0x81u, 9u), 0x03u);
    EXPECT_EQ(rotr<std::uint8_t>(0x81u, 1u), 0xC0u);
    EXPECT_EQ(rotl<std::uint16_t>(0x8001u, 4u), 0x0018u);
    EXPECT_EQ(rotr<std::uint16_t>(0x0018u, 4u), 0x8001u);

    EXPECT_EQ(rotl<std::uint32_t>(0x12345678u, 8u), 0x34567812u);
    EXPECT_EQ(rotr<std::uint32_t>(0x12345678u, 8u), 0x78123456u);
    EXPECT_EQ(rotl<std::uint32_t>(0x12345678u, 0u), 0x12345678u);
    EXPECT_EQ(rotl<std::uint32_t>(0x12345678u, 32u), 0x12345678u);

    EXPECT_EQ(rotl<std::uint64_t>(0x0123456789ABCDEFULL, 16u), 0x456789ABCDEF0123ULL);
    EXPECT_EQ(rotr<std::uint64_t>(0x0123456789ABCDEFULL, 16u), 0xCDEF0123456789ABULL);
    EXPECT_EQ(rotl<std::uint64_t>(0x0123456789ABCDEFULL, 64u), 0x0123456789ABCDEFULL);
    EXPECT_EQ(rotl<std::uint16_t>(0xA5A5u, 4u), 0x5A5Au);
    EXPECT_EQ(rotr<std::uint16_t>(0xA5A5u, 4u), 0x5A5Au);
    EXPECT_EQ(rotl(0xA5A5u, 4u), 0x000A5A50u);
}

TEST(BitsTest, PopcountCountsSetBits) {
    EXPECT_EQ(popcount<std::uint8_t>(0u), 0u);
    EXPECT_EQ(popcount<std::uint8_t>(0x55u), 4u);
    EXPECT_EQ(popcount<std::uint8_t>(0xFFu), 8u);
    EXPECT_EQ(popcount<std::uint32_t>(0xFFFFFFFFu), 32u);
    EXPECT_EQ(popcount<std::uint64_t>(0x8000000000000000ULL), 1u);
    EXPECT_EQ(popcount<std::uint64_t>(0), 0u);
}

TEST(BitsTest, ByteSwapReversesBytes) {
    EXPECT_EQ(byteSwap<std::uint8_t>(0xABu), 0xABu);
    EXPECT_EQ(byteSwap<std::uint16_t>(0x1234u), 0x3412u);
    EXPECT_EQ(byteSwap<std::uint32_t>(0x12345678u), 0x78563412u);
    EXPECT_EQ(byteSwap<std::uint64_t>(0x0102030405060708ULL), 0x0807060504030201ULL);

    const std::uint32_t value = 0xDEADBEEFu;
    EXPECT_EQ(byteSwap(byteSwap(value)), value);
}

TEST(BitsTest, CountLeadingZeros) {
    EXPECT_EQ(8u, countlZero<std::uint8_t>(0u));
    EXPECT_EQ(7u, countlZero<std::uint8_t>(1u));
    EXPECT_EQ(0u, countlZero<std::uint8_t>(0x80u));
    EXPECT_EQ(0u, countlZero<std::uint8_t>(0xFFu));

    EXPECT_EQ(32u, countlZero<std::uint32_t>(0u));
    EXPECT_EQ(31u, countlZero<std::uint32_t>(1u));
    EXPECT_EQ(0u, countlZero<std::uint32_t>(0x80000000u));
    EXPECT_EQ(0u, countlZero<std::uint32_t>(0xFFFFFFFFu));

    EXPECT_EQ(64u, countlZero<std::uint64_t>(0u));
    EXPECT_EQ(63u, countlZero<std::uint64_t>(1u));
    EXPECT_EQ(0u, countlZero<std::uint64_t>(0x8000000000000000ULL));
    EXPECT_EQ(0u, countlZero<std::uint64_t>(0xFFFFFFFFFFFFFFFFULL));
    EXPECT_EQ(32u, countlZero<std::uint64_t>(0x00000000FFFFFFFFULL));
}

TEST(BitsTest, CountTrailingZeros) {
    EXPECT_EQ(8u, countrZero<std::uint8_t>(0u));
    EXPECT_EQ(0u, countrZero<std::uint8_t>(1u));
    EXPECT_EQ(7u, countrZero<std::uint8_t>(0x80u));
    EXPECT_EQ(0u, countrZero<std::uint8_t>(0xFFu));

    EXPECT_EQ(32u, countrZero<std::uint32_t>(0u));
    EXPECT_EQ(0u, countrZero<std::uint32_t>(1u));
    EXPECT_EQ(31u, countrZero<std::uint32_t>(0x80000000u));

    EXPECT_EQ(64u, countrZero<std::uint64_t>(0u));
    EXPECT_EQ(0u, countrZero<std::uint64_t>(1u));
    EXPECT_EQ(63u, countrZero<std::uint64_t>(0x8000000000000000ULL));
    EXPECT_EQ(32u, countrZero<std::uint64_t>(0xFFFFFFFF00000000ULL));
}

TEST(BitsTest, HasSingleBit) {
    EXPECT_FALSE(hasSingleBit<std::uint32_t>(0u));
    EXPECT_TRUE(hasSingleBit<std::uint32_t>(1u));
    EXPECT_TRUE(hasSingleBit<std::uint32_t>(2u));
    EXPECT_TRUE(hasSingleBit<std::uint32_t>(0x80000000u));
    EXPECT_FALSE(hasSingleBit<std::uint32_t>(3u));
    EXPECT_FALSE(hasSingleBit<std::uint32_t>(0xFFFFFFFFu));
    EXPECT_TRUE(hasSingleBit<std::uint64_t>(0x8000000000000000ULL));
}

TEST(BitsTest, BitCeilRoundsUpToPowerOfTwo) {
    EXPECT_EQ(1u, bitCeil<std::uint32_t>(0u));
    EXPECT_EQ(1u, bitCeil<std::uint32_t>(1u));
    EXPECT_EQ(2u, bitCeil<std::uint32_t>(2u));
    EXPECT_EQ(4u, bitCeil<std::uint32_t>(3u));
    EXPECT_EQ(8u, bitCeil<std::uint32_t>(5u));
    EXPECT_EQ(8u, bitCeil<std::uint32_t>(8u));
    EXPECT_EQ(16u, bitCeil<std::uint32_t>(9u));
    EXPECT_EQ(0x80000000u, bitCeil<std::uint32_t>(0x7FFFFFFFu));
    EXPECT_EQ(0u, bitCeil<std::uint32_t>(0x80000001u));  // does not fit
    EXPECT_EQ(0u, bitCeil<std::uint32_t>(0xFFFFFFFFu));
}

TEST(BitsTest, BitFloorRoundsDownToPowerOfTwo) {
    EXPECT_EQ(0u, bitFloor<std::uint32_t>(0u));
    EXPECT_EQ(1u, bitFloor<std::uint32_t>(1u));
    EXPECT_EQ(2u, bitFloor<std::uint32_t>(2u));
    EXPECT_EQ(2u, bitFloor<std::uint32_t>(3u));
    EXPECT_EQ(4u, bitFloor<std::uint32_t>(5u));
    EXPECT_EQ(8u, bitFloor<std::uint32_t>(8u));
    EXPECT_EQ(8u, bitFloor<std::uint32_t>(15u));
    EXPECT_EQ(0x80000000u, bitFloor<std::uint32_t>(0xFFFFFFFFu));
}
