#include <bbcore/cli/CommandParser.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace {

using bbcore::CommandArgs;
using bbcore::CommandParser;
using bbcore::CompletionShell;

std::vector<std::string> args(std::initializer_list<const char*> values) {
    std::vector<std::string> result;
    for (const char* value : values) {
        result.emplace_back(value);
    }
    return result;
}

class ScopedEnvVar {
public:
    ScopedEnvVar(const char* name, const char* value) : m_name(name) { set(value); }

    ~ScopedEnvVar() {
#ifdef _WIN32
        (void)::_putenv_s(m_name.c_str(), "");
#else
        (void)::unsetenv(m_name.c_str());
#endif
    }

    void set(const char* value) {
#ifdef _WIN32
        (void)::_putenv_s(m_name.c_str(), value);
#else
        (void)::setenv(m_name.c_str(), value, 1);
#endif
    }

    void clear() {
#ifdef _WIN32
        (void)::_putenv_s(m_name.c_str(), "");
#else
        (void)::unsetenv(m_name.c_str());
#endif
    }

private:
    std::string m_name;
};

} // namespace

TEST(CommandGroupsTest, MutuallyExclusiveGroupRejectsMultipleOptions) {
    CommandParser parser("tool", "test tool");
    CommandParser::CommandGroup& format =
        parser.addMutuallyExclusiveGroup("format", "choose one output format").required();
    format.addFlag("--json", "-j").help("json output");
    format.addFlag("--yaml", "-y").help("yaml output");
    parser.addArgument<std::string>("--name", "-n").defaultValue("default");

    const auto both = parser.parseArgs(args({"--json", "--yaml"}));
    ASSERT_TRUE(both.isErr());
    EXPECT_NE(both.error().find("group 'format'"), std::string::npos) << both.error();
    EXPECT_NE(both.error().find("--json, --yaml"), std::string::npos) << both.error();
    EXPECT_NE(both.error().find("mutually exclusive"), std::string::npos) << both.error();

    const auto none = parser.parseArgs(args({}));
    ASSERT_TRUE(none.isErr());
    EXPECT_NE(none.error().find("one of --json, --yaml is required"), std::string::npos)
        << none.error();

    const auto one = parser.parseArgs(args({"--json"}));
    ASSERT_TRUE(one.isOk()) << one.error();
    EXPECT_TRUE(one.value().get<bool>("json"));
    EXPECT_FALSE(one.value().get<bool>("yaml"));
    EXPECT_TRUE(one.value().isSet("json"));
    EXPECT_FALSE(one.value().isSet("yaml"));
}

TEST(CommandGroupsTest, OptionalMutuallyExclusiveGroupAllowsNone) {
    CommandParser parser("tool");
    CommandParser::CommandGroup& mode = parser.addMutuallyExclusiveGroup();
    mode.addArgument<std::string>("--local", "-l").defaultValue("");
    mode.addArgument<std::string>("--remote", "-r").defaultValue("");

    const auto none = parser.parseArgs(args({}));
    ASSERT_TRUE(none.isOk()) << none.error();
    EXPECT_EQ(none.value().get<std::string>("local"), "");

    const auto both = parser.parseArgs(args({"--local", "a", "--remote", "b"}));
    ASSERT_TRUE(both.isErr());
    EXPECT_NE(both.error().find("--local, --remote"), std::string::npos) << both.error();

    const auto only = parser.parseArgs(args({"--remote", "b"}));
    ASSERT_TRUE(only.isOk()) << only.error();
    EXPECT_EQ(only.value().get<std::string>("remote"), "b");
}

