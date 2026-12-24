#include "bbcore/config/ConfigCli.hpp"
#include "bbcore/config/ConfigFile.hpp"
#include "bbcore/config/ConfigParserFactory.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

using bbcore::CommandParser;
using bbcore::config::bindConfig;
using bbcore::config::ConfigFile;
using bbcore::config::ConfigParserFactory;
using bbcore::config::ConfigType;

long configExtrasPid() {
#ifdef _WIN32
    return static_cast<long>(::_getpid());
#else
    return static_cast<long>(::getpid());
#endif
}

std::string tempConfigExtrasPath(const char* suffix) {
    return std::string("bbcore_config_extras_") + suffix + "_" +
           std::to_string(configExtrasPid()) + ".toml";
}

void writeConfigExtrasFile(const std::string& path, const std::string& content) {
    std::ofstream out(path.c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(out.good()) << path;
    out << content;
    out.flush();
    ASSERT_TRUE(out.good()) << path;
}

} // namespace

TEST(ConfigFileTest, LoadsAndHotReloadsAtomically) {
    const std::string path = tempConfigExtrasPath("hot");
    writeConfigExtrasFile(path, "port = 8080\nname = \"alpha\"\n");

    auto opened = ConfigFile::open(path, ConfigType::Toml);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    ConfigFile file = std::move(opened.value());
    EXPECT_EQ(file.path(), path);
    EXPECT_EQ(file.typeName(), "toml");
    ASSERT_TRUE(file.parser().get<int>("port").isOk());
    EXPECT_EQ(file.parser().get<int>("port").value(), 8080);
    EXPECT_EQ(file.parser().get<std::string>("name").value(), "alpha");

    auto unchanged = file.reloadIfChanged();
    ASSERT_TRUE(unchanged.isOk()) << unchanged.error();
    EXPECT_FALSE(unchanged.value());

    writeConfigExtrasFile(path, "port = 9090\nname = \"beta\"\n");
    auto changed = file.reloadIfChanged();
    ASSERT_TRUE(changed.isOk()) << changed.error();
    EXPECT_TRUE(changed.value());
    EXPECT_EQ(file.parser().get<int>("port").value(), 9090);
    EXPECT_EQ(file.parser().get<std::string>("name").value(), "beta");

    // A broken update reports an error and leaves the last good config active.
    writeConfigExtrasFile(path, "port = [broken\n");
    auto broken = file.reloadIfChanged();
    ASSERT_TRUE(broken.isErr());
    EXPECT_FALSE(broken.error().empty());
    EXPECT_EQ(file.parser().get<int>("port").value(), 9090);

    // Fixing the file reloads again.
    writeConfigExtrasFile(path, "port = 7070\nname = \"gamma\"\n");
    auto fixed = file.reloadIfChanged();
    ASSERT_TRUE(fixed.isOk()) << fixed.error();
    EXPECT_TRUE(fixed.value());
    EXPECT_EQ(file.parser().get<int>("port").value(), 7070);

    // Force reload works even when content is unchanged.
    auto forced = file.reload();
    ASSERT_TRUE(forced.isOk()) << forced.error();
    EXPECT_EQ(file.parser().get<std::string>("name").value(), "gamma");

    EXPECT_EQ(0, std::remove(path.c_str()));
}

TEST(ConfigFileTest, ReportsMissingFileAndUnknownType) {
    const std::string missing = tempConfigExtrasPath("missing");
    auto opened = ConfigFile::open(missing, ConfigType::Toml);
    ASSERT_TRUE(opened.isErr());
    EXPECT_NE(opened.error().find(missing), std::string::npos) << opened.error();

    const std::string path = tempConfigExtrasPath("unknown");
    writeConfigExtrasFile(path, "port = 1\n");
    auto unknown = ConfigFile::open(path, "definitely_unknown");
    ASSERT_TRUE(unknown.isErr());
    EXPECT_FALSE(unknown.error().empty());
    EXPECT_EQ(0, std::remove(path.c_str()));
}

