#include <bbcore/stdx/SharedStr.hpp>
#include <bbcore/stdx/StringView.hpp>

#include <gtest/gtest.h>

#include <string>
#include <unordered_set>

TEST(SharedStrTest, CopyOwnsText) {
    bbcore::SharedStr text = bbcore::SharedStr::Copy(std::string("hello"));

    EXPECT_EQ(5u, text.size());
    EXPECT_FALSE(text.empty());
    EXPECT_EQ("hello", text.toString());
}

TEST(SharedStrTest, FromLiteral) {
    bbcore::SharedStr text = bbcore::SharedStr::From("literal");

    EXPECT_EQ("literal", text.toString());
}

TEST(SharedStrTest, CloneSharesStorage) {
    bbcore::SharedStr text = bbcore::SharedStr::From("payload");
    bbcore::SharedStr clone = text.clone();

    EXPECT_EQ(text.data(), clone.data());
    EXPECT_EQ(text, clone);
}

TEST(SharedStrTest, SliceSharesStorage) {
    bbcore::SharedStr text = bbcore::SharedStr::From("abcdef");
    bbcore::SharedStr slice = text.slice(2, 3);

    EXPECT_EQ(3u, slice.size());
    EXPECT_EQ(text.data() + 2, slice.data());
    EXPECT_EQ("cde", slice.toString());
}

TEST(SharedStrTest, ComparesAgainstString) {
    bbcore::SharedStr text = bbcore::SharedStr::From("compare");

    EXPECT_EQ(std::string("compare"), text);
    EXPECT_TRUE(text == std::string("compare"));
    EXPECT_TRUE(text != std::string("other"));

    const bbcore::SharedStr empty;
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(std::string(), empty);
}

TEST(SharedStrTest, HashesByContent) {
    bbcore::SharedStr first = bbcore::SharedStr::From("key");
    bbcore::SharedStr second = bbcore::SharedStr::Copy(std::string("ke") + "y");

    std::unordered_set<bbcore::SharedStr, bbcore::SharedStrHash> values;
    values.insert(first);
    values.insert(second);

    EXPECT_EQ(1u, values.size());
    EXPECT_EQ(first, second);
}

TEST(SharedStrTest, OwnedMovesText) {
    std::string source = "owned";
    bbcore::SharedStr text = bbcore::SharedStr::Owned(std::move(source));

    EXPECT_EQ("owned", text.toString());
}

TEST(SharedStrTest, HashMatchesStringViewHash) {
    const std::string text = "shared-hash";
    bbcore::SharedStr shared = bbcore::SharedStr::Copy(text);
    bbcore::StringView view(text);

    EXPECT_EQ(bbcore::StringViewHash()(view), bbcore::SharedStrHash()(shared));

    bbcore::SharedStr slice = bbcore::SharedStr::From("xxshared-hashyy").slice(2, text.size());
    EXPECT_EQ(bbcore::StringViewHash()(view), bbcore::SharedStrHash()(slice));

    EXPECT_EQ(bbcore::StringViewHash()(bbcore::StringView()),
              bbcore::SharedStrHash()(bbcore::SharedStr()));
}

TEST(SharedStrTest, HashDiffersForDifferentContent) {
    bbcore::SharedStr first = bbcore::SharedStr::From("alpha");
    bbcore::SharedStr second = bbcore::SharedStr::From("beta");

    EXPECT_NE(bbcore::SharedStrHash()(first), bbcore::SharedStrHash()(second));
}