TEST(CommandGroupsTest, EnvFalseFlagDoesNotCountAsSelected) {
    ScopedEnvVar env("BBCORE_TEST_CLI_JSON", "false");
    CommandParser parser("tool");
    CommandParser::CommandGroup& format =
        parser.addMutuallyExclusiveGroup("format", "choose one output format").required();
    format.addFlag("--json", "-j").env("BBCORE_TEST_CLI_JSON");
    format.addFlag("--yaml", "-y");

    // The env fallback sets the flag to false: it is set but not selected, so
    // it must not conflict with --yaml.
    const auto yamlOnly = parser.parseArgs(args({"--yaml"}));
    ASSERT_TRUE(yamlOnly.isOk()) << yamlOnly.error();
    EXPECT_FALSE(yamlOnly.value().get<bool>("json"));
    EXPECT_TRUE(yamlOnly.value().get<bool>("yaml"));

    // A false flag does not satisfy a required group either.
    const auto none = parser.parseArgs(args({}));
    ASSERT_TRUE(none.isErr());
    EXPECT_NE(none.error().find("one of --json, --yaml is required"), std::string::npos)
        << none.error();

    // A true flag plus --yaml is a genuine conflict.
    env.set("true");
    const auto both = parser.parseArgs(args({"--yaml"}));
    ASSERT_TRUE(both.isErr());
    EXPECT_NE(both.error().find("--json, --yaml"), std::string::npos) << both.error();
    EXPECT_NE(both.error().find("mutually exclusive"), std::string::npos) << both.error();
}

TEST(CommandGroupsTest, ArgumentGroupOrganizesHelpAndAllowsMultiple) {
    CommandParser parser("server", "server tool");
    parser.addFlag("--debug", "-d").help("debug mode");
    CommandParser::CommandGroup& network =
        parser.addArgumentGroup("network", "network related options");
    network.addArgument<int>("--port", "-p").defaultValue(8080).help("listen port");
    network.addArgument<std::string>("--host").defaultValue("127.0.0.1").help("bind host");

    auto parsed = parser.parseArgs(args({"--port", "9000", "--host", "0.0.0.0"}));
    ASSERT_TRUE(parsed.isOk()) << parsed.error();
    EXPECT_EQ(parsed.value().get<int>("port"), 9000);
    EXPECT_EQ(parsed.value().get<std::string>("host"), "0.0.0.0");

    const std::string text = parser.help();
    EXPECT_NE(text.find("network:\nnetwork related options\n"), std::string::npos) << text;
    EXPECT_NE(text.find("--port"), std::string::npos);
    EXPECT_NE(text.find("--host"), std::string::npos);
    EXPECT_NE(text.find("Options:\n"), std::string::npos);
    EXPECT_NE(text.find("--debug"), std::string::npos);

    EXPECT_THROW(network.required(), std::invalid_argument);
}

TEST(CommandGroupsTest, MutuallyExclusiveHelpMentionsConstraints) {
    CommandParser parser("tool");
    CommandParser::CommandGroup& format = parser.addMutuallyExclusiveGroup("format").required();
    format.addFlag("--json", "-j").help("json output");

    const std::string text = parser.help();
    EXPECT_NE(text.find("format (mutually exclusive) (one required):"), std::string::npos)
        << text;
}

TEST(CommandGroupsTest, PositionalCannotJoinGroup) {
    CommandParser parser("tool");
    parser.addArgument<std::string>("--name", "-n").defaultValue("x");
    CommandParser::CommandGroup& group = parser.addArgumentGroup("group");

    EXPECT_THROW(group.addArgument<std::string>("input"), std::invalid_argument);

    // The failed registration must not leave the positional behind.
    auto parsed = parser.parseArgs(args({"--name", "ok"}));
    ASSERT_TRUE(parsed.isOk()) << parsed.error();
    EXPECT_EQ(parsed.value().get<std::string>("name"), "ok");
    // The stray positional is gone, so an extra token is rejected.
    EXPECT_TRUE(parser.parseArgs(args({"--name", "ok", "surplus"})).isErr());
}

TEST(CommandFallbackTest, EnvProvidesValueWhenCliMissing) {
    ScopedEnvVar env("BBCORE_TEST_CLI_PORT", "8080");
    CommandParser parser("tool");
    parser.addArgument<int>("--port", "-p")
        .defaultValue(1)
        .env("BBCORE_TEST_CLI_PORT")
        .help("listen port");

    auto fromEnv = parser.parseArgs(args({}));
    ASSERT_TRUE(fromEnv.isOk()) << fromEnv.error();
    EXPECT_EQ(fromEnv.value().get<int>("port"), 8080);
    EXPECT_TRUE(fromEnv.value().isSet("port"));

    auto fromCli = parser.parseArgs(args({"--port", "9"}));
    ASSERT_TRUE(fromCli.isOk()) << fromCli.error();
    EXPECT_EQ(fromCli.value().get<int>("port"), 9);
    EXPECT_TRUE(fromCli.value().isSet("port"));
}

