#include <bbcore/config/ConfigParserFactory.hpp>
#include <bbcore/config/detail/TomlConfig.hpp>
#include <bbcore/fs/TempDir.hpp>

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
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

using bbcore::config::ConfigNodeType;
using bbcore::config::ConfigParser;
using bbcore::config::ConfigParserFactory;
using bbcore::config::ConfigStatus;
using bbcore::config::ConfigType;
using bbcore::config::TomlConfig;

const char* kSample = R"(# top-level settings
name = "demo"
port = 8080
timeout = 2.5
count = 42

[server]
host = "0.0.0.0"
port = 9090
tls = true

[db.primary]
host = "127.0.0.1"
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
    return std::string("toml_test_tmp_") + suffix + "_" +
           std::to_string(static_cast<unsigned long long>(std::time(nullptr))) + ".toml";
}

std::string readFile(const std::string& path) {
    std::ifstream input(path);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

} // namespace

TEST(TomlConfigTest, FactoryCreatesBuiltInToml) {
    ConfigParser byType = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(byType.parseString("port = 8080\n").isOk());
    EXPECT_EQ(8080, byType.getOr<int>("port", 0));

    ConfigParser byName = ConfigParserFactory::create("toml");
    ASSERT_TRUE(byName.parseString("port = 9090\n").isOk());
    EXPECT_EQ(9090, byName.getOr<int>("port", 0));

    EXPECT_EQ(std::string("toml"), std::string(bbcore::config::toString(ConfigType::Toml)));
}

TEST(TomlConfigTest, ParsesTopLevelAndTables) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    EXPECT_EQ(std::string("demo"), parser.getOr<std::string>("name", ""));
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));
    EXPECT_DOUBLE_EQ(2.5, parser.getOr<double>("timeout", 0.0));
    EXPECT_EQ(42u, parser.getOr<unsigned>("count", 0u));
    EXPECT_EQ(std::string("0.0.0.0"), parser.getOr<std::string>("server.host", ""));
    EXPECT_EQ(9090, parser.getOr<int>("server.port", 0));
    EXPECT_TRUE(parser.getOr<bool>("server.tls", false));
    EXPECT_EQ(std::string("127.0.0.1"), parser.getOr<std::string>("db.primary.host", ""));
    EXPECT_EQ(5432, parser.getOr<int>("db.primary.port", 0));
}

TEST(TomlConfigTest, HasChecksNestedPath) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    EXPECT_TRUE(parser.has("server"));
    EXPECT_TRUE(parser.has("server.port"));
    EXPECT_TRUE(parser.has("db"));
    EXPECT_TRUE(parser.has("db.primary.host"));
    EXPECT_FALSE(parser.has("server.missing"));
    EXPECT_FALSE(parser.has("missing"));
    EXPECT_FALSE(parser.has(""));
}

TEST(TomlConfigTest, ParsesBareQuotedAndDottedKeys) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = "bare_key-1 = 1\n"
                       "\"quoted key\" = \"value\"\n"
                       "'literal key' = 2\n"
                       "a.b.c = 42\n"
                       "a.b.d = \"deep\"\n";
    ASSERT_TRUE(parser.parseString(text).isOk());

    EXPECT_EQ(1, parser.getOr<int>("bare_key-1", 0));
    EXPECT_EQ(std::string("value"), parser.getOr<std::string>("quoted key", ""));
    EXPECT_EQ(2, parser.getOr<int>("literal key", 0));
    EXPECT_EQ(42, parser.getOr<int>("a.b.c", 0));
    EXPECT_EQ(std::string("deep"), parser.getOr<std::string>("a.b.d", ""));
    EXPECT_TRUE(parser.has("a"));
    EXPECT_TRUE(parser.has("a.b"));
    EXPECT_FALSE(parser.has("a.b.missing"));
}

