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

void configureGit(CommandParser& parser) {
    parser.addFlag("--verbose", "-v").help("verbose output");

    CommandParser& clone = parser.addSubcommand("clone", "clone a repository");
    clone.addArgument<int>("--depth", "-d").defaultValue(0).help("shallow depth");
    clone.addFlag("--quiet", "-q").help("quiet output");
    clone.addArgument<std::string>("url").help("repository url");

    CommandParser& commit = parser.addSubcommand("commit", "record changes");
    commit.addArgument<std::string>("--message", "-m").required().help("commit message");
}

} // namespace

TEST(SubcommandTest, ParsesSubcommandArguments) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto parsed = parser.parseArgs(args({"clone", "--depth", "3", "url"}));

    ASSERT_TRUE(parsed.isOk());
    const CommandArgs& values = parsed.value();
    EXPECT_FALSE(values.helpRequested());
    EXPECT_TRUE(values.hasSubcommand());
    EXPECT_EQ(std::string("clone"), values.subcommand());
    EXPECT_EQ(3, values.subArgs().get<int>("depth"));
    EXPECT_TRUE(values.subArgs().isSet("depth"));
    EXPECT_EQ(std::string("url"), values.subArgs().get<std::string>("url"));
    EXPECT_TRUE(values.subArgs().isSet("url"));
    EXPECT_FALSE(values.subArgs().get<bool>("quiet"));
    // Subcommand arguments live in subArgs(), not in the top-level namespace.
    EXPECT_FALSE(values.has("depth"));
    EXPECT_TRUE(values.tryGet<int>("depth").isErr());
}

TEST(SubcommandTest, ParsesSecondSubcommand) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto parsed = parser.parseArgs(args({"commit", "-m", "msg"}));

    ASSERT_TRUE(parsed.isOk());
    const CommandArgs& values = parsed.value();
    EXPECT_TRUE(values.hasSubcommand());
    EXPECT_EQ(std::string("commit"), values.subcommand());
    EXPECT_EQ(std::string("msg"), values.subArgs().get<std::string>("message"));
    EXPECT_TRUE(values.subArgs().isSet("message"));
}

TEST(SubcommandTest, TopLevelOptionsMustPrecedeSubcommand) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto before = parser.parseArgs(args({"--verbose", "clone", "--depth", "2", "url"}));
    ASSERT_TRUE(before.isOk());
    EXPECT_TRUE(before.value().get<bool>("verbose"));
    EXPECT_EQ(std::string("clone"), before.value().subcommand());
    EXPECT_EQ(2, before.value().subArgs().get<int>("depth"));
    EXPECT_FALSE(before.value().subArgs().tryGet<bool>("verbose").isOk());

    // A top-level option placed after the subcommand is not recognized.
    auto after = parser.parseArgs(args({"clone", "--verbose", "url"}));
    ASSERT_TRUE(after.isErr());
    EXPECT_NE(std::string::npos, after.error().find("unknown option"));
    EXPECT_NE(std::string::npos, after.error().find("--verbose"));
}

TEST(SubcommandTest, ReportsUnknownSubcommand) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto parsed = parser.parseArgs(args({"nope"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("unknown subcommand"));
    EXPECT_NE(std::string::npos, parsed.error().find("nope"));
}

TEST(SubcommandTest, ReportsSubcommandErrors) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto badValue = parser.parseArgs(args({"clone", "--depth", "abc", "url"}));
    ASSERT_TRUE(badValue.isErr());
    EXPECT_NE(std::string::npos, badValue.error().find("integer"));

    auto missingRequired = parser.parseArgs(args({"commit"}));
    ASSERT_TRUE(missingRequired.isErr());
    EXPECT_NE(std::string::npos, missingRequired.error().find("--message"));

    auto unknownOption = parser.parseArgs(args({"clone", "--nope", "url"}));
    ASSERT_TRUE(unknownOption.isErr());
    EXPECT_NE(std::string::npos, unknownOption.error().find("unknown option"));
}