TEST(CommandFallbackTest, EnvInvalidValueReportsEnvironmentVariable) {
    ScopedEnvVar env("BBCORE_TEST_CLI_PORT_BAD", "abc");
    CommandParser parser("tool");
    parser.addArgument<int>("--port").defaultValue(1).env("BBCORE_TEST_CLI_PORT_BAD");

    const auto parsed = parser.parseArgs(args({}));
    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(parsed.error().find("environment variable BBCORE_TEST_CLI_PORT_BAD"),
              std::string::npos)
        << parsed.error();
    EXPECT_NE(parsed.error().find("expected an integer"), std::string::npos) << parsed.error();
}

TEST(CommandFallbackTest, EnvFlagSupportsTrueAndFalse) {
    ScopedEnvVar env("BBCORE_TEST_CLI_VERBOSE", "true");
    CommandParser parser("tool");
    parser.addFlag("--verbose", "-v").env("BBCORE_TEST_CLI_VERBOSE");

    auto enabled = parser.parseArgs(args({}));
    ASSERT_TRUE(enabled.isOk()) << enabled.error();
    EXPECT_TRUE(enabled.value().get<bool>("verbose"));
    EXPECT_TRUE(enabled.value().isSet("verbose"));

    env.set("false");
    auto disabled = parser.parseArgs(args({}));
    ASSERT_TRUE(disabled.isOk()) << disabled.error();
    EXPECT_FALSE(disabled.value().get<bool>("verbose"));
    EXPECT_TRUE(disabled.value().isSet("verbose"));

    env.set("maybe");
    const auto invalid = parser.parseArgs(args({}));
    ASSERT_TRUE(invalid.isErr());
    EXPECT_NE(invalid.error().find("expected a boolean"), std::string::npos) << invalid.error();
}

TEST(CommandFallbackTest, EnvSatisfiesRequiredOption) {
    ScopedEnvVar env("BBCORE_TEST_CLI_TOKEN", "secret");
    CommandParser parser("tool");
    parser.addArgument<std::string>("--token").required().env("BBCORE_TEST_CLI_TOKEN");

    env.clear();
    const auto missing = parser.parseArgs(args({}));
    ASSERT_TRUE(missing.isErr());
    EXPECT_NE(missing.error().find("missing required option '--token'"), std::string::npos)
        << missing.error();

    env.set("secret");
    const auto provided = parser.parseArgs(args({}));
    ASSERT_TRUE(provided.isOk()) << provided.error();
    EXPECT_EQ(provided.value().get<std::string>("token"), "secret");
}

TEST(CommandFallbackTest, ConfigLookupProvidesValueWithPrecedence) {
    ScopedEnvVar env("BBCORE_TEST_CLI_PORT_CFG", "7070");
    std::unordered_map<std::string, std::string> configValues;
    configValues["server.port"] = "9090";
    configValues["server.name"] = "from-config";

    CommandParser parser("tool");
    parser.addArgument<int>("--port")
        .defaultValue(80)
        .env("BBCORE_TEST_CLI_PORT_CFG")
        .configKey("server.port");
    parser.addArgument<std::string>("--name").defaultValue("default").configKey("server.name");
    parser.setConfigLookup([&configValues](const std::string& key, std::string& value,
                                           std::string&) {
        const auto found = configValues.find(key);
        if (found == configValues.end()) {
            return false;
        }
        value = found->second;
        return true;
    });

    // Config fills options that neither CLI nor env provided.
    auto fromConfig = parser.parseArgs(args({}));
    ASSERT_TRUE(fromConfig.isOk()) << fromConfig.error();
    EXPECT_EQ(fromConfig.value().get<int>("port"), 7070);  // env beats config
    EXPECT_EQ(fromConfig.value().get<std::string>("name"), "from-config");
    EXPECT_TRUE(fromConfig.value().isSet("port"));
    EXPECT_TRUE(fromConfig.value().isSet("name"));

    // CLI beats both env and config.
    auto fromCli = parser.parseArgs(args({"--port", "1234", "--name", "cli"}));
    ASSERT_TRUE(fromCli.isOk()) << fromCli.error();
    EXPECT_EQ(fromCli.value().get<int>("port"), 1234);
    EXPECT_EQ(fromCli.value().get<std::string>("name"), "cli");

    // Without env the config value wins over the default.
    env.clear();
    auto configOnly = parser.parseArgs(args({}));
    ASSERT_TRUE(configOnly.isOk()) << configOnly.error();
    EXPECT_EQ(configOnly.value().get<int>("port"), 9090);
}

