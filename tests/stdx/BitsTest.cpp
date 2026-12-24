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
