#include "bbcore/common/Version.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>

using namespace bbcore::common;

namespace {

// Returns a default-constructed version when parsing fails so a broken
// expectation reports the failure instead of aborting the whole test.
Version Parse(const std::string& text) {
    Version parsed;
    std::string error;
    EXPECT_TRUE(Version::parse(text, parsed, error))
        << "failed to parse '" << text << "': " << error;
    return parsed;
}

bool ParseFails(const std::string& text) {
    Version parsed;
    std::string error;
    return !Version::parse(text, parsed, error);
}

}  // namespace

TEST(VersionTest, ParseValidCore) {
    Version parsed;
    std::string error;
    ASSERT_TRUE(Version::parse("1.2.3", parsed, error)) << error;
    EXPECT_EQ(parsed.major(), std::uint64_t(1));
    EXPECT_EQ(parsed.minor(), std::uint64_t(2));
    EXPECT_EQ(parsed.patch(), std::uint64_t(3));
    EXPECT_EQ(parsed.toString(), "1.2.3");

    ASSERT_TRUE(Version::parse("0.0.0", parsed, error)) << error;
    EXPECT_EQ(parsed.toString(), "0.0.0");

    ASSERT_TRUE(Version::parse("4294967296.1.2", parsed, error)) << error;
    EXPECT_EQ(parsed.major(), std::uint64_t(4294967296ull));
}

TEST(VersionTest, ParseValidPrereleaseAndBuild) {
    EXPECT_EQ(Parse("1.0.0-alpha").toString(), "1.0.0-alpha");
    EXPECT_EQ(Parse("1.0.0-alpha.1").toString(), "1.0.0-alpha.1");
    EXPECT_EQ(Parse("1.0.0-0.3.7").toString(), "1.0.0-0.3.7");
    EXPECT_EQ(Parse("1.0.0-x-y-z.--").toString(), "1.0.0-x-y-z.--");
    EXPECT_EQ(Parse("1.0.0+build.1").toString(), "1.0.0+build.1");
    EXPECT_EQ(Parse("1.0.0-rc.1+build.5").toString(), "1.0.0-rc.1+build.5");
    EXPECT_EQ(Parse("1.0.0+001").toString(), "1.0.0+001");
}

TEST(VersionTest, ParseRejectsInvalidInput) {
    EXPECT_TRUE(ParseFails(""));
    EXPECT_TRUE(ParseFails("1"));
    EXPECT_TRUE(ParseFails("1.2"));
    EXPECT_TRUE(ParseFails("1.2.3.4"));
    EXPECT_TRUE(ParseFails("1..3"));
    EXPECT_TRUE(ParseFails("1.2."));
    EXPECT_TRUE(ParseFails(".1.2"));
    EXPECT_TRUE(ParseFails("a.b.c"));
    EXPECT_TRUE(ParseFails("-1.2.3"));
    EXPECT_TRUE(ParseFails("1.2.3 "));
    EXPECT_TRUE(ParseFails(" 1.2.3"));
    EXPECT_TRUE(ParseFails("1.2.3-"));
    EXPECT_TRUE(ParseFails("1.2.3-alpha..1"));
    EXPECT_TRUE(ParseFails("1.2.3-alpha_1"));
    EXPECT_TRUE(ParseFails("1.2.3+"));
    EXPECT_TRUE(ParseFails("1.2.3+build..1"));
    EXPECT_TRUE(ParseFails("1.2.3+build!"));
    EXPECT_TRUE(ParseFails("1.2.3-01"));
    EXPECT_TRUE(ParseFails("1.2.3-alpha.01"));
}

TEST(VersionTest, ParseRejectsLeadingZeros) {
    EXPECT_TRUE(ParseFails("01.2.3"));
    EXPECT_TRUE(ParseFails("1.02.3"));
    EXPECT_TRUE(ParseFails("1.2.03"));
    EXPECT_TRUE(ParseFails("00.0.0"));
    // "0" itself is a valid numeric segment.
    EXPECT_FALSE(ParseFails("0.1.0"));
}

TEST(VersionTest, ParseRejectsOverflowingSegments) {
    EXPECT_TRUE(ParseFails("18446744073709551616.0.0"));
    EXPECT_TRUE(ParseFails("0.18446744073709551616.0"));
    EXPECT_TRUE(ParseFails("0.0.18446744073709551616"));
    EXPECT_FALSE(ParseFails("18446744073709551615.0.0"));
}

TEST(VersionTest, CompareNumericSegments) {
    EXPECT_LT(Parse("1.2.3"), Parse("1.10.0"));
    EXPECT_LT(Parse("1.9.9"), Parse("2.0.0"));
    EXPECT_LT(Parse("1.2.3"), Parse("1.2.4"));
    EXPECT_GT(Parse("2.0.0"), Parse("1.99.99"));
    EXPECT_EQ(Parse("1.2.3"), Parse("1.2.3"));
    EXPECT_LE(Parse("1.2.3"), Parse("1.2.3"));
    EXPECT_GE(Parse("1.2.3"), Parse("1.2.3"));
    EXPECT_NE(Parse("1.2.3"), Parse("1.2.4"));
}

TEST(VersionTest, ComparePrereleasePrecedence) {
    // The semver 2.0.0 precedence example chain.
    EXPECT_LT(Parse("1.0.0-alpha"), Parse("1.0.0-alpha.1"));
    EXPECT_LT(Parse("1.0.0-alpha.1"), Parse("1.0.0-alpha.beta"));
    EXPECT_LT(Parse("1.0.0-alpha.beta"), Parse("1.0.0-beta"));
    EXPECT_LT(Parse("1.0.0-beta"), Parse("1.0.0-beta.2"));
    EXPECT_LT(Parse("1.0.0-beta.2"), Parse("1.0.0-beta.11"));
    EXPECT_LT(Parse("1.0.0-beta.11"), Parse("1.0.0-rc.1"));
    EXPECT_LT(Parse("1.0.0-rc.1"), Parse("1.0.0"));

    // A prerelease ranks below the release it belongs to.
    EXPECT_GT(Parse("1.0.0"), Parse("1.0.0-alpha"));
    EXPECT_LT(Parse("1.0.0-alpha"), Parse("1.0.0"));
    EXPECT_LT(Parse("1.0.0-alpha"), Parse("1.0.1"));
}

TEST(VersionTest, CompareIgnoresBuildMetadata) {
    EXPECT_EQ(Parse("1.0.0+build.1"), Parse("1.0.0+build.2"));
    EXPECT_EQ(Parse("1.0.0"), Parse("1.0.0+exp.sha.5114f85"));
    EXPECT_LT(Parse("1.0.0+build.1"), Parse("1.0.1"));
    EXPECT_LT(Parse("1.0.0-alpha+build.1"), Parse("1.0.0-alpha.1+build.2"));
}

TEST(VersionTest, ToStringRoundTrips) {
    const char* const kSamples[] = {"0.0.0",
                                    "1.2.3",
                                    "1.0.0-alpha",
                                    "1.0.0-alpha.1",
                                    "1.0.0-0.3.7",
                                    "1.0.0-x-y-z.--",
                                    "1.0.0+build.1",
                                    "1.0.0-rc.1+build.5"};
    for (std::size_t i = 0; i < sizeof(kSamples) / sizeof(kSamples[0]); ++i) {
        const std::string text = kSamples[i];
        EXPECT_EQ(Parse(text).toString(), text);
    }
}
