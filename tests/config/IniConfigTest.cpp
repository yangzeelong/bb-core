#include <bbcore/config/ConfigParserFactory.hpp>
#include <bbcore/fs/TempDir.hpp>

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace {

struct ServerConfig {
    std::string host;
    int port;
};

} // namespace

#if defined(_MSC_VER)
// BB_CONFIG_SERDE expands to `if (true || ...)` for required fields, which
// MSVC reports as C4127 (constant conditional).
#pragma warning(push)
#pragma warning(disable : 4127)
#endif
BB_CONFIG_SERDE(ServerConfig, host, port)
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace {

using bbcore::config::ConfigParser;
using bbcore::config::ConfigParserFactory;
using bbcore::config::ConfigStatus;
using bbcore::config::ConfigType;

const char* kSample = R"(# top-level
name = demo
port = 8080

[server]
host = 0.0.0.0
port = 9090
tls = true

[db.primary]
host = 127.0.0.1
port = 5432
)";

void setEnv(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

void unsetEnv(const char* name) {
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}

std::string tempPath(const char* suffix) {
    return std::string("ini_test_tmp_") + suffix + "_" +
           std::to_string(static_cast<unsigned long long>(std::time(nullptr))) + ".ini";
}

} // namespace

TEST(IniConfigTest, NonAsciiPathRoundTrip) {
    const bbcore::Result<bbcore::fs::TempDir, std::string> temp =
        bbcore::fs::TempDir::create("bbcore_ini_utf8");
    ASSERT_TRUE(temp.isOk()) << temp.error();
    const std::string path = (temp.value().path() / "配置_中文.ini").string();

    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.set<std::string>("name", "中文").isOk());
    ASSERT_TRUE(parser.set<int>("port", 8080).isOk());
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(std::string("中文"), reloaded.getOr<std::string>("name", ""));
    EXPECT_EQ(8080, reloaded.getOr<int>("port", 0));
}

TEST(IniConfigTest, ParsesTopLevelAndSections) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    EXPECT_EQ(std::string("demo"), parser.getOr<std::string>("name", ""));
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));
    EXPECT_EQ(std::string("0.0.0.0"), parser.getOr<std::string>("server.host", ""));
    EXPECT_EQ(9090, parser.getOr<int>("server.port", 0));
    EXPECT_TRUE(parser.getOr<bool>("server.tls", false));
    EXPECT_EQ(std::string("127.0.0.1"), parser.getOr<std::string>("db.primary.host", ""));
    EXPECT_EQ(5432, parser.getOr<int>("db.primary.port", 0));
}

TEST(IniConfigTest, HasChecksNestedPath) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    EXPECT_TRUE(parser.has("server.port"));
    EXPECT_TRUE(parser.has("db.primary.host"));
    EXPECT_FALSE(parser.has("server.missing"));
    EXPECT_FALSE(parser.has("db"));
}

TEST(IniConfigTest, ParsesTypes) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("timeout = 2.5\n"
                                   "retries = 3\n"
                                   "enabled = yes\n"
                                   "disabled = off\n"
                                   "count = 42\n")
                    .isOk());

    EXPECT_DOUBLE_EQ(2.5, parser.getOr<double>("timeout", 0.0));
    EXPECT_EQ(3, parser.getOr<int>("retries", 0));
    EXPECT_TRUE(parser.getOr<bool>("enabled", false));
    EXPECT_FALSE(parser.getOr<bool>("disabled", true));
    EXPECT_EQ(42u, parser.getOr<unsigned>("count", 0u));
}

TEST(IniConfigTest, ParsesCommaArrays) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("tags = alpha, beta, gamma\n"
                                   "ports = 8001, 8002, 8003\n"
                                   "empty =\n")
                    .isOk());

    auto tags = parser.get<std::vector<std::string>>("tags");
    ASSERT_TRUE(tags.isOk());
    EXPECT_EQ(std::vector<std::string>({"alpha", "beta", "gamma"}), tags.value());

    auto ports = parser.get<std::vector<int>>("ports");
    ASSERT_TRUE(ports.isOk());
    EXPECT_EQ(std::vector<int>({8001, 8002, 8003}), ports.value());

    auto empty = parser.get<std::vector<int>>("empty");
    ASSERT_TRUE(empty.isOk());
    EXPECT_TRUE(empty.value().empty());
}

TEST(IniConfigTest, ReadsArrayElementByIndex) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("ports = 8001, 8002, 8003\n").isOk());

    auto second = parser.get<int>("ports", 1);
    ASSERT_TRUE(second.isOk());
    EXPECT_EQ(8002, second.value());

    auto outOfRange = parser.get<int>("ports", 99);
    EXPECT_TRUE(outOfRange.isErr());
}