TEST(TomlConfigTest, ParsesArrays) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = "ports = [8001, 8002, 8003]\n"
                       "tags = [\n"
                       "  \"alpha\", # comment inside array\n"
                       "  'beta',\n"
                       "]\n"
                       "empty = []\n"
                       "flags = [true, false]\n"
                       "weights = [1.5, 2.5]\n";
    ASSERT_TRUE(parser.parseString(text).isOk());

    auto ports = parser.get<std::vector<int>>("ports");
    ASSERT_TRUE(ports.isOk());
    EXPECT_EQ(std::vector<int>({8001, 8002, 8003}), ports.value());
    auto secondPort = parser.get<int>("ports", 1);
    ASSERT_TRUE(secondPort.isOk());
    EXPECT_EQ(8002, secondPort.value());
    auto firstPort = parser.get<int>("ports", 0);
    ASSERT_TRUE(firstPort.isOk());
    EXPECT_EQ(8001, firstPort.value());

    auto tags = parser.get<std::vector<std::string>>("tags");
    ASSERT_TRUE(tags.isOk());
    EXPECT_EQ(std::vector<std::string>({"alpha", "beta"}), tags.value());

    auto empty = parser.get<std::vector<int>>("empty");
    ASSERT_TRUE(empty.isOk());
    EXPECT_TRUE(empty.value().empty());

    auto firstFlag = parser.get<bool>("flags", 0);
    ASSERT_TRUE(firstFlag.isOk());
    EXPECT_TRUE(firstFlag.value());
    auto secondFlag = parser.get<bool>("flags", 1);
    ASSERT_TRUE(secondFlag.isOk());
    EXPECT_FALSE(secondFlag.value());

    auto secondWeight = parser.get<double>("weights", 1);
    ASSERT_TRUE(secondWeight.isOk());
    EXPECT_DOUBLE_EQ(2.5, secondWeight.value());

    auto outOfRange = parser.get<int>("ports", 99);
    ASSERT_TRUE(outOfRange.isErr());
    EXPECT_EQ(ConfigStatus::Code::KeyNotFound, outOfRange.error().code);
}

TEST(TomlConfigTest, ParsesNestedArraysAndMixedTypes) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = "nested = [[1, 2], [3, 4]]\n"
                       "mixed = [1, \"two\", true]\n";
    ASSERT_TRUE(parser.parseString(text).isOk());

    EXPECT_TRUE(parser.has("nested"));
    auto nested = parser.get<std::vector<int>>("nested");
    ASSERT_TRUE(nested.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, nested.error().code);

    auto mixedInt = parser.get<int>("mixed", 0);
    ASSERT_TRUE(mixedInt.isOk());
    EXPECT_EQ(1, mixedInt.value());
    auto mixedString = parser.get<std::string>("mixed", 1);
    ASSERT_TRUE(mixedString.isOk());
    EXPECT_EQ(std::string("two"), mixedString.value());
    auto mixedFlag = parser.get<bool>("mixed", 2);
    ASSERT_TRUE(mixedFlag.isOk());
    EXPECT_TRUE(mixedFlag.value());
}

TEST(TomlConfigTest, ParsesInlineTables) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = "point = { x = 1, y = 2 }\n"
                       "nested = { a = { b = \"c\" }, list = [1, 2] }\n"
                       "empty = {}\n";
    ASSERT_TRUE(parser.parseString(text).isOk());

    EXPECT_EQ(1, parser.getOr<int>("point.x", 0));
    EXPECT_EQ(2, parser.getOr<int>("point.y", 0));
    EXPECT_EQ(std::string("c"), parser.getOr<std::string>("nested.a.b", ""));
    auto list = parser.get<std::vector<int>>("nested.list");
    ASSERT_TRUE(list.isOk());
    EXPECT_EQ(std::vector<int>({1, 2}), list.value());

    EXPECT_TRUE(parser.has("empty"));
    auto empty = parser.get<std::string>("empty");
    ASSERT_TRUE(empty.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, empty.error().code);
}

