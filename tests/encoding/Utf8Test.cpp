#include "bbcore/encoding/Utf8.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

using namespace bbcore::encoding;

namespace {

std::string bytesOf(std::initializer_list<unsigned int> values) {
    std::string out;
    for (unsigned int value : values) {
        out.push_back(static_cast<char>(static_cast<unsigned char>(value)));
    }
    return out;
}

} // namespace

TEST(Utf8Test, ValidatesWellFormedText) {
    EXPECT_TRUE(isValidUtf8(""));
    EXPECT_TRUE(isValidUtf8("hello"));
    EXPECT_TRUE(isValidUtf8("中文测试"));
    EXPECT_TRUE(isValidUtf8("\xE4\xB8\xAD"));
    EXPECT_TRUE(isValidUtf8("\xF0\x9F\x98\x80"));
    EXPECT_TRUE(isValidUtf8("a\xC2\xA9z"));
}

TEST(Utf8Test, RejectsMalformedSequences) {
    EXPECT_FALSE(isValidUtf8(bytesOf({0x80})));                       // lone continuation
    EXPECT_FALSE(isValidUtf8(bytesOf({0xC0, 0xAF})));                 // overlong 2-byte
    EXPECT_FALSE(isValidUtf8(bytesOf({0xE0, 0x80, 0xAF})));           // overlong 3-byte
    EXPECT_FALSE(isValidUtf8(bytesOf({0xED, 0xA0, 0x80})));           // surrogate
    EXPECT_FALSE(isValidUtf8(bytesOf({0xF4, 0x90, 0x80, 0x80})));     // > U+10FFFF
    EXPECT_FALSE(isValidUtf8(bytesOf({0xE4, 0xB8})));                 // truncated
    EXPECT_FALSE(isValidUtf8(bytesOf({0xF5, 0x80, 0x80, 0x80})));     // invalid lead byte
    EXPECT_FALSE(isValidUtf8(bytesOf({0x41, 0xC2, 0x20})));           // bad continuation
    EXPECT_FALSE(isValidUtf8(bytesOf({0xC2})));                       // truncated 2-byte
}

TEST(Utf8Test, DecodesAndEncodesCodePoints) {
    const std::string text = "A\xE4\xB8\xAD\xF0\x9F\x98\x80";
    auto decoded = decodeUtf8(text);
    ASSERT_TRUE(decoded.isOk()) << decoded.error();
    const std::vector<std::uint32_t>& codePoints = decoded.value();
    ASSERT_EQ(codePoints.size(), 3u);
    EXPECT_EQ(codePoints[0], 0x41u);
    EXPECT_EQ(codePoints[1], 0x4E2Du);
    EXPECT_EQ(codePoints[2], 0x1F600u);

    EXPECT_EQ(encodeUtf8(0x41u).value(), "A");
    EXPECT_EQ(encodeUtf8(0x4E2Du).value(), "\xE4\xB8\xAD");
    EXPECT_EQ(encodeUtf8(0x1F600u).value(), "\xF0\x9F\x98\x80");
    EXPECT_EQ(encodeUtf8(0x7Fu).value(), "\x7F");
    EXPECT_EQ(encodeUtf8(0x80u).value(), "\xC2\x80");
    EXPECT_EQ(encodeUtf8(0x7FFu).value(), "\xDF\xBF");
    EXPECT_EQ(encodeUtf8(0x800u).value(), "\xE0\xA0\x80");
    EXPECT_EQ(encodeUtf8(0x10000u).value(), "\xF0\x90\x80\x80");

    EXPECT_TRUE(encodeUtf8(0xD800u).isErr());
    EXPECT_TRUE(encodeUtf8(0xDFFFu).isErr());
    EXPECT_TRUE(encodeUtf8(0x110000u).isErr());

    std::string appended;
    EXPECT_FALSE(appendUtf8(appended, 0x110000u));
    EXPECT_TRUE(appended.empty());
    EXPECT_TRUE(appendUtf8(appended, 0x41u));
    EXPECT_TRUE(appendUtf8(appended, 0x4E2Du));
    EXPECT_EQ(appended, "A\xE4\xB8\xAD");
}

TEST(Utf8Test, NextCodepointAdvancesAndReportsErrors) {
    const std::string text = "x\xC3\xA9";
    std::size_t offset = 0;
    auto first = nextCodepoint(text, offset);
    ASSERT_TRUE(first.isOk());
    EXPECT_EQ(first.value(), static_cast<std::uint32_t>('x'));
    EXPECT_EQ(offset, 1u);
    auto second = nextCodepoint(text, offset);
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(second.value(), 0xE9u);
    EXPECT_EQ(offset, 3u);
    EXPECT_TRUE(nextCodepoint(text, offset).isErr());
    EXPECT_EQ(offset, 3u);

    const std::string invalid = bytesOf({0x41, 0xC0, 0xAF});
    auto all = decodeUtf8(invalid);
    ASSERT_TRUE(all.isErr());
    EXPECT_NE(all.error().find("invalid UTF-8 at byte 1"), std::string::npos) << all.error();

    std::size_t badOffset = 1;
    const auto bad = nextCodepoint(invalid, badOffset);
    ASSERT_TRUE(bad.isErr());
    EXPECT_EQ(badOffset, 1u);

    const std::string truncated = bytesOf({0xE4, 0xB8});
    const auto trunc = decodeUtf8(truncated);
    ASSERT_TRUE(trunc.isErr());
    EXPECT_NE(trunc.error().find("truncated sequence"), std::string::npos) << trunc.error();
}
