#include "bbcore/encoding/Uuid.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>

using namespace bbcore::encoding;

namespace {

bool IsLowerHex(char ch) {
    return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
}

}  // namespace

TEST(UuidTest, DefaultConstructedIsNil) {
    const Uuid uuid;
    EXPECT_TRUE(uuid.isNil());
    EXPECT_EQ(uuid.toString(), "00000000-0000-0000-0000-000000000000");
    for (std::size_t i = 0; i < Uuid::kByteCount; ++i) {
        EXPECT_EQ(uuid.data()[i], static_cast<std::uint8_t>(0));
    }
}

TEST(UuidTest, RandomV4SetsVersionAndVariantBits) {
    for (int i = 0; i < 64; ++i) {
        const Uuid uuid = Uuid::randomV4();
        EXPECT_FALSE(uuid.isNil());
        EXPECT_EQ(static_cast<unsigned>(uuid.data()[6] >> 4) & 0x0Fu, 4u);
        EXPECT_EQ(static_cast<unsigned>(uuid.data()[8] >> 6) & 0x03u, 2u);
    }
}

TEST(UuidTest, RandomV4ProducesDistinctValues) {
    const Uuid first = Uuid::randomV4();
    const Uuid second = Uuid::randomV4();
    EXPECT_NE(first, second);
    EXPECT_NE(first.toString(), second.toString());
}

TEST(UuidTest, ToStringUsesCanonicalLayout) {
    const std::string text = Uuid::randomV4().toString();
    ASSERT_EQ(text.size(), 36u);
    EXPECT_EQ(text[8], '-');
    EXPECT_EQ(text[13], '-');
    EXPECT_EQ(text[18], '-');
    EXPECT_EQ(text[23], '-');
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            continue;
        }
        EXPECT_TRUE(IsLowerHex(text[i])) << "unexpected character at " << i;
    }
}

TEST(UuidTest, ParseRoundTripsToString) {
    const Uuid uuid = Uuid::randomV4();
    const auto parsed = Uuid::parse(uuid.toString());
    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(parsed.unwrap(), uuid);
    EXPECT_EQ(parsed.unwrap().hash(), uuid.hash());
}

TEST(UuidTest, ParseAcceptsUpperCase) {
    const auto lower = Uuid::parse("00112233-4455-6677-8899-aabbccddeeff");
    const auto upper = Uuid::parse("00112233-4455-6677-8899-AABBCCDDEEFF");
    ASSERT_TRUE(lower.isOk());
    ASSERT_TRUE(upper.isOk());
    EXPECT_EQ(lower.unwrap(), upper.unwrap());
    EXPECT_EQ(upper.unwrap().toString(), "00112233-4455-6677-8899-aabbccddeeff");
}

TEST(UuidTest, ParseAcceptsNilText) {
    const auto parsed = Uuid::parse("00000000-0000-0000-0000-000000000000");
    ASSERT_TRUE(parsed.isOk());
    EXPECT_TRUE(parsed.unwrap().isNil());
}

TEST(UuidTest, ParseRejectsInvalidInput) {
    // Wrong lengths.
    EXPECT_TRUE(Uuid::parse("").isErr());
    EXPECT_TRUE(Uuid::parse("00112233445566778899aabbccddeeff").isErr());
    EXPECT_TRUE(Uuid::parse("00112233-4455-6677-8899-aabbccddeef").isErr());
    EXPECT_TRUE(Uuid::parse("00112233-4455-6677-8899-aabbccddeefff").isErr());
    // Invalid characters.
    EXPECT_TRUE(Uuid::parse("00112233-4455-6677-8899-aabbccddeefg").isErr());
    EXPECT_TRUE(Uuid::parse("00112233-4455-6677-8899-aabbccddeef ").isErr());
    EXPECT_TRUE(Uuid::parse("00112233-4455-6677-8899-aabbccddeef+").isErr());
    // Misplaced hyphens.
    EXPECT_TRUE(Uuid::parse("001122334-455-6677-8899-aabbccddeeff").isErr());
    EXPECT_TRUE(Uuid::parse("00112233_4455-6677-8899-aabbccddeeff").isErr());
    EXPECT_TRUE(Uuid::parse("00112233-4455-6677-8899aabb-ccddeeff").isErr());
    EXPECT_TRUE(Uuid::parse("-0112233-4455-6677-8899-aabbccddeeff").isErr());
}

TEST(UuidTest, FromBytesAndData) {
    const std::uint8_t raw[16] = {0x00u, 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u, 0x77u,
                                  0x88u, 0x99u, 0xAAu, 0xBBu, 0xCCu, 0xDDu, 0xEEu, 0xFFu};
    const Uuid uuid = Uuid::fromBytes(raw);
    EXPECT_FALSE(uuid.isNil());
    EXPECT_EQ(uuid.toString(), "00112233-4455-6677-8899-aabbccddeeff");
    for (std::size_t i = 0; i < Uuid::kByteCount; ++i) {
        EXPECT_EQ(uuid.data()[i], raw[i]);
    }
}

TEST(UuidTest, HashIsConsistentForEqualValues) {
    const auto first = Uuid::parse("00112233-4455-6677-8899-aabbccddeeff");
    const auto second = Uuid::parse("00112233-4455-6677-8899-AABBCCDDEEFF");
    ASSERT_TRUE(first.isOk());
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(first.unwrap().hash(), second.unwrap().hash());
    EXPECT_EQ(UuidHash()(first.unwrap()), first.unwrap().hash());

    const Uuid nil;
    EXPECT_NE(first.unwrap().hash(), nil.hash());
}
