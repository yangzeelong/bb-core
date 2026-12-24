#include "bbcore/encoding/Url.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace bbcore::encoding;

TEST(UrlTest, PercentEncodePreservesUnreservedCharacters) {
    EXPECT_EQ(urlEncode("AZaz09-._~"), "AZaz09-._~");
    EXPECT_EQ(urlEncode("hello world"), "hello%20world");
    EXPECT_EQ(urlEncode("a/b?c=d&e"), "a%2Fb%3Fc%3Dd%26e");
    EXPECT_EQ(urlEncode("\xE6\xB5\x8B\xE8\xAF\x95"), "%E6%B5%8B%E8%AF%95");
    EXPECT_EQ(urlEncode(""), "");

    EXPECT_EQ(formEncode("hello world+plus"), "hello+world%2Bplus");
    EXPECT_EQ(formEncode("a/b"), "a%2Fb");
}

TEST(UrlTest, PercentDecodeRoundTripAndEscapes) {
    EXPECT_EQ(urlDecode("hello%20world").value(), "hello world");
    EXPECT_EQ(urlDecode("a%2fb").value(), "a/b");
    EXPECT_EQ(urlDecode("a+b").value(), "a+b");
    EXPECT_EQ(formDecode("a+b%2Bc").value(), "a b+c");
    EXPECT_EQ(urlDecode("").value(), "");

    const std::string original = "a/b?c=d&e \xE6\xB5\x8B\xE8\xAF\x95";
    EXPECT_EQ(urlDecode(urlEncode(original)).value(), original);
    EXPECT_EQ(formDecode(formEncode(original)).value(), original);

    EXPECT_TRUE(urlDecode("%").isErr());
    EXPECT_TRUE(urlDecode("%2").isErr());
    EXPECT_TRUE(urlDecode("%zz").isErr());
    EXPECT_TRUE(urlDecode("ok%4G").isErr());
    EXPECT_TRUE(formDecode("%").isErr());
}

TEST(UrlTest, ParsesQueryStringsWithDuplicatesAndFlags) {
    auto parsed = parseQuery("?a=1&b=two%20words&flag&empty=&x=b=c&a=3&q=hello+world");
    ASSERT_TRUE(parsed.isOk()) << parsed.error();
    const std::vector<QueryParam>& params = parsed.value();
    ASSERT_EQ(params.size(), 7u);

    EXPECT_EQ(params[0].key, "a");
    EXPECT_EQ(params[0].value, "1");
    EXPECT_TRUE(params[0].hasValue);

    EXPECT_EQ(params[1].key, "b");
    EXPECT_EQ(params[1].value, "two words");
    EXPECT_TRUE(params[1].hasValue);

    EXPECT_EQ(params[2].key, "flag");
    EXPECT_EQ(params[2].value, "");
    EXPECT_FALSE(params[2].hasValue);

    EXPECT_EQ(params[3].key, "empty");
    EXPECT_EQ(params[3].value, "");
    EXPECT_TRUE(params[3].hasValue);

    EXPECT_EQ(params[4].key, "x");
    EXPECT_EQ(params[4].value, "b=c");
    EXPECT_TRUE(params[4].hasValue);

    EXPECT_EQ(params[5].key, "a");
    EXPECT_EQ(params[5].value, "3");

    EXPECT_EQ(params[6].key, "q");
    EXPECT_EQ(params[6].value, "hello world");
}

TEST(UrlTest, ParsesEmptySegmentsAndMissingLeadingQuestionMark) {
    const auto plain = parseQuery("a=1&&b=2&");
    ASSERT_TRUE(plain.isOk()) << plain.error();
    ASSERT_EQ(plain.value().size(), 2u);
    EXPECT_EQ(plain.value()[0].key, "a");
    EXPECT_EQ(plain.value()[1].key, "b");

    const auto empty = parseQuery("");
    ASSERT_TRUE(empty.isOk());
    EXPECT_TRUE(empty.value().empty());

    const auto onlyQuestion = parseQuery("?");
    ASSERT_TRUE(onlyQuestion.isOk());
    EXPECT_TRUE(onlyQuestion.value().empty());

    const auto encodedKey = parseQuery("na%20me=value%2B1");
    ASSERT_TRUE(encodedKey.isOk()) << encodedKey.error();
    ASSERT_EQ(encodedKey.value().size(), 1u);
    EXPECT_EQ(encodedKey.value()[0].key, "na me");
    EXPECT_EQ(encodedKey.value()[0].value, "value+1");
}

TEST(UrlTest, RejectsMalformedQueryEscapes) {
    const auto badKey = parseQuery("bad%2=1");
    ASSERT_TRUE(badKey.isErr());
    EXPECT_NE(badKey.error().find("query key"), std::string::npos) << badKey.error();

    const auto badValue = parseQuery("a=%ZZ");
    ASSERT_TRUE(badValue.isErr());
    EXPECT_NE(badValue.error().find("query value"), std::string::npos) << badValue.error();
}