TEST(CommandFallbackTest, ConfigInvalidValueReportsConfigKey) {
    CommandParser parser("tool");
    parser.addArgument<int>("--port").defaultValue(80).configKey("server.port");
    parser.setConfigLookup([](const std::string& key, std::string& value, std::string&) {
        if (key == "server.port") {
            value = "not-a-number";
            return true;
        }
        return false;
    });

    const auto parsed = parser.parseArgs(args({}));
    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(parsed.error().find("config key 'server.port'"), std::string::npos)
        << parsed.error();
    EXPECT_NE(parsed.error().find("expected an integer"), std::string::npos) << parsed.error();
}

TEST(CommandFallbackTest, ConfigLookupPropagatesToSubcommands) {
    CommandParser parser("tool");
    CommandParser& serve = parser.addSubcommand("serve", "run the server");
    serve.addArgument<int>("--port").defaultValue(80).configKey("server.port");
    parser.setConfigLookup([](const std::string& key, std::string& value, std::string&) {
        if (key == "server.port") {
            value = "6060";
            return true;
        }
        return false;
    });

    auto parsed = parser.parseArgs(args({"serve"}));
    ASSERT_TRUE(parsed.isOk()) << parsed.error();
    EXPECT_EQ(parsed.value().subArgs().get<int>("port"), 6060);
    EXPECT_TRUE(parsed.value().subArgs().isSet("port"));
}

TEST(CommandFallbackTest, PositionalRejectsEnvAndConfigFallback) {
    CommandParser parser("tool");
    EXPECT_THROW(parser.addArgument<std::string>("input").env("BBCORE_TEST_INPUT"),
                 std::invalid_argument);
    EXPECT_THROW(parser.addArgument<std::string>("input2").configKey("input"),
                 std::invalid_argument);
    EXPECT_THROW(parser.addArgument<std::string>("--name").env(""),
                 std::invalid_argument);
    EXPECT_THROW(parser.addArgument<std::string>("--name").configKey(""),
                 std::invalid_argument);
}

TEST(CommandFallbackTest, HelpShowsFallbackAnnotations) {
    CommandParser parser("tool");
    parser.addArgument<int>("--port")
        .defaultValue(8080)
        .env("APP_PORT")
        .configKey("server.port")
        .help("listen port");

    const std::string text = parser.help();
    EXPECT_NE(text.find("[env: APP_PORT]"), std::string::npos) << text;
    EXPECT_NE(text.find("[config: server.port]"), std::string::npos) << text;
}

TEST(CommandCompletionTest, BashScriptListsOptionsCommandsAndValueGuards) {
    CommandParser parser("mytool", "my tool");
    parser.addFlag("--verbose", "-v").help("verbose output");
    parser.addArgument<int>("--port", "-p").defaultValue(8080).help("listen port");
    parser.addArgument<std::string>("input").help("input file");
    CommandParser& clone = parser.addSubcommand("clone", "clone a repository");
    clone.addArgument<int>("--depth", "-d").defaultValue(0).help("shallow depth");
    CommandParser& commit = parser.addSubcommand("commit", "record changes");
    commit.addFlag("--quiet", "-q").help("quiet output");

    const std::string script = parser.completionScript(CompletionShell::Bash);
    EXPECT_NE(script.find("# bash completion for mytool generated by bb-core"),
              std::string::npos);
    EXPECT_NE(script.find("complete -F _bbcore_mytool_complete mytool"), std::string::npos)
        << script;
    EXPECT_NE(script.find("--verbose"), std::string::npos);
    EXPECT_NE(script.find("--port"), std::string::npos);
    EXPECT_NE(script.find("clone"), std::string::npos);
    EXPECT_NE(script.find("commit"), std::string::npos);
    EXPECT_NE(script.find("--depth"), std::string::npos);
    EXPECT_NE(script.find("--quiet"), std::string::npos);
    EXPECT_NE(script.find("compgen -W"), std::string::npos);
    EXPECT_NE(script.find("--port|-p"), std::string::npos) << script;
}