TEST(TomlConfigTest, ParsesStringsAndEscapes) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = R"(basic = "hello \"world\"\n\t\\ end"
unicode = "\u4F60\u597D"
literal = 'C:\Users\name'
multi = """
line one
line two"""
multiLiteral = '''
raw \n stays
'''
)";
    ASSERT_TRUE(parser.parseString(text).isOk());

    EXPECT_EQ(std::string("hello \"world\"\n\t\\ end"),
              parser.getOr<std::string>("basic", ""));
    EXPECT_EQ(std::string("\xE4\xBD\xA0\xE5\xA5\xBD"), parser.getOr<std::string>("unicode", ""));
    EXPECT_EQ(std::string("C:\\Users\\name"), parser.getOr<std::string>("literal", ""));
    EXPECT_EQ(std::string("line one\nline two"), parser.getOr<std::string>("multi", ""));
    EXPECT_EQ(std::string("raw \\n stays\n"), parser.getOr<std::string>("multiLiteral", ""));

    // Line-ending backslash trims the newline and following indentation.
    const char* continued = "joined = \"\"\"a \\\n   b\"\"\"\n";
    ASSERT_TRUE(parser.parseString(continued).isOk());
    EXPECT_EQ(std::string("a b"), parser.getOr<std::string>("joined", ""));
}

TEST(TomlConfigTest, ParsesNumbers) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = "dec = 1_000_000\n"
                       "neg = -42\n"
                       "pos = +17\n"
                       "hex = 0xDEAD_BEEF\n"
                       "oct = 0o755\n"
                       "bin = 0b1101\n"
                       "pi = 3.1415\n"
                       "exp = 5e+22\n"
                       "negExp = -2E-2\n"
                       "under = 9_224_617.445_991_228\n";
    ASSERT_TRUE(parser.parseString(text).isOk());

    auto dec = parser.get<long long>("dec");
    ASSERT_TRUE(dec.isOk());
    EXPECT_EQ(1000000LL, dec.value());
    EXPECT_EQ(1000000u, parser.getOr<unsigned>("dec", 0u));
    EXPECT_EQ(-42, parser.getOr<int>("neg", 0));
    EXPECT_EQ(17, parser.getOr<int>("pos", 0));
    auto hex = parser.get<long long>("hex");
    ASSERT_TRUE(hex.isOk());
    EXPECT_EQ(3735928559LL, hex.value());
    EXPECT_EQ(493, parser.getOr<int>("oct", 0));
    EXPECT_EQ(13, parser.getOr<int>("bin", 0));
    EXPECT_DOUBLE_EQ(3.1415, parser.getOr<double>("pi", 0.0));
    EXPECT_DOUBLE_EQ(5e22, parser.getOr<double>("exp", 0.0));
    EXPECT_DOUBLE_EQ(-2e-2, parser.getOr<double>("negExp", 0.0));
    EXPECT_DOUBLE_EQ(9224617.445991228, parser.getOr<double>("under", 0.0));
}