TEST(IniConfigTest, CommentsAreFullLineOnly) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("# full-line comment\n"
                                   "# consecutive comment line\n"
                                   "# still the same block\n"
                                   "value = a#b;c\n"
                                   "color = #ff0000\n")
                    .isOk());

    EXPECT_EQ(std::string("a#b;c"), parser.getOr<std::string>("value", ""));
    EXPECT_EQ(std::string("#ff0000"), parser.getOr<std::string>("color", ""));
}

TEST(IniConfigTest, QuotedValuesPreserveWhitespaceAndSpecialChars) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("padded = \"  x  \"\n"
                                   "single = 'a\"b'\n"
                                   "hash = \"a#b;c\"\n")
                    .isOk());

    EXPECT_EQ(std::string("  x  "), parser.getOr<std::string>("padded", ""));
    EXPECT_EQ(std::string("a\"b"), parser.getOr<std::string>("single", ""));
    EXPECT_EQ(std::string("a#b;c"), parser.getOr<std::string>("hash", ""));
}

TEST(IniConfigTest, DuplicateKeysLastWins) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("a = 1\na = 2\n").isOk());
    EXPECT_EQ(2, parser.getOr<int>("a", 0));
}

TEST(IniConfigTest, DuplicateSectionsMerge) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("[a]\nx = 1\n[a]\ny = 2\n").isOk());
    EXPECT_EQ(1, parser.getOr<int>("a.x", 0));
    EXPECT_EQ(2, parser.getOr<int>("a.y", 0));
}

TEST(IniConfigTest, ColonSeparatorIsAccepted) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("host: 127.0.0.1\n").isOk());
    EXPECT_EQ(std::string("127.0.0.1"), parser.getOr<std::string>("host", ""));
}

TEST(IniConfigTest, ReportsMissingKey) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    auto missing = parser.get<int>("missing");
    ASSERT_TRUE(missing.isErr());
    EXPECT_EQ(ConfigStatus::Code::KeyNotFound, missing.error().code);
}

TEST(IniConfigTest, ReportsTypeMismatch) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    auto value = parser.get<int>("name");
    ASSERT_TRUE(value.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, value.error().code);
}

TEST(IniConfigTest, GetOrFallsBack) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    EXPECT_EQ(8080, parser.getOr<int>("missing", 8080));
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));
}

TEST(IniConfigTest, EnvFirstOverridesFile) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    setEnv("BB_INI_TEST_PORT", "9090");
    auto fromEnv = parser.getEnvFirst<int>("BB_INI_TEST_PORT", "port");
    ASSERT_TRUE(fromEnv.isOk());
    EXPECT_EQ(9090, fromEnv.value());

    unsetEnv("BB_INI_TEST_PORT");
    auto fromFile = parser.getEnvFirst<int>("BB_INI_TEST_PORT", "port");
    ASSERT_TRUE(fromFile.isOk());
    EXPECT_EQ(8080, fromFile.value());
}

TEST(IniConfigTest, SetAndSaveRoundTrips) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());
    ASSERT_TRUE(parser.set<int>("server.port", 9091).isOk());
    ASSERT_TRUE(parser.set<std::string>("server.mode", "prod").isOk());
    ASSERT_TRUE(parser.set<std::vector<int>>("server.ports", {8001, 8002}).isOk());

    const std::string path = tempPath("roundtrip");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(9091, reloaded.getOr<int>("server.port", 0));
    EXPECT_EQ(std::string("prod"), reloaded.getOr<std::string>("server.mode", ""));
    auto ports = reloaded.get<std::vector<int>>("server.ports");
    ASSERT_TRUE(ports.isOk());
    EXPECT_EQ(std::vector<int>({8001, 8002}), ports.value());

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(IniConfigTest, SetCreatesMissingKeys) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    ASSERT_TRUE(parser.set<int>("brandNew", 7).isOk());
    EXPECT_EQ(7, parser.getOr<int>("brandNew", 0));

    ASSERT_TRUE(parser.set<std::string>("nested.deep", "x").isOk());
    EXPECT_EQ(std::string("x"), parser.getOr<std::string>("nested.deep", ""));
}

TEST(IniConfigTest, SetBeforeParseCreatesDocument) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.set<int>("port", 1234).isOk());
    EXPECT_EQ(1234, parser.getOr<int>("port", 0));
}