TEST(SubcommandTest, HelpListsSubcommands) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    const std::string usage = parser.usage();
    EXPECT_NE(std::string::npos, usage.find("Usage: git"));
    EXPECT_NE(std::string::npos, usage.find("[options]"));
    EXPECT_NE(std::string::npos, usage.find("<command>"));

    const std::string help = parser.help();
    EXPECT_NE(std::string::npos, help.find("Commands:"));
    EXPECT_NE(std::string::npos, help.find("clone"));
    EXPECT_NE(std::string::npos, help.find("clone a repository"));
    EXPECT_NE(std::string::npos, help.find("commit"));
    EXPECT_NE(std::string::npos, help.find("record changes"));

    const std::string cloneHelp = parser.subcommand("clone").help();
    EXPECT_NE(std::string::npos, cloneHelp.find("Usage: git clone"));
    EXPECT_NE(std::string::npos, cloneHelp.find("clone a repository"));
    EXPECT_NE(std::string::npos, cloneHelp.find("--depth <integer>"));
    EXPECT_NE(std::string::npos, cloneHelp.find("<url>"));

    EXPECT_TRUE(parser.hasSubcommands());
    EXPECT_TRUE(parser.findSubcommand("clone") != nullptr);
    EXPECT_TRUE(parser.findSubcommand("missing") == nullptr);
    const CommandParser& constParser = parser;
    EXPECT_TRUE(constParser.findSubcommand("commit") != nullptr);
    EXPECT_TRUE(constParser.findSubcommand("missing") == nullptr);
    EXPECT_THROW(parser.subcommand("missing"), std::invalid_argument);
}

TEST(SubcommandTest, RequestsHelpAtTopLevelAndSubcommand) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto top = parser.parseArgs(args({"--help"}));
    ASSERT_TRUE(top.isOk());
    EXPECT_TRUE(top.value().helpRequested());
    EXPECT_FALSE(top.value().hasSubcommand());
    EXPECT_EQ(std::string(""), top.value().subcommand());
    EXPECT_FALSE(top.value().subArgs().helpRequested());

    auto sub = parser.parseArgs(args({"clone", "--help"}));
    ASSERT_TRUE(sub.isOk());
    EXPECT_TRUE(sub.value().helpRequested());
    EXPECT_TRUE(sub.value().hasSubcommand());
    EXPECT_EQ(std::string("clone"), sub.value().subcommand());
    EXPECT_TRUE(sub.value().subArgs().helpRequested());

    // Top-level `--help` wins even when a subcommand token follows it.
    auto topBefore = parser.parseArgs(args({"--help", "clone"}));
    ASSERT_TRUE(topBefore.isOk());
    EXPECT_TRUE(topBefore.value().helpRequested());
    EXPECT_FALSE(topBefore.value().hasSubcommand());
}