TEST(TomlConfigTest, ParsesArrayOfTables) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const char* text = "[[products]]\n"
                       "name = \"Hammer\"\n"
                       "sku = 738594937\n"
                       "\n"
                       "[[products]]\n"
                       "name = \"Nail\"\n"
                       "sku = 284758393\n"
                       "\n"
                       "[products.details]\n"
                       "color = \"gray\"\n";
    ASSERT_TRUE(parser.parseString(text).isOk());
    EXPECT_TRUE(parser.has("products"));

    auto scalar = parser.get<std::string>("products");
    ASSERT_TRUE(scalar.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, scalar.error().code);

    // Path lookups descend into the most recent array element.
    EXPECT_EQ("Nail", parser.getOr<std::string>("products.name", ""));
    EXPECT_EQ(284758393, parser.getOr<int>("products.sku", 0));
    EXPECT_EQ("gray", parser.getOr<std::string>("products.details.color", ""));

    const std::string path = tempPath("array_tables");
    ASSERT_TRUE(parser.save(path).isOk());
    const std::string saved = readFile(path);
    EXPECT_NE(std::string::npos, saved.find("[[products]]"));
    EXPECT_NE(std::string::npos, saved.find("[products.details]"));

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_TRUE(reloaded.has("products"));
    EXPECT_EQ("Nail", reloaded.getOr<std::string>("products.name", ""));

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(TomlConfigTest, ReportsParseErrorsWithLineNumbers) {
    auto expectParseError = [](const std::string& text, const std::string& needle) {
        ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
        auto result = parser.parseString(text);
        ASSERT_TRUE(result.isErr()) << text;
        EXPECT_EQ(ConfigStatus::Code::ParseError, result.error().code) << text;
        EXPECT_NE(std::string::npos, result.error().message.find("line ")) << text;
        if (!needle.empty()) {
            EXPECT_NE(std::string::npos, result.error().message.find(needle))
                << text << " -> " << result.error().message;
        }
    };

    expectParseError("a = 1\na = 2\n", "duplicate key");
    expectParseError("[a]\nx = 1\n[a]\ny = 2\n", "duplicate table");
    expectParseError("a = 1\na.b = 2\n", "conflicts with a non-table value");
    expectParseError("a.b = 1\n[a]\n", "dotted key");
    expectParseError("a = \"unterminated", "unterminated string");
    expectParseError("a = \"unterminated\n", "newline is not allowed");
    expectParseError("a = \"bad \\q escape\"\n", "invalid escape");
    expectParseError("a = \"\\uD800\"\n", "unicode");
    expectParseError("a = 1.2.3\n", "invalid float");
    expectParseError("a = 01\n", "leading zero");
    expectParseError("a = 0x\n", "invalid integer");
    expectParseError("a = 99999999999999999999\n", "out of range");
    expectParseError("a = @\n", "unexpected character");
    expectParseError("a = trueX\n", "invalid value");
    expectParseError("= 1\n", "expected a key");
    expectParseError("[server\nport = 1\n", "expected ']'");
    expectParseError("[[server]\n", "expected ']]'");
    expectParseError("[a] extra\n", "unexpected text");
    expectParseError("a = [1, 2\n", "unterminated array");
    expectParseError("a = [1 2]\n", "expected ',' or ']'");
    expectParseError("a = { x = 1\n", "inline table");
    expectParseError("a = { x = 1", "unterminated inline table");
    expectParseError("a = { x = 1, }\n", "trailing comma");
    expectParseError("a = { x = 1 y = 2 }\n", "expected ',' or '}'");
    expectParseError("a = [1, 2]\n[[a]]\n", "not an array of tables");
    expectParseError("[a]\n[[a]]\n", "not an array of tables");
    expectParseError("[[a]]\n[a]\n", "array of tables, not a table");
    // TOML 1.0 allows at most two quotes before the closing delimiter.
    expectParseError("a = \"\"\"x\"\"\"\"\"\"\n", "too many quotes");
    expectParseError("a = '''x''''''\n", "too many quotes");
    // A line-ending backslash must be followed by a newline.
    expectParseError("a = \"\"\"x\\ y\"\"\"\n", "backslash must be followed by a newline");
}

TEST(TomlConfigTest, NonAsciiPathRoundTrip) {
    const bbcore::Result<bbcore::fs::TempDir, std::string> temp =
        bbcore::fs::TempDir::create("bbcore_toml_utf8");
    ASSERT_TRUE(temp.isOk()) << temp.error();
    const std::string path = (temp.value().path() / "配置_中文.toml").string();

    ASSERT_EQ(bbcore::config::detail::WriteFileStatus::Ok,
              bbcore::config::detail::writeFileText(path, "name = \"中文\"\nport = 8080\n"));
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseFile(path).isOk());
    EXPECT_EQ(std::string("中文"), parser.getOr<std::string>("name", ""));
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));

    // save() must also handle the non-ASCII path.
    ASSERT_TRUE(parser.set<std::string>("port", "9090").isOk());
    ASSERT_TRUE(parser.save(path).isOk());
    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(9090, reloaded.getOr<int>("port", 0));
}

TEST(TomlConfigTest, ErrorMessagePointsAtFailingLine) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);

    auto duplicate = parser.parseString("ok = 1\ndup = 1\ndup = 2\n");
    ASSERT_TRUE(duplicate.isErr());
    EXPECT_NE(std::string::npos, duplicate.error().message.find("line 3"));

    auto inArray = parser.parseString("a = [\n  1,\n  @\n]\n");
    ASSERT_TRUE(inArray.isErr());
    EXPECT_NE(std::string::npos, inArray.error().message.find("line 3"));
}

