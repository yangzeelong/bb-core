#include <bbcore/cli/CommandParser.hpp>

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace {

using bbcore::CommandArgs;
using bbcore::CommandParser;

std::vector<std::string> args(std::initializer_list<const char*> values) {
    std::vector<std::string> result;
    for (const char* value : values) {
        result.emplace_back(value);
    }
    return result;
}

struct Range {
    int lo;
    int hi;
};

} // namespace

namespace bbcore {

template <>
struct CommandValue<Range> {
    static Result<Range, std::string> parse(const std::string& text) {
        const std::size_t dash = text.find('-');
        if (dash == std::string::npos) {
            return Result<Range, std::string>::Err("expected lo-hi");
        }
        Result<int, std::string> lo = CommandValue<int>::parse(text.substr(0, dash));
        if (lo.isErr()) {
            return Result<Range, std::string>::Err(lo.error());
        }
        Result<int, std::string> hi = CommandValue<int>::parse(text.substr(dash + 1));
        if (hi.isErr()) {
            return Result<Range, std::string>::Err(hi.error());
        }
        Range range;
        range.lo = lo.value();
        range.hi = hi.value();
        return Result<Range, std::string>::Ok(range);
    }

    static std::string toString(const Range& range) {
        return std::to_string(range.lo) + "-" + std::to_string(range.hi);
    }

    static const char* typeName() { return "range"; }
};

} // namespace bbcore

TEST(CommandParserTest, ParsesTypedArgumentsLikePythonArgparse) {
    CommandParser parser("demo", "demo program");
    parser.addArgument<int>("--port", "-p").defaultValue(8080).help("listen port");
    parser.addArgument<std::string>("input").help("input file");
    parser.addFlag("--verbose", "-v").help("verbose output");

    auto parsed = parser.parseArgs(args({"--port", "9090", "-v", "in.txt"}));

    ASSERT_TRUE(parsed.isOk());
    CommandArgs& values = parsed.value();
    EXPECT_FALSE(values.helpRequested());
    EXPECT_EQ(9090, values.get<int>("port"));
    EXPECT_EQ(std::string("in.txt"), values.get<std::string>("input"));
    EXPECT_TRUE(values.get<bool>("verbose"));
    EXPECT_TRUE(values.isSet("port"));
    EXPECT_TRUE(values.isSet("verbose"));
    EXPECT_TRUE(values.has("input"));
}

