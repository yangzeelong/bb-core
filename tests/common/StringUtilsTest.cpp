#include "bbcore/common/StringUtils.hpp"

#include <gtest/gtest.h>

#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "bbcore/collections/HashMap.hpp"

using namespace bbcore::common;

TEST(StringUtilsTest, CaseAndTrim) {
    EXPECT_EQ(toLower("HeLLo"), "hello");
    EXPECT_EQ(toUpper("HeLLo"), "HELLO");
    EXPECT_EQ(trim("  hi \t\n"), "hi");
    EXPECT_EQ(trimStart("  hi  "), "hi  ");
    EXPECT_EQ(trimEnd("  hi  "), "  hi");
    EXPECT_TRUE(trim(" \t").empty());
    EXPECT_TRUE(equalsIgnoreCase("AbC", "aBc"));
    EXPECT_FALSE(equalsIgnoreCase("abc", "abcd"));
    EXPECT_FALSE(equalsIgnoreCase("abc", "abd"));
}

TEST(StringUtilsTest, PrefixSuffixContains) {
    EXPECT_TRUE(startsWith("bbcore", "bb"));
    EXPECT_TRUE(startsWith("bb", "bb"));
    EXPECT_FALSE(startsWith("bb", "bbcore"));
    EXPECT_TRUE(endsWith("bbcore.hpp", ".hpp"));
    EXPECT_FALSE(endsWith("bb", "bbcore"));
    EXPECT_TRUE(contains("bbcore", "cor"));
    EXPECT_FALSE(contains("bbcore", "xyz"));
    EXPECT_TRUE(contains("abc", ""));
}

TEST(StringUtilsTest, ReplaceAll) {
    EXPECT_EQ(replaceAll("a-b-c", "-", "::"), "a::b::c");
    EXPECT_EQ(replaceAll("aaa", "aa", "b"), "ba");
    EXPECT_EQ(replaceAll("abc", "", "x"), "abc");
    EXPECT_EQ(replaceAll("abc", "z", "x"), "abc");
    EXPECT_EQ(replaceAll("a.b", ".", ""), "ab");
}

TEST(StringUtilsTest, SplitAndJoin) {
    const std::vector<std::string> csv = split("a,b,c", ',');
    ASSERT_EQ(csv.size(), 3u);
    EXPECT_EQ(csv[0], "a");
    EXPECT_EQ(csv[1], "b");
    EXPECT_EQ(csv[2], "c");

    const std::vector<std::string> trailing = split("a,b,", ',');
    ASSERT_EQ(trailing.size(), 3u);
    EXPECT_EQ(trailing[2], "");

    const std::vector<std::string> emptyInput = split("", ',');
    ASSERT_EQ(emptyInput.size(), 1u);
    EXPECT_EQ(emptyInput[0], "");

    const std::vector<std::string> multi = split("one::two::three", "::");
    ASSERT_EQ(multi.size(), 3u);
    EXPECT_EQ(multi[1], "two");

    const std::vector<std::string> noDelimiter = split("abc", "::");
    ASSERT_EQ(noDelimiter.size(), 1u);
    EXPECT_EQ(noDelimiter[0], "abc");

    const std::vector<std::string> emptyDelimiter = split("abc", "");
    ASSERT_EQ(emptyDelimiter.size(), 1u);
    EXPECT_EQ(emptyDelimiter[0], "abc");

    EXPECT_EQ(join(csv, "::"), "a::b::c");
    EXPECT_EQ(join(std::vector<std::string>(), ","), "");
    EXPECT_EQ(join(std::vector<std::string>(1, "only"), ","), "only");
}