TEST(TomlConfigTest, FailedParseDropsPreviousDocument) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("a = 1\n").isOk());
    EXPECT_TRUE(parser.has("a"));

    ASSERT_TRUE(parser.parseString("this is not toml\n").isErr());
    EXPECT_FALSE(parser.has("a"));
}

TEST(TomlConfigTest, ReportsFileNotFound) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    auto result = parser.parseFile("definitely_missing_toml_file");
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::FileNotFound, result.error().code);
}

TEST(TomlConfigTest, HandlesBomAndCrlf) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("\xEF\xBB\xBFname = \"demo\"\r\nport = 8080\r\n").isOk());
    EXPECT_EQ(std::string("demo"), parser.getOr<std::string>("name", ""));
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));
}

TEST(TomlConfigTest, TypeMappingAndErrors) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    EXPECT_EQ(std::string("8080"), parser.getOr<std::string>("port", ""));
    auto asLongLong = parser.get<long long>("port");
    ASSERT_TRUE(asLongLong.isOk());
    EXPECT_EQ(8080LL, asLongLong.value());
    auto timeout = parser.get<double>("timeout");
    ASSERT_TRUE(timeout.isOk());
    EXPECT_DOUBLE_EQ(2.5, timeout.value());
    auto tls = parser.get<bool>("server.tls");
    ASSERT_TRUE(tls.isOk());
    EXPECT_TRUE(tls.value());

    auto wrongType = parser.get<int>("name");
    ASSERT_TRUE(wrongType.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, wrongType.error().code);

    auto missing = parser.get<int>("missing");
    ASSERT_TRUE(missing.isErr());
    EXPECT_EQ(ConfigStatus::Code::KeyNotFound, missing.error().code);

    auto tableAsScalar = parser.get<std::string>("server");
    ASSERT_TRUE(tableAsScalar.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, tableAsScalar.error().code);

    auto scalarAsArray = parser.get<std::vector<int>>("name");
    ASSERT_TRUE(scalarAsArray.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, scalarAsArray.error().code);

    auto nonArrayElement = parser.get<int>("name", 0);
    ASSERT_TRUE(nonArrayElement.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, nonArrayElement.error().code);

    EXPECT_EQ(8080, parser.getOr<int>("missing", 8080));
    EXPECT_EQ(8080, parser.getOr<int>("port", 0));
}

TEST(TomlConfigTest, EnvFirstOverridesFile) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString(kSample).isOk());

    setEnv("BB_TOML_TEST_PORT", "9090");
    auto fromEnv = parser.getEnvFirst<int>("BB_TOML_TEST_PORT", "port");
    ASSERT_TRUE(fromEnv.isOk());
    EXPECT_EQ(9090, fromEnv.value());

    unsetEnv("BB_TOML_TEST_PORT");
    auto fromFile = parser.getEnvFirst<int>("BB_TOML_TEST_PORT", "port");
    ASSERT_TRUE(fromFile.isOk());
    EXPECT_EQ(8080, fromFile.value());
}

TEST(TomlConfigTest, SerdeIntegration) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("[server]\nhost = \"0.0.0.0\"\nport = 8080\n").isOk());

    auto cfg = parser.get<ServerConfig>("server");
    ASSERT_TRUE(cfg.isOk());
    EXPECT_EQ(std::string("0.0.0.0"), cfg.value().host);
    EXPECT_EQ(8080, cfg.value().port);
}

TEST(TomlConfigTest, SerdeWrite) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ServerConfig cfg{"127.0.0.1", 9000};
    ASSERT_TRUE(parser.set<ServerConfig>("server", cfg).isOk());

    EXPECT_EQ(std::string("127.0.0.1"), parser.getOr<std::string>("server.host", ""));
    EXPECT_EQ(9000, parser.getOr<int>("server.port", 0));
}