TEST(CommandParserTest, ParsesLongOptionWithInlineValue) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto parsed = parser.parseArgs(args({"--port=9090"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(9090, parsed.value().get<int>("port"));
}

TEST(CommandParserTest, ParsesShortOptionWithAttachedValue) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto parsed = parser.parseArgs(args({"-p9090"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(9090, parsed.value().get<int>("port"));
}

TEST(CommandParserTest, ParsesShortOptionWithEqualsValue) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto parsed = parser.parseArgs(args({"-p=9090"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(9090, parsed.value().get<int>("port"));
}

TEST(CommandParserTest, ParsesCombinedShortFlags) {
    CommandParser parser("demo");
    parser.addFlag("--verbose", "-v");
    parser.addFlag("--quiet", "-q");

    auto parsed = parser.parseArgs(args({"-vq"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_TRUE(parsed.value().get<bool>("verbose"));
    EXPECT_TRUE(parsed.value().get<bool>("quiet"));
}

TEST(CommandParserTest, UsesDefaultsAndReportsIsSet) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto parsed = parser.parseArgs(args({}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(8080, parsed.value().get<int>("port"));
    EXPECT_FALSE(parsed.value().isSet("port"));
}

TEST(CommandParserTest, ReportsMissingRequiredOption) {
    CommandParser parser("demo");
    parser.addArgument<std::string>("--input", "-i").required();

    auto parsed = parser.parseArgs(args({}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("--input"));
}

TEST(CommandParserTest, ReportsMissingRequiredPositional) {
    CommandParser parser("demo");
    parser.addArgument<std::string>("file").required();

    auto parsed = parser.parseArgs(args({}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("<file>"));
}

TEST(CommandParserTest, ReportsUnknownOption) {
    CommandParser parser("demo");

    auto parsed = parser.parseArgs(args({"--nope"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("unknown option"));
}

TEST(CommandParserTest, ReportsInvalidValue) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(0);

    auto parsed = parser.parseArgs(args({"--port", "abc"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("integer"));
}

TEST(CommandParserTest, TreatsTokensAfterTerminatorAsPositionals) {
    CommandParser parser("demo");
    parser.addArgument<std::string>("value");

    auto parsed = parser.parseArgs(args({"--", "-5"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(std::string("-5"), parsed.value().get<std::string>("value"));
}

TEST(CommandParserTest, AcceptsNegativeNumbersAsOptionValues) {
    CommandParser parser("demo");
    parser.addArgument<int>("--offset", "-o").defaultValue(0);

    auto parsed = parser.parseArgs(args({"--offset", "-5"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(-5, parsed.value().get<int>("offset"));
}

TEST(CommandParserTest, RequestsHelp) {
    CommandParser parser("demo");

    auto parsed = parser.parseArgs(args({"--help"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_TRUE(parsed.value().helpRequested());
}

TEST(CommandParserTest, RequestsVersion) {
    CommandParser parser("demo", "demo program");
    parser.setVersion("1.2.3");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto parsed = parser.parseArgs(args({"--version"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_TRUE(parsed.value().versionRequested());
    EXPECT_FALSE(parsed.value().helpRequested());
    EXPECT_EQ(std::string("1.2.3"), parsed.value().versionText());

    // `--version` short-circuits like `--help`: later tokens are ignored.
    auto shortCircuit = parser.parseArgs(args({"--version", "--bogus"}));
    ASSERT_TRUE(shortCircuit.isOk());
    EXPECT_TRUE(shortCircuit.value().versionRequested());
    EXPECT_EQ(std::string("1.2.3"), shortCircuit.value().versionText());
}

TEST(CommandParserTest, HelpWinsOverVersion) {
    CommandParser parser("demo");
    parser.setVersion("1.2.3");

    auto helpFirst = parser.parseArgs(args({"--help", "--version"}));
    ASSERT_TRUE(helpFirst.isOk());
    EXPECT_TRUE(helpFirst.value().helpRequested());
    EXPECT_FALSE(helpFirst.value().versionRequested());

    auto versionFirst = parser.parseArgs(args({"--version", "--help"}));
    ASSERT_TRUE(versionFirst.isOk());
    EXPECT_TRUE(versionFirst.value().helpRequested());
    EXPECT_FALSE(versionFirst.value().versionRequested());
}

TEST(CommandParserTest, VersionIsUnknownWithoutSetVersion) {
    CommandParser parser("demo");

    auto parsed = parser.parseArgs(args({"--version"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("--version"));
    EXPECT_EQ(std::string::npos, parser.help().find("--version"));
}

TEST(CommandParserTest, HelpListsVersionWhenSet) {
    CommandParser parser("demo");
    parser.setVersion("1.2.3");

    const std::string help = parser.help();
    EXPECT_NE(std::string::npos, help.find("--version"));
    EXPECT_NE(std::string::npos, help.find("show version information and exit"));
}

TEST(CommandParserTest, SetVersionThrowsWhenCustomVersionOptionExists) {
    CommandParser parser("demo");
    parser.addArgument<std::string>("--version").defaultValue("default");
    parser.addSubcommand("sub").setVersion("sub-1.0");

    EXPECT_THROW(parser.setVersion("1.2.3"), std::invalid_argument);

    // The custom `--version` option remains intact and does not trigger the
    // built-in version short-circuit.
    auto parsed = parser.parseArgs(args({"--version", "custom"}));
    ASSERT_TRUE(parsed.isOk());
    EXPECT_FALSE(parsed.value().versionRequested());
    EXPECT_TRUE(parsed.value().versionText().empty());
    EXPECT_EQ(std::string("custom"), parsed.value().get<std::string>("version"));

    // Parent's m_versionText was not polluted by the failed setVersion call, so
    // a subcommand with its own version still reports its own version string.
    auto subVersion = parser.parseArgs(args({"sub", "--version"}));
    ASSERT_TRUE(subVersion.isOk());
    EXPECT_TRUE(subVersion.value().versionRequested());
    EXPECT_EQ(std::string("sub-1.0"), subVersion.value().versionText());
}

TEST(CommandParserTest, SupportsScalarTypes) {
    CommandParser parser("demo");
    parser.addArgument<unsigned>("--count", "-c").defaultValue(0u);
    parser.addArgument<double>("--ratio", "-r").defaultValue(0.5);
    parser.addArgument<bool>("--enabled", "-e").defaultValue(false);
    parser.addArgument<std::string>("--name", "-n").defaultValue(std::string("anon"));

    auto parsed = parser.parseArgs(
        args({"--count", "42", "--ratio", "0.25", "--enabled", "yes", "--name", "bob"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(42u, parsed.value().get<unsigned>("count"));
    EXPECT_DOUBLE_EQ(0.25, parsed.value().get<double>("ratio"));
    EXPECT_TRUE(parsed.value().get<bool>("enabled"));
    EXPECT_EQ(std::string("bob"), parsed.value().get<std::string>("name"));
}

TEST(CommandParserTest, SupportsListArguments) {
    CommandParser parser("demo");
    parser.addArgument<std::vector<int>>("--ids").defaultValue(std::vector<int>());

    auto parsed = parser.parseArgs(args({"--ids", "1, 2, 3"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(std::vector<int>({1, 2, 3}), parsed.value().get<std::vector<int>>("ids"));
}

TEST(CommandParserTest, SupportsCustomTypes) {
    CommandParser parser("demo");
    parser.addArgument<Range>("--range").defaultValue(Range{0, 0});

    auto parsed = parser.parseArgs(args({"--range", "1-5"}));

    ASSERT_TRUE(parsed.isOk());
    Range range = parsed.value().get<Range>("range");
    EXPECT_EQ(1, range.lo);
    EXPECT_EQ(5, range.hi);
}

TEST(CommandParserTest, RejectsDuplicateNames) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(0);

    EXPECT_THROW(parser.addArgument<int>("--port", "-q").defaultValue(0), std::invalid_argument);
    EXPECT_THROW(parser.addArgument<int>("--other", "-p").defaultValue(0), std::invalid_argument);
}

TEST(CommandParserTest, RejectsInvalidNames) {
    CommandParser parser("demo");

    EXPECT_THROW(parser.addArgument<int>("--port", "input").defaultValue(0),
                 std::invalid_argument);
    EXPECT_THROW(parser.addFlag("input"), std::invalid_argument);
    EXPECT_THROW(parser.addArgument<int>("--").defaultValue(0), std::invalid_argument);
}

TEST(CommandParserTest, RendersUsageAndHelp) {
    CommandParser parser("demo", "demo description");
    parser.addFlag("--verbose", "-v").help("verbose output");
    parser.addArgument<int>("--port", "-p").defaultValue(8080).help("listen port");
    parser.addArgument<std::string>("input").help("input file");

    const std::string usage = parser.usage();
    EXPECT_NE(std::string::npos, usage.find("Usage: demo"));
    EXPECT_NE(std::string::npos, usage.find("[options]"));
    EXPECT_NE(std::string::npos, usage.find("<input>"));

    const std::string help = parser.help();
    EXPECT_NE(std::string::npos, help.find("demo description"));
    EXPECT_NE(std::string::npos, help.find("--verbose"));
    EXPECT_NE(std::string::npos, help.find("--port <integer>"));
    EXPECT_NE(std::string::npos, help.find("(default: 8080)"));
    EXPECT_NE(std::string::npos, help.find("--help"));
    EXPECT_NE(std::string::npos, help.find("Arguments:"));
}

TEST(CommandParserTest, ResetsBetweenParses) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto first = parser.parseArgs(args({"--port", "9090"}));
    ASSERT_TRUE(first.isOk());
    EXPECT_EQ(9090, first.value().get<int>("port"));

    auto second = parser.parseArgs(args({}));
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(8080, second.value().get<int>("port"));
    EXPECT_FALSE(second.value().isSet("port"));
}

TEST(CommandParserTest, ReportsMissingOptionValue) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(0);

    auto parsed = parser.parseArgs(args({"--port"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("requires a value"));
}

TEST(CommandParserTest, RejectsValueForFlag) {
    CommandParser parser("demo");
    parser.addFlag("--verbose", "-v");

    auto parsed = parser.parseArgs(args({"--verbose=1"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("does not take a value"));
}

TEST(CommandParserTest, ReportsUnexpectedArgument) {
    CommandParser parser("demo");

    auto parsed = parser.parseArgs(args({"extra"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("unexpected argument"));
}

TEST(CommandParserTest, SupportsOptionalPositional) {
    CommandParser parser("demo");
    parser.addArgument<std::string>("output").defaultValue(std::string("out.txt"));

    auto parsed = parser.parseArgs(args({}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(std::string("out.txt"), parsed.value().get<std::string>("output"));
    EXPECT_FALSE(parsed.value().isSet("output"));
}

TEST(CommandParserTest, ParsesArgvStyleInput) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(0);

    const char* argv[] = {"demo", "--port", "9090"};
    auto parsed = parser.parseArgs(3, argv);

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(9090, parsed.value().get<int>("port"));
}

TEST(CommandParserTest, RejectsInvalidBoolean) {
    CommandParser parser("demo");
    parser.addArgument<bool>("--enabled", "-e").defaultValue(false);

    auto parsed = parser.parseArgs(args({"--enabled", "maybe"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("boolean"));
}

TEST(CommandParserTest, RejectsNegativeUnsigned) {
    CommandParser parser("demo");
    parser.addArgument<unsigned>("--count", "-c").defaultValue(0u);

    auto parsed = parser.parseArgs(args({"--count", "-1"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("non-negative"));
}

TEST(CommandParserTest, RejectsOutOfRangeInteger) {
    CommandParser parser("demo");
    parser.addArgument<short>("--small", "-s").defaultValue(0);

    auto parsed = parser.parseArgs(args({"--small", "70000"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("out of range"));
}

TEST(CommandArgsTest, GetThrowsOnMissingOrWrongType) {
    CommandParser parser("demo");
    parser.addArgument<int>("--port", "-p").defaultValue(8080);

    auto parsed = parser.parseArgs(args({}));
    ASSERT_TRUE(parsed.isOk());

    EXPECT_THROW(parsed.value().get<int>("missing"), std::invalid_argument);
    EXPECT_THROW(parsed.value().get<std::string>("port"), std::invalid_argument);
    EXPECT_TRUE(parsed.value().tryGet<int>("missing").isErr());
    EXPECT_TRUE(parsed.value().tryGet<std::string>("port").isErr());
    EXPECT_EQ(8080, parsed.value().tryGet<int>("port").value());
}

TEST(CommandValueTest, ParsesIntegers) {
    EXPECT_EQ(42, bbcore::CommandValue<int>::parse("42").value());
    EXPECT_TRUE(bbcore::CommandValue<int>::parse("4x").isErr());
    EXPECT_TRUE(bbcore::CommandValue<int>::parse("").isErr());
    EXPECT_TRUE(bbcore::CommandValue<int>::parse(" 4").isErr());
}

TEST(CommandValueTest, ParsesFloatingPoint) {
    EXPECT_DOUBLE_EQ(1.5, bbcore::CommandValue<double>::parse("1.5").value());
    EXPECT_TRUE(bbcore::CommandValue<double>::parse("1.5x").isErr());
}

TEST(CommandValueTest, ParsesBooleans) {
    EXPECT_TRUE(bbcore::CommandValue<bool>::parse("TRUE").value());
    EXPECT_FALSE(bbcore::CommandValue<bool>::parse("off").value());
    EXPECT_TRUE(bbcore::CommandValue<bool>::parse("maybe").isErr());
}

TEST(CommandValueTest, ParsesLists) {
    auto values = bbcore::CommandValue<std::vector<int>>::parse("1, 2,3");

    ASSERT_TRUE(values.isOk());
    ASSERT_EQ(3u, values.value().size());
    EXPECT_EQ(2, values.value()[1]);
}