TEST(StringUtilsTest, ParseBool) {
    bool value = false;
    std::string error;
    EXPECT_TRUE(parseBool("true", value, error));
    EXPECT_TRUE(value);
    EXPECT_TRUE(parseBool(" YES ", value, error));
    EXPECT_TRUE(value);
    EXPECT_TRUE(parseBool("1", value, error));
    EXPECT_TRUE(value);
    EXPECT_TRUE(parseBool("on", value, error));
    EXPECT_TRUE(value);

    EXPECT_TRUE(parseBool("FALSE", value, error));
    EXPECT_FALSE(value);
    EXPECT_TRUE(parseBool("0", value, error));
    EXPECT_FALSE(value);
    EXPECT_TRUE(parseBool("No", value, error));
    EXPECT_FALSE(value);
    EXPECT_TRUE(parseBool("off", value, error));
    EXPECT_FALSE(value);

    EXPECT_FALSE(parseBool("maybe", value, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(parseBool("", value, error));
}

TEST(StringUtilsTest, ParseFloat) {
    double d = 0.0;
    std::string error;
    EXPECT_TRUE(parseFloat("3.5", d, error));
    EXPECT_DOUBLE_EQ(d, 3.5);
    EXPECT_TRUE(parseFloat("-1e3", d, error));
    EXPECT_DOUBLE_EQ(d, -1000.0);

    float f = 0.0f;
    EXPECT_TRUE(parseFloat("2.25", f, error));
    EXPECT_FLOAT_EQ(f, 2.25f);

    EXPECT_FALSE(parseFloat("1.0x", d, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(parseFloat("nan", d, error));
    EXPECT_FALSE(parseFloat("inf", d, error));
    EXPECT_FALSE(parseFloat("1e40", f, error));
    EXPECT_FALSE(parseFloat("", d, error));
}

TEST(StringUtilsTest, ParseFloatRangeAndLocale) {
    double d = 0.0;
    float f = 0.0f;
    long double ld = 0.0L;
    std::string error;

    // Type-correct parsing: long double values keep long double range.
    EXPECT_TRUE(parseFloat("1.5", ld, error));
    EXPECT_EQ(1.5L, ld);

    // float overflow and underflow are rejected.
    EXPECT_FALSE(parseFloat("1e39", f, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(parseFloat("1e-50", f, error));
    EXPECT_FALSE(error.empty());

    // double overflow is rejected.
    EXPECT_FALSE(parseFloat("1e400", d, error));
    EXPECT_FALSE(error.empty());

    // Surrounding whitespace is rejected rather than skipped.
    EXPECT_FALSE(parseFloat(" 1.5", d, error));
    EXPECT_FALSE(parseFloat("1.5 ", d, error));
    EXPECT_FALSE(parseFloat("1.5\t", d, error));
    EXPECT_FALSE(error.empty());

    // Non-finite spellings are always rejected.
    EXPECT_FALSE(parseFloat("nan", d, error));
    EXPECT_FALSE(parseFloat("inf", d, error));
    EXPECT_FALSE(parseFloat("-inf", d, error));
    EXPECT_FALSE(error.empty());

    // On platforms whose long double is wider than double, 1e400 must parse.
    // The value goes through a variable so MSVC does not report C4127 for a
    // constant conditional on platforms where long double == double.
    const bool wideLongDouble = (std::numeric_limits<long double>::max_exponent10) >= 400;
    if (wideLongDouble) {
        EXPECT_TRUE(parseFloat("1e400", ld, error));
        EXPECT_GT(ld, static_cast<long double>((std::numeric_limits<double>::max)()));
    }
    const std::string longDoubleOverflow =
        "1e" + std::to_string((std::numeric_limits<long double>::max_exponent10) + 10);
    EXPECT_FALSE(parseFloat(longDoubleOverflow, ld, error));
    EXPECT_FALSE(error.empty());
}

TEST(StringUtilsTest, ParseFloatFormattingUsesClassicLocale) {
    EXPECT_EQ(floatToText(3.5), "3.5");
    EXPECT_EQ(floatToText(1.5f), "1.5");
}

TEST(StringUtilsTest, IntegerParser) {
    int signedValue = 0;
    std::string error;
    EXPECT_TRUE(IntegerParser<int>::parse("-42", signedValue, error));
    EXPECT_EQ(signedValue, -42);

    unsigned int unsignedValue = 0;
    EXPECT_TRUE(IntegerParser<unsigned int>::parse("42", unsignedValue, error));
    EXPECT_EQ(unsignedValue, 42u);
    EXPECT_FALSE(IntegerParser<unsigned int>::parse("-1", unsignedValue, error));
    EXPECT_FALSE(IntegerParser<int>::parse("abc", signedValue, error));
    // Surrounding whitespace is rejected; trim() first when it is acceptable.
    EXPECT_FALSE(IntegerParser<int>::parse(" 42", signedValue, error));
    EXPECT_FALSE(IntegerParser<int>::parse("42 ", signedValue, error));
    EXPECT_TRUE(IntegerParser<int>::parse(trim(" 42 "), signedValue, error));
    EXPECT_EQ(signedValue, 42);
}

TEST(StringUtilsTest, IntegerParserRejectsLeadingWhitespaceAndUnsignedSigns) {
    int signedValue = 0;
    std::string error;
    EXPECT_FALSE(IntegerParser<int>::parse(" 1", signedValue, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(IntegerParser<int>::parse("1 ", signedValue, error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(IntegerParser<int>::parse("+5", signedValue, error));
    EXPECT_EQ(5, signedValue);

    unsigned long long unsignedValue = 0;
    EXPECT_FALSE(
        IntegerParser<unsigned long long>::parse(" -1", unsignedValue, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(
        IntegerParser<unsigned long long>::parse(" -0", unsignedValue, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(
        IntegerParser<unsigned long long>::parse("-1", unsignedValue, error));

    EXPECT_TRUE(IntegerParser<unsigned long long>::parse(
        "18446744073709551615", unsignedValue, error));
    EXPECT_EQ((std::numeric_limits<unsigned long long>::max)(), unsignedValue);
    EXPECT_FALSE(IntegerParser<unsigned long long>::parse(
        "18446744073709551616", unsignedValue, error));
    EXPECT_FALSE(error.empty());

    unsigned int smallUnsigned = 0;
    EXPECT_FALSE(IntegerParser<unsigned int>::parse(" 42", smallUnsigned, error));
    EXPECT_FALSE(IntegerParser<unsigned int>::parse(" -0", smallUnsigned, error));
}

TEST(StringUtilsTest, FormatByteSizeBinary) {
    EXPECT_EQ(formatByteSize(0), "0 B");
    EXPECT_EQ(formatByteSize(1), "1 B");
    EXPECT_EQ(formatByteSize(512), "512 B");
    EXPECT_EQ(formatByteSize(1023), "1023 B");
    EXPECT_EQ(formatByteSize(1024), "1.0 KiB");
    EXPECT_EQ(formatByteSize(1536), "1.5 KiB");
    EXPECT_EQ(formatByteSize(1048576), "1.0 MiB");
    EXPECT_EQ(formatByteSize(1000000000), "953.7 MiB");
    EXPECT_EQ(formatByteSize(1099511627776ull), "1.0 TiB");
    EXPECT_EQ(formatByteSize(1125899906842624ull), "1.0 PiB");
}

TEST(StringUtilsTest, FormatByteSizeDecimal) {
    EXPECT_EQ(formatByteSize(0, false), "0 B");
    EXPECT_EQ(formatByteSize(512, false), "512 B");
    EXPECT_EQ(formatByteSize(999, false), "999 B");
    EXPECT_EQ(formatByteSize(1000, false), "1.0 KB");
    EXPECT_EQ(formatByteSize(1500, false), "1.5 KB");
    EXPECT_EQ(formatByteSize(1000000, false), "1.0 MB");
    EXPECT_EQ(formatByteSize(1000000000, false), "1.0 GB");
    EXPECT_EQ(formatByteSize(1000000000000ull, false), "1.0 TB");
    EXPECT_EQ(formatByteSize(1000000000000000ull, false), "1.0 PB");
}

TEST(StringUtilsTest, CaseInsensitiveFunctors) {
    const CaseInsensitiveEqual equal;
    EXPECT_TRUE(equal("AbC", "aBc"));
    EXPECT_TRUE(equal("", ""));
    EXPECT_FALSE(equal("abc", "abd"));
    EXPECT_FALSE(equal("abc", "abcd"));

    const CaseInsensitiveHash hash;
    EXPECT_EQ(hash("Host"), hash("host"));
    EXPECT_EQ(hash("HOST"), hash("hOsT"));
    EXPECT_EQ(hash("Host"), hash(toLower("Host")));
    EXPECT_NE(hash("Host"), hash("Post"));

    // Both the functor and equalsIgnoreCase must agree with the explicit
    // expectations (comparing them to each other would be tautological).
    const std::string pairs[][2] = {{"AbC", "aBc"}, {"abc", "abd"}, {"", ""}, {"X", "x"}};
    const bool expected[] = {true, false, true, true};
    for (std::size_t index = 0; index < 4; ++index) {
        EXPECT_EQ(expected[index], equal(pairs[index][0], pairs[index][1]));
        EXPECT_EQ(expected[index], equalsIgnoreCase(pairs[index][0], pairs[index][1]));
    }

    // Long strings (> 32 bytes, exceeding SSO) must compare and hash consistently.
    const std::string longMixed =
        "X-Custom-Application-Header-Name-Longer-Than-Thirty-Two-Bytes-0123456789";
    const std::string longLower =
        "x-custom-application-header-name-longer-than-thirty-two-bytes-0123456789";
    const std::string longUpper =
        "X-CUSTOM-APPLICATION-HEADER-NAME-LONGER-THAN-THIRTY-TWO-BYTES-0123456789";
    const std::string longDifferent =
        "x-custom-application-header-name-longer-than-thirty-two-bytes-0123456780";
    EXPECT_TRUE(equal(longMixed, longLower));
    EXPECT_TRUE(equal(longMixed, longUpper));
    EXPECT_FALSE(equal(longMixed, longDifferent));
    EXPECT_EQ(hash(longMixed), hash(longLower));
    EXPECT_EQ(hash(longMixed), hash(longUpper));

    // Non-ASCII bytes (0x80..0xFF) are never case-folded by the ASCII-only functors.
    const std::string nonAsciiA = std::string("AbC") + static_cast<char>(0xC0) +
                                  static_cast<char>(0x80) + static_cast<char>(0xFF);
    const std::string nonAsciiB = std::string("aBc") + static_cast<char>(0xC0) +
                                  static_cast<char>(0x80) + static_cast<char>(0xFF);
    const std::string nonAsciiC = std::string("aBc") + static_cast<char>(0xE0) +
                                  static_cast<char>(0x80) + static_cast<char>(0xFF);
    EXPECT_TRUE(equal(nonAsciiA, nonAsciiB));
    EXPECT_EQ(hash(nonAsciiA), hash(nonAsciiB));
    EXPECT_FALSE(equal(nonAsciiA, nonAsciiC));
}

TEST(StringUtilsTest, CaseInsensitiveHashMapKeys) {
    bbcore::HashMap<std::string, int, CaseInsensitiveHash, CaseInsensitiveEqual> headers;
    EXPECT_TRUE(headers.insert("Host", 1));
    EXPECT_EQ(headers.size(), 1u);
    EXPECT_TRUE(headers.contains("host"));
    EXPECT_TRUE(headers.contains("HOST"));
    EXPECT_EQ(1, headers.at("hOsT"));

    // A case variant updates the existing entry instead of adding a new one.
    headers["host"] = 2;
    EXPECT_EQ(headers.size(), 1u);
    EXPECT_EQ(2, headers.at("Host"));
    EXPECT_FALSE(headers.contains("hostname"));
}