TEST(TomlConfigWriteTest, SetAndSaveRoundTrips) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString(kSample).isOk());
    ASSERT_TRUE(parser.set<int>("server.port", 9091).isOk());
    ASSERT_TRUE(parser.set<std::string>("server.mode", "prod").isOk());
    ASSERT_TRUE(parser.set<std::vector<int>>("server.ports", {8001, 8002}).isOk());
    ASSERT_TRUE(parser.set<double>("server.timeout", 2.5).isOk());
    ASSERT_TRUE(parser.set<bool>("server.tls", true).isOk());

    const std::string path = tempPath("roundtrip");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(9091, reloaded.getOr<int>("server.port", 0));
    EXPECT_EQ(std::string("prod"), reloaded.getOr<std::string>("server.mode", ""));
    auto ports = reloaded.get<std::vector<int>>("server.ports");
    ASSERT_TRUE(ports.isOk());
    EXPECT_EQ(std::vector<int>({8001, 8002}), ports.value());
    EXPECT_DOUBLE_EQ(2.5, reloaded.getOr<double>("server.timeout", 0.0));
    EXPECT_TRUE(reloaded.getOr<bool>("server.tls", false));

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(TomlConfigWriteTest, SetCreatesMissingKeys) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.set<int>("brandNew", 7).isOk());
    ASSERT_TRUE(parser.set<std::string>("nested.deep", "x").isOk());
    ASSERT_TRUE(parser.set<std::vector<std::string>>("nested.tags", {"a b", "c\"d"}).isOk());

    EXPECT_EQ(7, parser.getOr<int>("brandNew", 0));
    EXPECT_EQ(std::string("x"), parser.getOr<std::string>("nested.deep", ""));

    const std::string path = tempPath("missing_keys");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(7, reloaded.getOr<int>("brandNew", 0));
    EXPECT_EQ(std::string("x"), reloaded.getOr<std::string>("nested.deep", ""));
    auto tags = reloaded.get<std::vector<std::string>>("nested.tags");
    ASSERT_TRUE(tags.isOk());
    EXPECT_EQ(std::vector<std::string>({"a b", "c\"d"}), tags.value());

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(TomlConfigWriteTest, SetBeforeParseCreatesDocument) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.set<int>("port", 1234).isOk());
    EXPECT_EQ(1234, parser.getOr<int>("port", 0));
}

TEST(TomlConfigWriteTest, SaveEscapesStringsAndQuotesKeys) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.set<std::string>("text", "line1\nline2\t\"quote\"\\").isOk());
    ASSERT_TRUE(parser.set<std::string>("weird key", "v").isOk());
    ASSERT_TRUE(parser.set<std::string>("empty", "").isOk());

    const std::string path = tempPath("escaping");
    ASSERT_TRUE(parser.save(path).isOk());
    const std::string saved = readFile(path);
    EXPECT_NE(std::string::npos, saved.find("\"weird key\" = \"v\""));

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(std::string("line1\nline2\t\"quote\"\\"),
              reloaded.getOr<std::string>("text", ""));
    EXPECT_EQ(std::string("v"), reloaded.getOr<std::string>("weird key", ""));
    EXPECT_TRUE(reloaded.has("empty"));
    EXPECT_EQ(std::string(""), reloaded.getOr<std::string>("empty", "fallback"));

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(TomlConfigWriteTest, SaveDoubleKeepsFloatSyntax) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.set<double>("ratio", 2.0).isOk());

    const std::string path = tempPath("double");
    ASSERT_TRUE(parser.save(path).isOk());
    const std::string saved = readFile(path);
    EXPECT_NE(std::string::npos, saved.find("ratio = 2.0"));

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    auto ratio = reloaded.get<double>("ratio");
    ASSERT_TRUE(ratio.isOk());
    EXPECT_DOUBLE_EQ(2.0, ratio.value());

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(TomlConfigWriteTest, SaveInlineTableAsSection) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("point = { x = 1, y = 2 }\n").isOk());

    const std::string path = tempPath("inline");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(reloaded.parseFile(path).isOk());
    EXPECT_EQ(1, reloaded.getOr<int>("point.x", 0));
    EXPECT_EQ(2, reloaded.getOr<int>("point.y", 0));

    EXPECT_EQ(0, ::remove(path.c_str()));
}