TEST(ConfigCliTest, BindsConfigAndCliOverrides) {
    auto parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("port = 3000\nname = \"config-app\"\nverbose = true\n").isOk());

    CommandParser cli("app");
    cli.addArgument<int>("--port").defaultValue(80).configKey("port");
    cli.addArgument<std::string>("--name").defaultValue("default").configKey("name");
    cli.addFlag("--verbose").configKey("verbose");
    bindConfig(cli, parser);

    auto fromConfig = cli.parseArgs(std::vector<std::string>());
    ASSERT_TRUE(fromConfig.isOk()) << fromConfig.error();
    EXPECT_EQ(fromConfig.value().get<int>("port"), 3000);
    EXPECT_EQ(fromConfig.value().get<std::string>("name"), "config-app");
    EXPECT_TRUE(fromConfig.value().get<bool>("verbose"));
    EXPECT_TRUE(fromConfig.value().isSet("port"));

    auto fromCli = cli.parseArgs({std::string("--port"), std::string("4000")});
    ASSERT_TRUE(fromCli.isOk()) << fromCli.error();
    EXPECT_EQ(fromCli.value().get<int>("port"), 4000);
    EXPECT_EQ(fromCli.value().get<std::string>("name"), "config-app");
}

TEST(ConfigCliTest, ReloadUpdatesCliFallback) {
    const std::string path = tempConfigExtrasPath("cli_hot");
    writeConfigExtrasFile(path, "port = 1111\n");

    auto opened = ConfigFile::open(path, ConfigType::Toml);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    ConfigFile file = std::move(opened.value());

    CommandParser cli("app");
    cli.addArgument<int>("--port").defaultValue(80).configKey("port");
    bindConfig(cli, file.parser());

    auto before = cli.parseArgs(std::vector<std::string>());
    ASSERT_TRUE(before.isOk()) << before.error();
    EXPECT_EQ(before.value().get<int>("port"), 1111);

    writeConfigExtrasFile(path, "port = 2222\n");
    auto reloaded = file.reloadIfChanged();
    ASSERT_TRUE(reloaded.isOk()) << reloaded.error();
    EXPECT_TRUE(reloaded.value());

    auto after = cli.parseArgs(std::vector<std::string>());
    ASSERT_TRUE(after.isOk()) << after.error();
    EXPECT_EQ(after.value().get<int>("port"), 2222);

    EXPECT_EQ(0, std::remove(path.c_str()));
}

TEST(ConfigFileTest, RejectsDirectoriesAndMovedFromObjects) {
    // A directory must not load as an empty configuration.
    const auto directory = ConfigFile::open(".", ConfigType::Toml);
    ASSERT_TRUE(directory.isErr());
    EXPECT_FALSE(directory.error().empty());

    const std::string path = tempConfigExtrasPath("moved");
    writeConfigExtrasFile(path, "port = 1\n");
    auto opened = ConfigFile::open(path, ConfigType::Toml);
    ASSERT_TRUE(opened.isOk()) << opened.error();

    ConfigFile moved(std::move(opened.value()));
    ConfigFile& source = opened.value();
    EXPECT_FALSE(source.valid());
    EXPECT_TRUE(moved.valid());
    EXPECT_THROW(source.parser(), std::logic_error);
    EXPECT_TRUE(source.reload().isErr());
    EXPECT_TRUE(source.reloadIfChanged().isErr());
    EXPECT_EQ(1, moved.parser().get<int>("port").value());

    EXPECT_EQ(0, std::remove(path.c_str()));
}

TEST(ConfigCliTest, VectorOptionsBindConfigArrays) {
    auto parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("ports = [1, 2, 3]\n").isOk());

    CommandParser cli("app");
    cli.addArgument<std::vector<int>>("--ports").configKey("ports");
    bindConfig(cli, parser);

    const auto parsed = cli.parseArgs(std::vector<std::string>());
    ASSERT_TRUE(parsed.isOk()) << parsed.error();
    const std::vector<int> ports = parsed.value().get<std::vector<int>>("ports");
    ASSERT_EQ(ports.size(), 3u);
    EXPECT_EQ(ports[0], 1);
    EXPECT_EQ(ports[1], 2);
    EXPECT_EQ(ports[2], 3);
}

TEST(ConfigCliTest, LookupErrorsPropagateToCommandParser) {
    auto parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("ports = [1, 2]\n").isOk());

    CommandParser cli("app");
    // A scalar option bound to an array key is a type error that must surface,
    // not silently fall back to the default.
    cli.addArgument<int>("--ports").defaultValue(0).configKey("ports");
    bindConfig(cli, parser);

    const auto parsed = cli.parseArgs(std::vector<std::string>());
    ASSERT_TRUE(parsed.isErr());
    EXPECT_NE(parsed.error().find("config key 'ports'"), std::string::npos) << parsed.error();
}