TEST(CommandCompletionTest, ZshAndFishScriptsAndNameHandling) {
    CommandParser parser("C:/tools/mytool", "my tool");
    parser.addFlag("--verbose", "-v").help("verbose output");
    parser.addArgument<int>("--port", "-p").defaultValue(8080).help("listen port");
    parser.addSubcommand("clone", "clone a repository");

    const std::string zsh = parser.completionScript(CompletionShell::Zsh);
    EXPECT_NE(zsh.find("#compdef mytool"), std::string::npos) << zsh;
    EXPECT_NE(zsh.find("_bbcore_mytool_complete"), std::string::npos);
    EXPECT_NE(zsh.find("compdef _bbcore_mytool_complete mytool"), std::string::npos);
    EXPECT_NE(zsh.find("'clone:clone a repository'"), std::string::npos) << zsh;
    EXPECT_NE(zsh.find("'--verbose:verbose output'"), std::string::npos) << zsh;
    EXPECT_NE(zsh.find("'-p:listen port'"), std::string::npos) << zsh;

    const std::string fish = parser.completionScript(CompletionShell::Fish);
    EXPECT_NE(fish.find("# fish completion for mytool generated by bb-core"),
              std::string::npos);
    EXPECT_NE(fish.find("complete -c mytool -e"), std::string::npos) << fish;
    EXPECT_NE(fish.find("-n \"__fish_use_subcommand\" -a 'clone'"), std::string::npos) << fish;
    EXPECT_NE(fish.find("-s v -l 'verbose' -d 'verbose output'"), std::string::npos) << fish;
    EXPECT_NE(fish.find("-l 'port' -r -d 'listen port'"), std::string::npos) << fish;

    const auto bashByName = parser.completionScript("BASH");
    ASSERT_TRUE(bashByName.isOk()) << bashByName.error();
    EXPECT_NE(bashByName.value().find("# bash completion for mytool"), std::string::npos);

    const auto unknown = parser.completionScript("powershell");
    ASSERT_TRUE(unknown.isErr());
    EXPECT_NE(unknown.error().find("unsupported shell 'powershell'"), std::string::npos)
        << unknown.error();
}

TEST(CommandRobustnessTest, ParserIsNeitherCopyableNorMovable) {
    static_assert(!std::is_copy_constructible<CommandParser>::value,
                  "CommandParser must not be copyable");
    static_assert(!std::is_copy_assignable<CommandParser>::value,
                  "CommandParser must not be copy-assignable");
    static_assert(!std::is_move_constructible<CommandParser>::value,
                  "CommandParser must not be movable");
    static_assert(!std::is_move_assignable<CommandParser>::value,
                  "CommandParser must not be move-assignable");

    CommandParser parser("tool");
    parser.addArgumentGroup("g").addFlag("--flag");
    EXPECT_TRUE(parser.parseArgs(args({"--flag"})).isOk());
}

TEST(CommandRobustnessTest, HelpWinsOverFollowingInvalidTokens) {
    CommandParser parser("tool");
    parser.addArgument<std::string>("--name").defaultValue("x");
    parser.addSubcommand("clone", "clone a repository");

    const auto withBogusSubcommand = parser.parseArgs(args({"--help", "bogus"}));
    ASSERT_TRUE(withBogusSubcommand.isOk()) << withBogusSubcommand.error();
    EXPECT_TRUE(withBogusSubcommand.value().helpRequested());
    EXPECT_FALSE(withBogusSubcommand.value().hasSubcommand());

    const auto withUnknownOption = parser.parseArgs(args({"--help", "--bad"}));
    ASSERT_TRUE(withUnknownOption.isOk()) << withUnknownOption.error();
    EXPECT_TRUE(withUnknownOption.value().helpRequested());

    CommandParser plain("tool");
    const auto withSurplus = plain.parseArgs(args({"--help", "surplus"}));
    ASSERT_TRUE(withSurplus.isOk()) << withSurplus.error();
    EXPECT_TRUE(withSurplus.value().helpRequested());

    const auto inlineValue = parser.parseArgs(args({"--help=1"}));
    ASSERT_TRUE(inlineValue.isErr());
    EXPECT_NE(inlineValue.error().find("does not take a value"), std::string::npos)
        << inlineValue.error();
}