TEST(SubcommandTest, NoSubcommandSelectedWhenNothingIsRequired) {
    CommandParser parser("git", "git-like tool");
    parser.addFlag("--verbose", "-v");
    parser.addSubcommand("clone", "clone a repository");
    parser.addSubcommand("commit", "record changes");

    auto parsed = parser.parseArgs(args({}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_FALSE(parsed.value().helpRequested());
    EXPECT_FALSE(parsed.value().hasSubcommand());
    EXPECT_EQ(std::string(""), parsed.value().subcommand());
    EXPECT_FALSE(parsed.value().get<bool>("verbose"));
    EXPECT_FALSE(parsed.value().subArgs().helpRequested());
    EXPECT_THROW(parsed.value().subArgs().get<int>("depth"), std::invalid_argument);
}

TEST(SubcommandTest, EnforcesTopLevelRequiredArguments) {
    CommandParser parser("git", "git-like tool");
    parser.addArgument<std::string>("--config", "-c").required();
    parser.addSubcommand("clone").addArgument<std::string>("url");

    auto ok = parser.parseArgs(args({"--config", "cfg", "clone", "url"}));
    ASSERT_TRUE(ok.isOk());
    EXPECT_EQ(std::string("cfg"), ok.value().get<std::string>("config"));
    EXPECT_EQ(std::string("clone"), ok.value().subcommand());
    EXPECT_EQ(std::string("url"), ok.value().subArgs().get<std::string>("url"));

    auto missingWithSub = parser.parseArgs(args({"clone", "url"}));
    ASSERT_TRUE(missingWithSub.isErr());
    EXPECT_NE(std::string::npos, missingWithSub.error().find("--config"));

    auto missingEmpty = parser.parseArgs(args({}));
    ASSERT_TRUE(missingEmpty.isErr());
    EXPECT_NE(std::string::npos, missingEmpty.error().find("--config"));
}

TEST(SubcommandTest, RejectsInvalidAndDuplicateSubcommands) {
    CommandParser parser("git");
    parser.addSubcommand("clone");

    EXPECT_THROW(parser.addSubcommand("clone"), std::invalid_argument);
    EXPECT_THROW(parser.addSubcommand(""), std::invalid_argument);
    EXPECT_THROW(parser.addSubcommand("-x"), std::invalid_argument);
    EXPECT_THROW(parser.addSubcommand("--verbose"), std::invalid_argument);
}

TEST(SubcommandTest, TerminatorBeforeSubcommandKeepsPositionalMeaning) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto parsed = parser.parseArgs(args({"--", "clone"}));

    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(std::string::npos, parsed.error().find("unexpected argument"));
}

TEST(SubcommandTest, TerminatorInsideSubcommandIsHandledBySubparser) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto parsed = parser.parseArgs(args({"clone", "--", "--weird-url"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(std::string("clone"), parsed.value().subcommand());
    EXPECT_EQ(std::string("--weird-url"), parsed.value().subArgs().get<std::string>("url"));
}

TEST(SubcommandTest, ResetsSubcommandStateBetweenParses) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);

    auto first = parser.parseArgs(args({"clone", "--depth", "3", "url"}));
    ASSERT_TRUE(first.isOk());
    EXPECT_EQ(3, first.value().subArgs().get<int>("depth"));

    auto second = parser.parseArgs(args({"commit", "-m", "msg"}));
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(std::string("commit"), second.value().subcommand());
    EXPECT_EQ(std::string("msg"), second.value().subArgs().get<std::string>("message"));

    auto third = parser.parseArgs(args({"clone", "url"}));
    ASSERT_TRUE(third.isOk());
    EXPECT_EQ(std::string("clone"), third.value().subcommand());
    EXPECT_EQ(0, third.value().subArgs().get<int>("depth"));
    EXPECT_FALSE(third.value().subArgs().isSet("depth"));
}

TEST(SubcommandTest, SupportsNestedSubcommands) {
    CommandParser parser("git", "git-like tool");
    CommandParser& remote = parser.addSubcommand("remote", "manage remotes");
    CommandParser& add = remote.addSubcommand("add", "add a remote");
    add.addArgument<std::string>("--name", "-n").required();
    add.addArgument<std::string>("url");

    auto parsed = parser.parseArgs(args({"remote", "add", "-n", "origin", "https://example"}));

    ASSERT_TRUE(parsed.isOk());
    EXPECT_EQ(std::string("remote"), parsed.value().subcommand());
    const CommandArgs& remoteArgs = parsed.value().subArgs();
    EXPECT_EQ(std::string("add"), remoteArgs.subcommand());
    EXPECT_EQ(std::string("origin"), remoteArgs.subArgs().get<std::string>("name"));
    EXPECT_EQ(std::string("https://example"), remoteArgs.subArgs().get<std::string>("url"));
}

TEST(SubcommandTest, VersionBubblesFromSubcommand) {
    CommandParser parser("git", "git-like tool");
    configureGit(parser);
    parser.setVersion("1.2.3");

    auto top = parser.parseArgs(args({"--version"}));
    ASSERT_TRUE(top.isOk());
    EXPECT_TRUE(top.value().versionRequested());
    EXPECT_EQ(std::string("1.2.3"), top.value().versionText());
    EXPECT_FALSE(top.value().hasSubcommand());

    auto sub = parser.parseArgs(args({"clone", "--version"}));
    ASSERT_TRUE(sub.isOk());
    EXPECT_TRUE(sub.value().versionRequested());
    EXPECT_EQ(std::string("1.2.3"), sub.value().versionText());
    EXPECT_TRUE(sub.value().hasSubcommand());
    EXPECT_EQ(std::string("clone"), sub.value().subcommand());
    EXPECT_TRUE(sub.value().subArgs().versionRequested());

    // A subcommand registered after setVersion still knows `--version`.
    CommandParser late("git");
    late.setVersion("2.0.0");
    CommandParser& commit = late.addSubcommand("commit", "record changes");
    commit.addArgument<std::string>("--message", "-m").required();

    auto lateSub = late.parseArgs(args({"commit", "--version"}));
    ASSERT_TRUE(lateSub.isOk());
    EXPECT_TRUE(lateSub.value().versionRequested());
    EXPECT_EQ(std::string("2.0.0"), lateSub.value().versionText());
    EXPECT_EQ(std::string("commit"), lateSub.value().subcommand());
}

TEST(SubcommandTest, SubcommandVersionTextIsUsedWhenTopLevelHasNone) {
    CommandParser parser("tool");
    CommandParser& sub = parser.addSubcommand("run", "run something");
    sub.setVersion("9.9.9");

    auto parsed = parser.parseArgs(args({"run", "--version"}));
    ASSERT_TRUE(parsed.isOk());
    EXPECT_TRUE(parsed.value().versionRequested());
    EXPECT_EQ(std::string("9.9.9"), parsed.value().versionText());
    EXPECT_EQ(std::string("run"), parsed.value().subcommand());
}