TEST(IniConfigTest, SaveQuotesValuesThatNeedIt) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.set<std::string>("padded", "  x  ").isOk());
    ASSERT_TRUE(parser.set<std::string>("quoted", "\"abc\"").isOk());

    const std::string path = tempPath("quoting");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(std::string("  x  "), reloaded.getOr<std::string>("padded", ""));
    EXPECT_EQ(std::string("\"abc\""), reloaded.getOr<std::string>("quoted", ""));

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(IniConfigTest, SavePreservesParsedQuoting) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("padded = \"  x  \"\n").isOk());

    const std::string path = tempPath("preserve");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(std::string("  x  "), reloaded.getOr<std::string>("padded", ""));

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(IniConfigTest, ArrayItemsAreTrimmedOnWrite) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.set<std::vector<std::string>>("tags", {" a ", "b"}).isOk());

    auto tags = parser.get<std::vector<std::string>>("tags");
    ASSERT_TRUE(tags.isOk());
    EXPECT_EQ(std::vector<std::string>({"a", "b"}), tags.value());
}

TEST(IniConfigTest, QuotesAreNotArrayEscapes) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("items = \"x,y\", z\n").isOk());

    // A comma is always a separator; quotes are ordinary characters.
    auto items = parser.get<std::vector<std::string>>("items");
    ASSERT_TRUE(items.isOk());
    EXPECT_EQ(std::vector<std::string>({"\"x", "y\"", "z"}), items.value());
}

TEST(IniConfigTest, ArrayItemsKeepLiteralQuotes) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.set<std::vector<std::string>>("tags", {"\"a\"", "b"}).isOk());

    auto tags = parser.get<std::vector<std::string>>("tags");
    ASSERT_TRUE(tags.isOk());
    EXPECT_EQ(std::vector<std::string>({"\"a\"", "b"}), tags.value());
}

TEST(IniConfigTest, RejectsEmptyArrayItem) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto empty = parser.set<std::vector<std::string>>("x", {""});
    ASSERT_TRUE(empty.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, empty.error().code);

    auto blank = parser.set<std::vector<std::string>>("x", {"  "});
    ASSERT_TRUE(blank.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, blank.error().code);
}

TEST(IniConfigTest, RejectsEmptyArrayItemOnRead) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("items = x,,y\n").isOk());

    auto items = parser.get<std::vector<std::string>>("items");
    ASSERT_TRUE(items.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, items.error().code);
}

TEST(IniConfigTest, RejectsNewlineInStringValue) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto result = parser.set<std::string>("x", "a\nb");
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, result.error().code);
}

TEST(IniConfigTest, RejectsCommaInArrayItem) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto result = parser.set<std::vector<std::string>>("x", {"a,b"});
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, result.error().code);
}

TEST(IniConfigTest, RejectsKeyWithSeparator) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto result = parser.set<int>("a=b", 1);
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, result.error().code);
}

TEST(IniConfigTest, RejectsKeyStartingWithCommentOrSection) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    EXPECT_TRUE(parser.set<int>("#a", 1).isErr());
    EXPECT_TRUE(parser.set<int>("[a", 1).isErr());
}

TEST(IniConfigTest, RejectsSectionWithClosingBracket) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto result = parser.set<int>("a]b.c", 1);
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, result.error().code);
}

TEST(IniConfigTest, ParsesUtf8Bom) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("\xEF\xBB\xBFport = 8080\n").isOk());
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));
}

TEST(IniConfigTest, ReportsParseErrorWithLineNumber) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto result = parser.parseString("ok = 1\nthis line has no separator\n");
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::ParseError, result.error().code);
    EXPECT_NE(std::string::npos, result.error().message.find("line 2"));
}

TEST(IniConfigTest, ReportsFileNotFound) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    auto result = parser.parseFile("definitely_missing_ini_file");
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::FileNotFound, result.error().code);
}

TEST(IniConfigTest, FailedParseDropsPreviousDocument) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("a = 1\n").isOk());
    EXPECT_TRUE(parser.has("a"));

    ASSERT_TRUE(parser.parseString("bad line\n").isErr());
    EXPECT_FALSE(parser.has("a"));
}

TEST(IniConfigTest, SerdeIntegration) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ASSERT_TRUE(parser.parseString("[server]\nhost = 0.0.0.0\nport = 8080\n").isOk());

    auto cfg = parser.get<ServerConfig>("server");
    ASSERT_TRUE(cfg.isOk());
    EXPECT_EQ(std::string("0.0.0.0"), cfg.value().host);
    EXPECT_EQ(8080, cfg.value().port);
}

TEST(IniConfigTest, SerdeWrite) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Ini);
    ServerConfig cfg{"127.0.0.1", 9000};
    ASSERT_TRUE(parser.set<ServerConfig>("server", cfg).isOk());

    EXPECT_EQ(std::string("127.0.0.1"), parser.getOr<std::string>("server.host", ""));
    EXPECT_EQ(9000, parser.getOr<int>("server.port", 0));
}