TEST(CommandRobustnessTest, RejectsDuplicateArgumentNames) {
    CommandParser parser("tool");
    parser.addArgument<std::string>("x");
    EXPECT_THROW(parser.addArgument<std::string>("x"), std::invalid_argument);
    // The first registration survives and stays usable.
    const auto parsed = parser.parseArgs(args({"a"}));
    ASSERT_TRUE(parsed.isOk()) << parsed.error();
    EXPECT_EQ(parsed.value().get<std::string>("x"), "a");

    CommandParser clash("tool");
    clash.addArgument<int>("--port");
    EXPECT_THROW(clash.addArgument<std::string>("port"), std::invalid_argument);
    const auto clashParsed = clash.parseArgs(args({"--port", "1"}));
    ASSERT_TRUE(clashParsed.isOk()) << clashParsed.error();
    EXPECT_EQ(clashParsed.value().get<int>("port"), 1);
}

TEST(CommandRobustnessTest, FailedBuilderValidationRollsBackRegistration) {
    CommandParser parser("tool");
    EXPECT_THROW(parser.addArgument<std::string>("input").env("X"), std::invalid_argument);
    // The stray positional was rolled back, so nothing is required anymore.
    EXPECT_TRUE(parser.parseArgs(args({})).isOk());
    // ...and the name can be registered again.
    parser.addArgument<std::string>("input").defaultValue("d");
    EXPECT_EQ(parser.parseArgs(args({})).value().get<std::string>("input"), "d");

    CommandParser options("tool");
    EXPECT_THROW(options.addArgument<std::string>("--name").env(""), std::invalid_argument);
    EXPECT_THROW(options.addArgument<std::string>("--name").configKey(""), std::invalid_argument);
    EXPECT_THROW(options.addFlag("--verbose").env(""), std::invalid_argument);
    // Rollback removed option and flag, so both names are free again.
    options.addArgument<std::string>("--name").defaultValue("n");
    options.addFlag("--verbose");
    EXPECT_TRUE(options.parseArgs(args({"--verbose"})).value().get<bool>("verbose"));
    EXPECT_EQ(options.parseArgs(args({})).value().get<std::string>("name"), "n");

    CommandParser grouped("tool");
    CommandParser::CommandGroup& group = grouped.addArgumentGroup("g");
    EXPECT_THROW(group.addFlag("--flag").env(""), std::invalid_argument);
    EXPECT_TRUE(group.members().empty());
    EXPECT_TRUE(grouped.parseArgs(args({})).isOk());
    group.addFlag("--flag");
    EXPECT_EQ(group.members().size(), 1u);
}

TEST(CommandRobustnessTest, ConfigLookupErrorsAreSurfaced) {
    CommandParser parser("tool");
    parser.addArgument<int>("--port").defaultValue(80).configKey("db.port");
    parser.setConfigLookup([](const std::string& key, std::string&, std::string& error) {
        error = "config key '" + key + "': lookup failed";
        return false;
    });

    const auto parsed = parser.parseArgs(args({}));
    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(parsed.error().find("config key 'db.port': lookup failed"), std::string::npos)
        << parsed.error();

    CommandParser fallback("tool");
    fallback.addArgument<int>("--port").defaultValue(80).configKey("db.port");
    fallback.setConfigLookup([](const std::string&, std::string&, std::string&) { return false; });
    const auto missing = fallback.parseArgs(args({}));
    ASSERT_TRUE(missing.isOk()) << missing.error();
    EXPECT_EQ(missing.value().get<int>("port"), 80);
    EXPECT_FALSE(missing.value().isSet("port"));
}

TEST(CommandRobustnessTest, FloatValuesRejectNonFiniteAndOverflow) {
    EXPECT_TRUE(bbcore::CommandValue<float>::parse("1e39").isErr());
    EXPECT_TRUE(bbcore::CommandValue<float>::parse("1e-50").isErr());
    EXPECT_TRUE(bbcore::CommandValue<double>::parse("1e400").isErr());
    EXPECT_TRUE(bbcore::CommandValue<double>::parse("nan").isErr());
    EXPECT_TRUE(bbcore::CommandValue<double>::parse("inf").isErr());
    EXPECT_TRUE(bbcore::CommandValue<double>::parse("-inf").isErr());
    const auto ok = bbcore::CommandValue<double>::parse("1.5");
    ASSERT_TRUE(ok.isOk()) << ok.error();
    EXPECT_DOUBLE_EQ(ok.value(), 1.5);
}