TEST(TomlConfigWriteTest, WriteRejectsInvalidValuesAndConflicts) {
    TomlConfig config;
    ASSERT_TRUE(config.parseString("a = 1\n[t]\nx = 2\n").isOk());

    ConfigStatus status = config.setScalar("x", ConfigNodeType::Array, "[]");
    EXPECT_EQ(ConfigStatus::Code::Unsupported, status.code);

    std::vector<std::pair<ConfigNodeType, std::string>> nestedItems;
    nestedItems.push_back(std::make_pair(ConfigNodeType::Array, std::string("[]")));
    status = config.setArray("x", nestedItems);
    EXPECT_EQ(ConfigStatus::Code::Unsupported, status.code);

    status = config.setScalar("a.b", ConfigNodeType::String, "v");
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, status.code);

    status = config.setScalar("t", ConfigNodeType::String, "v");
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, status.code);

    status = config.setScalar("badInt", ConfigNodeType::Int, "abc");
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, status.code);

    status = config.setScalar("badDouble", ConfigNodeType::Double, "nan");
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, status.code);

    std::vector<std::pair<ConfigNodeType, std::string>> badItems;
    badItems.push_back(std::make_pair(ConfigNodeType::Bool, std::string("maybe")));
    status = config.setArray("badArr", badItems);
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, status.code);

    status = config.setScalar("", ConfigNodeType::String, "v");
    EXPECT_EQ(ConfigStatus::Code::KeyNotFound, status.code);

    // Failed writes leave existing values untouched.
    std::string text;
    ASSERT_TRUE(config.getString("a", text).isOk());
    EXPECT_EQ(std::string("1"), text);
    ASSERT_TRUE(config.getString("t.x", text).isOk());
    EXPECT_EQ(std::string("2"), text);
}

TEST(TomlConfigWriteTest, SaveToMissingDirectoryFails) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.set<int>("port", 1234).isOk());
    auto result = parser.save("definitely_missing_toml_dir/out.toml");
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::FileNotFound, result.error().code);
}

TEST(TomlConfigTest, UnsignedValuesRespectTomlIntegerRange) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    const unsigned long long kMaxSigned =
        static_cast<unsigned long long>((std::numeric_limits<long long>::max)());

    ASSERT_TRUE(parser.set<unsigned long long>("big", kMaxSigned).isOk());
    const std::string path = tempPath("uint_range");
    ASSERT_TRUE(parser.save(path).isOk());

    ConfigParser reloaded = ConfigParserFactory::create(ConfigType::Toml);
    const auto parsed = reloaded.parseFile(path);
    ASSERT_TRUE(parsed.isOk()) << parsed.error().message;
    EXPECT_EQ(kMaxSigned, reloaded.getOr<unsigned long long>("big", 0u));
    EXPECT_EQ(0, ::remove(path.c_str()));

    // Values above INT64_MAX cannot round-trip through TOML text, so they are
    // rejected up front instead of producing an unreadable file.
    const auto rejected =
        parser.set<unsigned long long>("tooBig", (std::numeric_limits<unsigned long long>::max)());
    ASSERT_TRUE(rejected.isErr());
    EXPECT_EQ(ConfigStatus::Code::TypeMismatch, rejected.error().code);
    EXPECT_FALSE(parser.has("tooBig"));
}

TEST(TomlConfigTest, ParseFileRejectsDirectories) {
    ConfigParser parser = ConfigParserFactory::create(ConfigType::Toml);
    ASSERT_TRUE(parser.parseString("a = 1\n").isOk());

    // "." is a directory on every platform: it must not parse as an empty
    // document that silently drops the previous values.
    const auto result = parser.parseFile(".");
    ASSERT_TRUE(result.isErr());
    EXPECT_EQ(ConfigStatus::Code::FileNotFound, result.error().code)
        << result.error().message;
    EXPECT_EQ(1, parser.getOr<int>("a", 0));
}
