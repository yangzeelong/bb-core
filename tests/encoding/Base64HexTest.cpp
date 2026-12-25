#include "bbcore/encoding/Base64.hpp"
#include "bbcore/encoding/Hex.hpp"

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

TEST(Base64HexTest, Base64Rfc4648Vectors) {
    EXPECT_EQ(base64Encode(""), "");
    EXPECT_EQ(base64Encode("f"), "Zg==");
    EXPECT_EQ(base64Encode("fo"), "Zm8=");
    EXPECT_EQ(base64Encode("foo"), "Zm9v");
    EXPECT_EQ(base64Encode("foob"), "Zm9vYg==");
    EXPECT_EQ(base64Encode("fooba"), "Zm9vYmE=");
    EXPECT_EQ(base64Encode("foobar"), "Zm9vYmFy");

    EXPECT_EQ(BytesToString(base64Decode("").unwrap()), "");
    EXPECT_EQ(BytesToString(base64Decode("Zg==").unwrap()), "f");
    EXPECT_EQ(BytesToString(base64Decode("Zm8=").unwrap()), "fo");
    EXPECT_EQ(BytesToString(base64Decode("Zm9vYmFy").unwrap()), "foobar");

    EXPECT_TRUE(base64Decode("abc").isErr());
    EXPECT_TRUE(base64Decode("Zm9!").isErr());
}

TEST(Base64HexTest, Base64UrlSafeRoundTrip) {
    const std::uint8_t raw[] = {0xFBu, 0xFFu, 0xFEu, 0x00u, 0x3Fu};
    const std::string encoded = base64EncodeUrl(raw, sizeof(raw));
    EXPECT_EQ(encoded.find('+'), std::string::npos);
    EXPECT_EQ(encoded.find('/'), std::string::npos);
    EXPECT_EQ(encoded.find('='), std::string::npos);

    auto decoded = base64DecodeUrl(encoded);
    ASSERT_TRUE(decoded.isOk());
    ASSERT_EQ(decoded.unwrap().size(), sizeof(raw));
    for (std::size_t i = 0; i < sizeof(raw); ++i) {
        EXPECT_EQ(decoded.unwrap()[i], raw[i]);
    }

    EXPECT_TRUE(base64DecodeUrl("a").isErr());
    EXPECT_TRUE(base64DecodeUrl("ab+c").isErr());
    EXPECT_TRUE(base64DecodeUrl("=").isErr());
    EXPECT_TRUE(base64DecodeUrl("==").isErr());
    EXPECT_TRUE(base64DecodeUrl("AAAA=").isErr());
    EXPECT_TRUE(base64DecodeUrl("Zg=").isErr());
    EXPECT_TRUE(base64DecodeUrl("Zm8==").isErr());
}

TEST(Base64HexTest, HexEncodeAndDecode) {
    const std::uint8_t raw[] = {0x00u, 0x0Au, 0xDEu, 0xADu, 0xBEu, 0xEFu};
    EXPECT_EQ(hexEncode(raw, sizeof(raw)), "000adeadbeef");
    EXPECT_EQ(hexEncodeUpper(raw, sizeof(raw)), "000ADEADBEEF");
    EXPECT_EQ(hexEncode("hi"), "6869");

    auto decoded = hexDecode("000aDeAdBeEf");
    ASSERT_TRUE(decoded.isOk());
    ASSERT_EQ(decoded.unwrap().size(), sizeof(raw));
    for (std::size_t i = 0; i < sizeof(raw); ++i) {
        EXPECT_EQ(decoded.unwrap()[i], raw[i]);
    }

    EXPECT_TRUE(hexDecode("abc").isErr());
    EXPECT_TRUE(hexDecode("zz").isErr());
}

TEST(Base64HexTest, HexDumpEmptyInput) {
    EXPECT_EQ(hexDump(nullptr, 0), "");
    EXPECT_EQ(hexDump("", 0), "");
}

TEST(Base64HexTest, HexDumpFullLineGolden) {
    const std::string raw = "Hello, world!\n\x01\x02";
    ASSERT_EQ(raw.size(), 16u);
    const std::string expected =
        "00000000  48 65 6c 6c 6f 2c 20 77 6f 72 6c 64 21 0a 01 02"
        "  |Hello, world!...|\n";
    EXPECT_EQ(hexDump(raw.data(), raw.size()), expected);
}

TEST(Base64HexTest, HexDumpNonPrintableBytesBecomeDots) {
    std::uint8_t raw[16];
    for (std::size_t i = 0; i < 16; ++i) {
        raw[i] = static_cast<std::uint8_t>(i);
    }
    const std::string expected =
        "00000000  00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f"
        "  |................|\n";
    EXPECT_EQ(hexDump(raw, sizeof(raw)), expected);
}

TEST(Base64HexTest, HexDumpShortLineIsSpacePadded) {
    // 3 bytes occupy 8 of the 47 hex columns; the rest is blank padding.
    const std::string expected =
        "00000000  61 62 63" + std::string(39, ' ') + "  |abc|\n";
    EXPECT_EQ(hexDump("abc", 3), expected);
}

TEST(Base64HexTest, HexDumpBaseOffsetAndMultipleLines) {
    const std::string expectedOffset =
        "00000100  61 62 63" + std::string(39, ' ') + "  |abc|\n";
    EXPECT_EQ(hexDump("abc", 3, 0x100u), expectedOffset);

    std::uint8_t raw[20];
    for (std::size_t i = 0; i < 20; ++i) {
        raw[i] = static_cast<std::uint8_t>(i);
    }
    const std::string expected =
        "00000000  00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f"
        "  |................|\n"
        "00000010  10 11 12 13" + std::string(36, ' ') + "  |....|\n";
    EXPECT_EQ(hexDump(raw, sizeof(raw)), expected);
}
