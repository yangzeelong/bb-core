#include "bbcore/encoding/Base32.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace bbcore::encoding;

namespace {

std::string BytesToString(const std::vector<std::uint8_t>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

}  // namespace

TEST(Base32Test, Rfc4648EncodeVectors) {
    EXPECT_EQ(base32Encode(""), "");
    EXPECT_EQ(base32Encode("f"), "MY======");
    EXPECT_EQ(base32Encode("fo"), "MZXQ====");
    EXPECT_EQ(base32Encode("foo"), "MZXW6===");
    EXPECT_EQ(base32Encode("foob"), "MZXW6YQ=");
    EXPECT_EQ(base32Encode("fooba"), "MZXW6YTB");
    EXPECT_EQ(base32Encode("foobar"), "MZXW6YTBOI======");
}

TEST(Base32Test, Rfc4648DecodeVectors) {
    EXPECT_EQ(BytesToString(base32Decode("").unwrap()), "");
    EXPECT_EQ(BytesToString(base32Decode("MY======").unwrap()), "f");
    EXPECT_EQ(BytesToString(base32Decode("MZXQ====").unwrap()), "fo");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6===").unwrap()), "foo");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6YQ=").unwrap()), "foob");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6YTB").unwrap()), "fooba");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6YTBOI======").unwrap()), "foobar");
}

TEST(Base32Test, DecodeAcceptsLowercaseAndMissingPadding) {
    EXPECT_EQ(BytesToString(base32Decode("my======").unwrap()), "f");
    EXPECT_EQ(BytesToString(base32Decode("mZxW6yTbOi======").unwrap()), "foobar");

    EXPECT_EQ(BytesToString(base32Decode("MY").unwrap()), "f");
    EXPECT_EQ(BytesToString(base32Decode("MZXQ").unwrap()), "fo");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6").unwrap()), "foo");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6YQ").unwrap()), "foob");
    EXPECT_EQ(BytesToString(base32Decode("MZXW6YTBOI").unwrap()), "foobar");
}

TEST(Base32Test, RoundTripBinaryData) {
    const std::uint8_t raw[] = {0x00u, 0xFFu, 0x10u, 0x7Fu, 0x80u, 0x01u, 0xABu, 0xCDu, 0xEFu};
    const std::string encoded = base32Encode(raw, sizeof(raw));
    EXPECT_EQ(encoded.size() % 8, 0u);
    // 9 bytes = 72 bits -> 15 characters plus one '=' pad.
    EXPECT_EQ(encoded.size(), 16u);
    EXPECT_EQ(encoded.back(), '=');

    auto decoded = base32Decode(encoded);
    ASSERT_TRUE(decoded.isOk());
    ASSERT_EQ(decoded.unwrap().size(), sizeof(raw));
    for (std::size_t i = 0; i < sizeof(raw); ++i) {
        EXPECT_EQ(decoded.unwrap()[i], raw[i]);
    }

    // Every length from 0 to 20 bytes must survive an encode/decode round trip.
    for (std::size_t len = 0; len <= 20; ++len) {
        std::vector<std::uint8_t> payload(len);
        for (std::size_t i = 0; i < len; ++i) {
            payload[i] = static_cast<std::uint8_t>((i * 37u + len) & 0xFFu);
        }
        const std::string text = base32Encode(payload.data(), payload.size());
        auto roundTrip = base32Decode(text);
        ASSERT_TRUE(roundTrip.isOk());
        EXPECT_EQ(roundTrip.unwrap(), payload);
    }
}

TEST(Base32Test, DecodeRejectsInvalidCharacter) {
    EXPECT_TRUE(base32Decode("M1======").isErr());
    EXPECT_TRUE(base32Decode("M0======").isErr());
    EXPECT_TRUE(base32Decode("M8======").isErr());
    EXPECT_TRUE(base32Decode("M9======").isErr());
    EXPECT_TRUE(base32Decode("M!======").isErr());
    EXPECT_TRUE(base32Decode("MZXW6YTB MZXW6YTB").isErr());
    EXPECT_EQ(base32Decode("M1======").unwrapErr(), "base32Decode: invalid character");
}

TEST(Base32Test, DecodeRejectsInvalidLength) {
    EXPECT_TRUE(base32Decode("M").isErr());
    EXPECT_TRUE(base32Decode("MZX").isErr());
    EXPECT_TRUE(base32Decode("MZXW6Y").isErr());
    EXPECT_EQ(base32Decode("M").unwrapErr(), "base32Decode: invalid length");
}

TEST(Base32Test, DecodeRejectsInvalidPadding) {
    EXPECT_TRUE(base32Decode("=").isErr());
    EXPECT_TRUE(base32Decode("========").isErr());
    EXPECT_TRUE(base32Decode("MY=====").isErr());
    EXPECT_TRUE(base32Decode("MY=======").isErr());
    EXPECT_TRUE(base32Decode("MZXW6YTB=").isErr());
    EXPECT_TRUE(base32Decode("MZXW6YQ==").isErr());
    EXPECT_EQ(base32Decode("MY=====").unwrapErr(), "base32Decode: invalid padding");
}

TEST(Base32Test, DecodeRejectsNonZeroTrailingBits) {
    // "MZ" carries 10 bits, so the low 2 bits of 'Z' (0b11001) must be zero.
    EXPECT_TRUE(base32Decode("MZ").isErr());
    EXPECT_EQ(base32Decode("MZ").unwrapErr(), "base32Decode: non-zero trailing bits");
    // "MZXR" carries 20 bits, so the low 4 bits of 'R' (0b10001) must be zero.
    EXPECT_TRUE(base32Decode("MZXR").isErr());
    // "MZXW7" carries 25 bits, so the low bit of '7' (0b11111) must be zero.
    EXPECT_TRUE(base32Decode("MZXW7").isErr());
    // "MZXW6YR" carries 35 bits, so the low 3 bits of 'R' (0b10001) must be zero.
    EXPECT_TRUE(base32Decode("MZXW6YR").isErr());

    // The canonical encodings of the same lengths stay valid.
    EXPECT_TRUE(base32Decode("MY").isOk());
    EXPECT_TRUE(base32Decode("MZXQ").isOk());
    EXPECT_TRUE(base32Decode("MZXW6").isOk());
    EXPECT_TRUE(base32Decode("MZXW6YQ").isOk());
}
