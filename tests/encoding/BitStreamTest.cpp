#include "bbcore/encoding/BitStream.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace bbcore::encoding;

TEST(BitStreamTest, PacksMsbFirstAndRoundTrips) {
    BitWriter writer;
    writer.writeBits(0b101u, 3);
    writer.writeBits(0b110011u, 6);
    EXPECT_EQ(writer.bitSize(), 9u);
    ASSERT_EQ(writer.size(), 2u);
    EXPECT_EQ(writer.bytes()[0], 0xB9u);
    EXPECT_EQ(writer.bytes()[1], 0x80u);

    BitReader reader(writer);
    auto first = reader.readBits(3);
    ASSERT_TRUE(first.isOk());
    EXPECT_EQ(first.value(), 0b101u);
    auto second = reader.readBits(6);
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(second.value(), 0b110011u);
    EXPECT_EQ(reader.remainingBits(), 0u);
    EXPECT_TRUE(reader.empty());
    EXPECT_TRUE(reader.readBit().isErr());
    EXPECT_TRUE(reader.readBits(1).isErr());
}

TEST(BitStreamTest, ReadsSingleBitsAndSixtyFourBitValues) {
    BitWriter writer;
    writer.writeBit(true);
    writer.writeBit(false);
    writer.writeBit(true);
    writer.writeBits(0x0123456789ABCDEFULL, 64);

    BitReader reader(writer);
    auto b0 = reader.readBit();
    ASSERT_TRUE(b0.isOk());
    EXPECT_TRUE(b0.value());
    auto b1 = reader.readBit();
    ASSERT_TRUE(b1.isOk());
    EXPECT_FALSE(b1.value());
    auto b2 = reader.readBit();
    ASSERT_TRUE(b2.isOk());
    EXPECT_TRUE(b2.value());
    auto value = reader.readBits(64);
    ASSERT_TRUE(value.isOk());
    EXPECT_EQ(value.value(), 0x0123456789ABCDEFULL);
    EXPECT_EQ(reader.position(), 67u);
}

TEST(BitStreamTest, AlignsToByteBoundaries) {
    BitWriter writer;
    writer.writeBits(0b101u, 3);
    writer.alignToByte();
    EXPECT_EQ(writer.bitSize(), 8u);
    writer.writeBits(0b11u, 2);
    ASSERT_EQ(writer.size(), 2u);
    EXPECT_EQ(writer.bytes()[0], 0xA0u);
    EXPECT_EQ(writer.bytes()[1], 0xC0u);
    EXPECT_EQ(writer.bitSize(), 10u);

    BitReader reader(writer);
    auto first = reader.readBits(3);
    ASSERT_TRUE(first.isOk());
    EXPECT_EQ(first.value(), 0b101u);
    reader.alignToByte();
    EXPECT_EQ(reader.position(), 8u);
    auto second = reader.readBits(2);
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(second.value(), 0b11u);
    EXPECT_EQ(reader.remainingBits(), 0u);
}

TEST(BitStreamTest, ZeroCountAndBoundsChecks) {
    BitWriter writer;
    writer.writeBits(0xFFu, 0);
    EXPECT_EQ(writer.bitSize(), 0u);
    EXPECT_EQ(writer.size(), 0u);
    EXPECT_THROW(writer.writeBits(0u, 65), std::invalid_argument);

    BitReader fromWriter(writer);
    auto none = fromWriter.readBits(0);
    ASSERT_TRUE(none.isOk());
    EXPECT_EQ(none.value(), 0u);
    EXPECT_TRUE(fromWriter.readBits(1).isErr());

    const std::vector<std::uint8_t> bytes(2, 0xAAu);
    BitReader reader(bytes);
    EXPECT_EQ(reader.bitSize(), 16u);
    EXPECT_TRUE(reader.readBits(65).isErr());
    auto all = reader.readBits(16);
    ASSERT_TRUE(all.isOk());
    EXPECT_EQ(all.value(), 0xAAAAu);

    BitWriter big;
    big.writeBits(0xFFFFFFFFFFFFFFFFULL, 64);
    ASSERT_EQ(big.size(), 8u);
    BitReader bigReader(big);
    auto full = bigReader.readBits(64);
    ASSERT_TRUE(full.isOk());
    EXPECT_EQ(full.value(), 0xFFFFFFFFFFFFFFFFULL);
}

TEST(BitStreamTest, ResetClearsState) {
    BitWriter writer;
    writer.writeBits(0xFFu, 8);
    writer.reset();
    EXPECT_EQ(writer.size(), 0u);
    EXPECT_EQ(writer.bitSize(), 0u);
    writer.writeBits(0b10u, 2);
    EXPECT_EQ(writer.bitSize(), 2u);
    EXPECT_EQ(writer.bytes()[0], 0x80u);
}
