#pragma once

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "bbcore/CompilerFeatures.hpp"
#include "bbcore/stdx/Any.hpp"
#include "bbcore/stdx/Result.hpp"

namespace bbcore {

// Command-line parsing for C++14, Python-argparse style:
//
//   bbcore::CommandParser parser("demo", "demo program");
//   parser.addArgument<int>("--port", "-p").defaultValue(8080).help("listen port");
//   parser.addArgument<std::string>("input").help("input file");
//   parser.addFlag("--verbose", "-v").help("verbose output");
//
//   auto parsed = parser.parseArgs(argc, argv);
//   if (parsed.isErr()) { ... }
//   if (parsed.value().helpRequested()) { ... }
//   int port = parsed.value().get<int>("port");
//
// Names are inferred from their spelling: `--name` is a long option, `-n` is a
// short option, anything else is positional. Supported syntax: `--name value`,
// `--name=value`, `-n value`, `-nvalue`, `-n=value`, combined short flags
// (`-vq`), `--` to stop option parsing, and an automatic `--help`. Calling
// `setVersion("1.2.3")` additionally registers `--version`.
//
// Git-style subcommands are supported via `addSubcommand`:
//
//   parser.addSubcommand("clone", "clone a repository")
//         .addArgument<int>("--depth", "-d").defaultValue(0);
//   parser.addSubcommand("commit", "record changes")
//         .addArgument<std::string>("--message", "-m").required();
//
//   auto parsed = parser.parseArgs(args);
//   const std::string& command = parsed.value().subcommand(); // "clone"
//   int depth = parsed.value().subArgs().get<int>("depth");
//
// When a parser registers subcommands, the first non-option token (that is not
// after `--`) names the subcommand; everything after it is parsed by that
// subcommand's own parser. Top-level options must therefore appear before the
// subcommand name. An unknown subcommand name is a parse error. When no
// subcommand token is given, parsing succeeds only if the top-level parser has
// no unsatisfied required arguments, and `hasSubcommand()` is false.

namespace detail {

enum class CommandParseStatus { Parsed, HelpRequested, VersionRequested };

using CommandParseResult = Result<CommandParseStatus, std::string>;

inline std::string toLower(const std::string& text) {
    std::string result = text;
    for (std::size_t index = 0; index < result.size(); ++index) {
        result[index] = static_cast<char>(std::tolower(static_cast<unsigned char>(result[index])));
    }
    return result;
}

inline std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(begin, end - begin);
}

// std::getenv is flagged deprecated by the MSVC CRT headers under warning-as-error
// builds; keep the suppression localized instead of disabling the warning globally.
inline const char* lookupEnvironment(const char* name) {
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#elif defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
    const char* value = std::getenv(name);
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    return value;
}

template <typename T, bool Signed = std::is_signed<T>::value>
struct IntegerParser;

template <typename T>
struct IntegerParser<T, true> {
    static Result<T, std::string> parse(const std::string& text) {
        if (text.empty()) {
            return Result<T, std::string>::Err("expected an integer, got an empty value");
        }
        errno = 0;
        char* end = nullptr;
        const long long value = std::strtoll(text.c_str(), &end, 10);
        if (end == text.c_str() || *end != '\0') {
            return Result<T, std::string>::Err("expected an integer, got '" + text + "'");
        }
        if (errno == ERANGE || value < static_cast<long long>(std::numeric_limits<T>::min()) ||
            value > static_cast<long long>(std::numeric_limits<T>::max())) {
            return Result<T, std::string>::Err("integer out of range: '" + text + "'");
        }
        return Result<T, std::string>::Ok(static_cast<T>(value));
    }
};

template <typename T>
struct IntegerParser<T, false> {
    static Result<T, std::string> parse(const std::string& text) {
        if (text.empty()) {
            return Result<T, std::string>::Err(
                "expected a non-negative integer, got an empty value");
        }
        if (text[0] == '-') {
            return Result<T, std::string>::Err("expected a non-negative integer, got '" + text +
                                               "'");
        }
        errno = 0;
        char* end = nullptr;
        const unsigned long long value = std::strtoull(text.c_str(), &end, 10);
        if (end == text.c_str() || *end != '\0') {
            return Result<T, std::string>::Err("expected a non-negative integer, got '" + text +
                                               "'");
        }
        if (errno == ERANGE ||
            value > static_cast<unsigned long long>(std::numeric_limits<T>::max())) {
            return Result<T, std::string>::Err("integer out of range: '" + text + "'");
        }
        return Result<T, std::string>::Ok(static_cast<T>(value));
    }
};

} // namespace detail

// Conversion customization point: specialize `CommandValue<T>` to teach the
// parser about a new type. `parse` returns the value or a human-readable error;
// `toString` is used for help output; `typeName` labels the value in usage.
template <typename T, typename Enable = void>
struct CommandValue {
    static_assert(!std::is_same<T, T>::value,
                  "CommandValue<T> is not specialized; provide a bbcore::CommandValue<T> "
                  "specialization");
};

template <>
struct CommandValue<std::string> {
    static Result<std::string, std::string> parse(const std::string& text) {
        return Result<std::string, std::string>::Ok(text);
    }

    static std::string toString(const std::string& value) { return value; }
    static const char* typeName() { return "string"; }
};

template <>
struct CommandValue<bool> {
    static Result<bool, std::string> parse(const std::string& text) {
        const std::string lower = detail::toLower(text);
        if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
            return Result<bool, std::string>::Ok(true);
        }
        if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
            return Result<bool, std::string>::Ok(false);
        }
        return Result<bool, std::string>::Err(
            "expected a boolean (true/false, 1/0, yes/no, on/off), got '" + text + "'");
    }

    static std::string toString(bool value) { return value ? "true" : "false"; }
    static const char* typeName() { return "bool"; }
};

template <typename T>
struct CommandValue<T, typename std::enable_if<
    std::is_integral<T>::value && !std::is_same<T, bool>::value>::type> {
    static Result<T, std::string> parse(const std::string& text) {
        if (text.empty()) {
            return Result<T, std::string>::Err("expected an integer, got an empty value");
        }
        if (std::isspace(static_cast<unsigned char>(text[0]))) {
            return Result<T, std::string>::Err("expected an integer, got '" + text + "'");
        }
        return detail::IntegerParser<T>::parse(text);
    }

    static std::string toString(T value) { return std::to_string(value); }
    static const char* typeName() { return "integer"; }
};

template <typename T>
struct CommandValue<T, typename std::enable_if<std::is_floating_point<T>::value>::type> {
    static Result<T, std::string> parse(const std::string& text) {
        if (text.empty()) {
            return Result<T, std::string>::Err("expected a number, got an empty value");
        }
        if (std::isspace(static_cast<unsigned char>(text[0]))) {
            return Result<T, std::string>::Err("expected a number, got '" + text + "'");
        }
        errno = 0;
        char* end = nullptr;
        const long double value = std::strtold(text.c_str(), &end);
        if (end == text.c_str() || *end != '\0') {
            return Result<T, std::string>::Err("expected a number, got '" + text + "'");
        }
        if (!std::isfinite(value)) {
            return Result<T, std::string>::Err("expected a finite number, got '" + text + "'");
        }
        const long double limit = static_cast<long double>((std::numeric_limits<T>::max)());
        if (errno == ERANGE || value > limit || value < -limit) {
            return Result<T, std::string>::Err("number out of range: '" + text + "'");
        }
        const T converted = static_cast<T>(value);
        if (value != 0.0L && converted == static_cast<T>(0)) {
            return Result<T, std::string>::Err("number out of range: '" + text + "'");
        }
        return Result<T, std::string>::Ok(converted);
    }

    static std::string toString(T value) { return std::to_string(value); }
    static const char* typeName() { return "number"; }
};

template <typename T>
struct CommandValue<std::vector<T>, void> {
    static Result<std::vector<T>, std::string> parse(const std::string& text) {
        std::vector<T> values;
        if (text.empty()) {
            return Result<std::vector<T>, std::string>::Ok(std::move(values));
        }
        std::size_t start = 0;
        while (true) {
            const std::size_t comma = text.find(',', start);
            const std::string item = detail::trim(
                text.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
            Result<T, std::string> parsed = CommandValue<T>::parse(item);
            if (parsed.isErr()) {
                return Result<std::vector<T>, std::string>::Err(parsed.error());
            }
            values.push_back(std::move(parsed.value()));
            if (comma == std::string::npos) {
                break;
            }
            start = comma + 1;
        }
        return Result<std::vector<T>, std::string>::Ok(std::move(values));
    }

    static std::string toString(const std::vector<T>& values) {
        std::string result;
        for (std::size_t index = 0; index < values.size(); ++index) {
            if (index != 0) {
                result += ",";
            }
            result += CommandValue<T>::toString(values[index]);
        }
        return result;
    }

    static const char* typeName() { return "list"; }
};

namespace detail {

class CommandOptionBase {
public:
    CommandOptionBase(std::string optionName, char shortName, std::string optionHelp, bool isFlag)
        : m_name(std::move(optionName)),
          m_shortName(shortName),
          m_help(std::move(optionHelp)),
          m_isFlag(isFlag) {}

    virtual ~CommandOptionBase() {}

    const std::string& name() const noexcept { return m_name; }
    char shortName() const noexcept { return m_shortName; }
    const std::string& help() const noexcept { return m_help; }
    const std::string& envVar() const noexcept { return m_envVar; }
    const std::string& configKey() const noexcept { return m_configKey; }
    bool isFlag() const noexcept { return m_isFlag; }
    bool isPositional() const noexcept { return m_positional; }
    bool isRequired() const noexcept { return m_required; }
    bool isSet() const noexcept { return m_set; }
    // Value of a flag option; non-flag options have no boolean value.
    virtual bool flagValue() const noexcept { return false; }
    // Whether the option counts as "chosen" for group constraints. A flag that
    // was set to false (e.g. by an env/config fallback) is set but not
    // selected, so it must not trip a mutually exclusive group.
    bool isSelected() const noexcept { return m_isFlag ? (m_set && flagValue()) : m_set; }

    void markPositional() noexcept { m_positional = true; }
    void setRequired(bool required) noexcept { m_required = required; }
    void setHelp(std::string text) { m_help = std::move(text); }
    void setEnvVar(std::string name) { m_envVar = std::move(name); }
    void setConfigKey(std::string key) { m_configKey = std::move(key); }

    virtual bool assign(const std::string& text, std::string& error) = 0;
    virtual void setFlag() {}
    virtual void setFlagValue(bool) {}
    virtual void reset() = 0;
    virtual std::string defaultValueText() const = 0;
    virtual const char* typeName() const = 0;

protected:
    std::string m_name;
    char m_shortName;
    std::string m_help;
    std::string m_envVar;
    std::string m_configKey;
    bool m_isFlag;
    bool m_positional = false;
    bool m_required = false;
    bool m_set = false;
};

class CommandFlag : public CommandOptionBase {
public:
    CommandFlag(std::string optionName, char shortName, std::string optionHelp)
        : CommandOptionBase(std::move(optionName), shortName, std::move(optionHelp), true) {}

    bool value() const noexcept { return m_value; }

    bool flagValue() const noexcept override { return m_value; }

    bool assign(const std::string&, std::string& error) override {
        error = "flag '--" + m_name + "' does not take a value";
        return false;
    }

    void setFlag() override { setFlagValue(true); }

    void setFlagValue(bool value) override {
        m_value = value;
        m_set = true;
    }

    void reset() override {
        m_value = false;
        m_set = false;
    }

    std::string defaultValueText() const override { return "false"; }
    const char* typeName() const override { return "flag"; }

private:
    bool m_value = false;
};

template <typename T>
class CommandOption : public CommandOptionBase {
    static_assert(std::is_copy_constructible<T>::value,
                  "CommandOption<T> requires a copy-constructible T");
    static_assert(std::is_copy_assignable<T>::value,
                  "CommandOption<T> requires a copy-assignable T");
    static_assert(std::is_move_assignable<T>::value,
                  "CommandOption<T> requires a move-assignable T");

public:
    CommandOption(std::string optionName, char shortName, std::string optionHelp, T initialValue)
        : CommandOptionBase(std::move(optionName), shortName, std::move(optionHelp), false),
          m_value(std::move(initialValue)),
          m_defaultValue(m_value) {}

    const T& value() const noexcept { return m_value; }

    CommandOption& defaultValue(T newDefault) {
        m_defaultValue = std::move(newDefault);
        if (!m_set) {
            m_value = m_defaultValue;
        }
        return *this;
    }

    bool assign(const std::string& text, std::string& error) override {
        Result<T, std::string> parsed = CommandValue<T>::parse(text);
        if (parsed.isErr()) {
            error = (m_positional ? "<" + m_name + ">" : "--" + m_name) + ": " + parsed.error();
            return false;
        }
        m_value = std::move(parsed.value());
        m_set = true;
        return true;
    }

    void reset() override {
        m_value = m_defaultValue;
        m_set = false;
    }

    std::string defaultValueText() const override {
        return CommandValue<T>::toString(m_defaultValue);
    }

    const char* typeName() const override { return CommandValue<T>::typeName(); }

private:
    T m_value;
    T m_defaultValue;
};

} // namespace detail

// Python-argparse-style namespace: the result of `CommandParser::parseArgs`.
//
// When the parser registers subcommands and one was selected, `subcommand()`
// holds its name and `subArgs()` holds the namespace built by the subcommand's
// own parser. `helpRequested()` is true for a top-level `--help` as well as for
// a subcommand `--help`; in the latter case `hasSubcommand()` is true and
// `subArgs().helpRequested()` is also true.
//
// `versionRequested()` behaves the same way for the `--version` flag registered
// by `CommandParser::setVersion`, and `versionText()` holds the top-level
// version string; when the flag was given inside a subcommand whose parser has
// its own version text and the top-level one is empty, the subcommand's text is
// reported instead.
//
// A help or version request short-circuits parsing, so the value namespace may
// be empty (or only partially filled) whenever `helpRequested()` or
// `versionRequested()` is true; read values only on the normal path.
class CommandArgs {
public:
    CommandArgs() = default;

    bool helpRequested() const noexcept { return m_helpRequested; }
    bool versionRequested() const noexcept { return m_versionRequested; }
    const std::string& versionText() const noexcept { return m_versionText; }
    bool hasSubcommand() const noexcept { return !m_subcommand.empty(); }
    const std::string& subcommand() const noexcept { return m_subcommand; }
    const CommandArgs& subArgs() const noexcept {
        static const CommandArgs kEmpty;
        return m_subArgs ? *m_subArgs : kEmpty;
    }
    bool has(const std::string& name) const { return m_values.find(name) != m_values.end(); }
    // `isSet` is true when the value was explicitly provided by any source --
    // the command line, an environment variable, or config fallback (including
    // an env/config-provided flag set to false); otherwise it is the declared
    // default value.
    bool isSet(const std::string& name) const { return m_provided.find(name) != m_provided.end(); }

    template <typename T>
    T get(const std::string& name) const {
        const T* value = find<T>(name);
        if (value == nullptr) {
            throw std::invalid_argument("argument '" + name +
                                        "' is missing or has a different type");
        }
        return *value;
    }

    template <typename T>
    Result<T, std::string> tryGet(const std::string& name) const {
        const T* value = find<T>(name);
        if (value == nullptr) {
            return Result<T, std::string>::Err("argument '" + name +
                                               "' is missing or has a different type");
        }
        return Result<T, std::string>::Ok(*value);
    }

private:
    friend class CommandParser;

    template <typename T>
    const T* find(const std::string& name) const {
        std::unordered_map<std::string, Any>::const_iterator found = m_values.find(name);
        if (found == m_values.end()) {
            return nullptr;
        }
        return found->second.get<T>();
    }

    std::unordered_map<std::string, Any> m_values;
    std::unordered_set<std::string> m_provided;
    std::shared_ptr<CommandArgs> m_subArgs;
    std::string m_subcommand;
    std::string m_versionText;
    bool m_helpRequested = false;
    bool m_versionRequested = false;
};

// Shell dialects understood by `CommandParser::completionScript`.
enum class CompletionShell { Bash, Zsh, Fish };

template <typename T>
class ArgumentBuilder {
public:
    explicit ArgumentBuilder(detail::CommandOption<T>& option,
                             std::function<void()> rollback = std::function<void()>())
        : m_option(&option), m_rollback(std::move(rollback)) {}

    ArgumentBuilder& defaultValue(T value) {
        m_option->defaultValue(std::move(value));
        if (m_option->isPositional()) {
            m_option->setRequired(false);
        }
        return *this;
    }

    ArgumentBuilder& help(std::string text) {
        m_option->setHelp(std::move(text));
        return *this;
    }

    ArgumentBuilder& required(bool required = true) {
        m_option->setRequired(required);
        return *this;
    }

    // Falls back to this environment variable when the option is not given on
    // the command line. Only applicable to non-positional arguments.
    ArgumentBuilder& env(std::string name) {
        if (m_option->isPositional()) {
            rollback();
            throw std::invalid_argument("positional arguments cannot use env fallback");
        }
        if (name.empty()) {
            rollback();
            throw std::invalid_argument("environment variable name must not be empty");
        }
        m_option->setEnvVar(std::move(name));
        return *this;
    }

    // Falls back to this config key (looked up through
    // CommandParser::setConfigLookup) when neither the command line nor the
    // environment variable provided a value. Non-positional arguments only.
    ArgumentBuilder& configKey(std::string key) {
        if (m_option->isPositional()) {
            rollback();
            throw std::invalid_argument("positional arguments cannot use config fallback");
        }
        if (key.empty()) {
            rollback();
            throw std::invalid_argument("config key must not be empty");
        }
        m_option->setConfigKey(std::move(key));
        return *this;
    }

    // Chains an extra rollback action that runs before this builder's own
    // registration rollback (used by groups to drop their member entry too).
    ArgumentBuilder& prependRollback(std::function<void()> extra) {
        if (!extra) {
            return *this;
        }
        const std::function<void()> previous = m_rollback;
        m_rollback = [previous, extra]() {
            extra();
            if (previous) {
                previous();
            }
        };
        return *this;
    }

private:
    void rollback() {
        if (m_rollback) {
            m_rollback();
            m_rollback = std::function<void()>();
        }
    }

    detail::CommandOption<T>* m_option;
    std::function<void()> m_rollback;
};

class FlagBuilder {
public:
    explicit FlagBuilder(detail::CommandFlag& flag,
                         std::function<void()> rollback = std::function<void()>())
        : m_flag(&flag), m_rollback(std::move(rollback)) {}

    FlagBuilder& help(std::string text) {
        m_flag->setHelp(std::move(text));
        return *this;
    }

    FlagBuilder& required(bool required = true) {
        m_flag->setRequired(required);
        return *this;
    }

    FlagBuilder& env(std::string name) {
        if (name.empty()) {
            rollback();
            throw std::invalid_argument("environment variable name must not be empty");
        }
        m_flag->setEnvVar(std::move(name));
        return *this;
    }

    FlagBuilder& configKey(std::string key) {
        if (key.empty()) {
            rollback();
            throw std::invalid_argument("config key must not be empty");
        }
        m_flag->setConfigKey(std::move(key));
        return *this;
    }

    // Chains an extra rollback action that runs before this builder's own
    // registration rollback (used by groups to drop their member entry too).
    FlagBuilder& prependRollback(std::function<void()> extra) {
        if (!extra) {
            return *this;
        }
        const std::function<void()> previous = m_rollback;
        m_rollback = [previous, extra]() {
            extra();
            if (previous) {
                previous();
            }
        };
        return *this;
    }

private:
    void rollback() {
        if (m_rollback) {
            m_rollback();
            m_rollback = std::function<void()>();
        }
    }

    detail::CommandFlag* m_flag;
    std::function<void()> m_rollback;
};

class CommandParser {
    struct ParseContext {
        std::string subcommandName;
        std::vector<std::string> subcommandArgs;
        CommandParser* subcommandParser = nullptr;
    };

    struct SubcommandEntry {
        std::string name;
        std::string help;
        std::unique_ptr<CommandParser> parser;
    };

public:
    using ConfigLookup =
        std::function<bool(const std::string& key, std::string& value, std::string& error)>;

    explicit CommandParser(std::string program, std::string description = std::string())
        : m_program(std::move(program)), m_description(std::move(description)) {
        std::unique_ptr<detail::CommandFlag> helpFlag(
            new detail::CommandFlag("help", '\0', "show this help message and exit"));
        m_helpFlag = helpFlag.get();
        registerOption(std::move(helpFlag));
    }

    // The parser owns raw pointers into its option containers and CommandGroup
    // keeps a back-pointer to this object, so neither copying nor moving is
    // safe; both are deleted instead of silently generating broken operations.
    CommandParser(const CommandParser&) = delete;
    CommandParser& operator=(const CommandParser&) = delete;
    CommandParser(CommandParser&&) = delete;
    CommandParser& operator=(CommandParser&&) = delete;

    template <typename T, typename... Names>
    ArgumentBuilder<T> addArgument(Names&&... names) {
        static_assert(std::is_default_constructible<T>::value,
                      "addArgument<T> requires a default-constructible T");
        std::vector<std::string> nameList;
        collectNames(nameList, std::forward<Names>(names)...);
        ParsedNames parsed = parseNames(nameList);
        if (parsed.hasPositional) {
            if (m_argumentNames.find(parsed.positionalName) != m_argumentNames.end()) {
                throw std::invalid_argument("duplicate argument '" + parsed.positionalName + "'");
            }
            if (m_longIndex.find(parsed.positionalName) != m_longIndex.end()) {
                throw std::invalid_argument("argument '" + parsed.positionalName +
                                            "' clashes with an option of the same name");
            }
            detail::CommandOption<T>& created =
                addPositional<T>(parsed.positionalName, std::string(), T(), true);
            registerArgument(parsed.positionalName, created);
            const std::string registeredName = parsed.positionalName;
            return ArgumentBuilder<T>(created, [this, registeredName]() {
                rollbackArgument(registeredName);
            });
        }
        const std::string longName =
            parsed.hasLong ? parsed.longName : std::string(1, parsed.shortName);
        if (m_argumentNames.find(longName) != m_argumentNames.end()) {
            throw std::invalid_argument("duplicate argument '" + longName + "'");
        }
        detail::CommandOption<T>& created =
            addOption<T>(longName, parsed.shortName, std::string(), T());
        registerArgument(longName, created);
        return ArgumentBuilder<T>(created, [this, longName]() { rollbackArgument(longName); });
    }

    template <typename... Names>
    FlagBuilder addFlag(Names&&... names) {
        std::vector<std::string> nameList;
        collectNames(nameList, std::forward<Names>(names)...);
        ParsedNames parsed = parseNames(nameList);
        if (parsed.hasPositional) {
            throw std::invalid_argument("flags cannot be positional");
        }
        const std::string longName =
            parsed.hasLong ? parsed.longName : std::string(1, parsed.shortName);
        if (m_argumentNames.find(longName) != m_argumentNames.end()) {
            throw std::invalid_argument("duplicate argument '" + longName + "'");
        }
        std::unique_ptr<detail::CommandFlag> created(
            new detail::CommandFlag(longName, parsed.shortName, std::string()));
        detail::CommandFlag* raw = created.get();
        registerOption(std::move(created));
        registerFlag(longName, *raw);
        return FlagBuilder(*raw, [this, longName]() { rollbackArgument(longName); });
    }

    // Named grouping of options for help output. Created by
    // `addArgumentGroup` (organisational only) or `addMutuallyExclusiveGroup`
    // (validation: at most one member may be set; `.required()` also demands
    // one). Declare members on the group with the same builder API as on the
    // parser; positional arguments are not allowed inside groups.
    class CommandGroup {
    public:
        CommandGroup& required(bool value = true) {
            if (!m_exclusive && value) {
                throw std::invalid_argument("only mutually exclusive groups can be required");
            }
            m_required = value;
            return *this;
        }

        CommandGroup& help(std::string text) {
            m_helpText = std::move(text);
            return *this;
        }

        const std::string& title() const noexcept { return m_title; }
        const std::string& helpText() const noexcept { return m_helpText; }
        bool isExclusive() const noexcept { return m_exclusive; }
        bool isRequired() const noexcept { return m_required; }
        const std::vector<detail::CommandOptionBase*>& members() const noexcept { return m_members; }

        template <typename T, typename... Names>
        ArgumentBuilder<T> addArgument(Names&&... names) {
            ArgumentBuilder<T> builder = m_parser->addArgument<T>(std::forward<Names>(names)...);
            detail::CommandOptionBase* option = m_parser->m_arguments.back().option;
            if (option->isPositional()) {
                const std::string name = option->name();
                m_parser->rollbackArgument(name);
                throw std::invalid_argument("positional arguments cannot be added to a group");
            }
            m_members.push_back(option);
            return builder.prependRollback([this, option]() { removeMember(option); });
        }

        template <typename... Names>
        FlagBuilder addFlag(Names&&... names) {
            FlagBuilder builder = m_parser->addFlag(std::forward<Names>(names)...);
            detail::CommandOptionBase* option = m_parser->m_arguments.back().option;
            m_members.push_back(option);
            return builder.prependRollback([this, option]() { removeMember(option); });
        }

    private:
        void removeMember(detail::CommandOptionBase* option) {
            for (std::size_t i = 0; i < m_members.size(); ++i) {
                if (m_members[i] == option) {
                    m_members.erase(m_members.begin() + static_cast<std::ptrdiff_t>(i));
                    return;
                }
            }
        }

        friend class CommandParser;
        CommandGroup(CommandParser& parser, std::string title, std::string helpText, bool exclusive)
            : m_parser(&parser),
              m_title(std::move(title)),
              m_helpText(std::move(helpText)),
              m_exclusive(exclusive),
              m_required(false) {}

        CommandParser* m_parser;
        std::string m_title;
        std::string m_helpText;
        bool m_exclusive;
        bool m_required;
        std::vector<detail::CommandOptionBase*> m_members;
    };

    CommandGroup& addArgumentGroup(const std::string& title = std::string(),
                                   const std::string& helpText = std::string()) {
        m_groups.emplace_back(new CommandGroup(*this, title, helpText, false));
        return *m_groups.back();
    }

    CommandGroup& addMutuallyExclusiveGroup(const std::string& title = std::string(),
                                            const std::string& helpText = std::string()) {
        m_groups.emplace_back(new CommandGroup(*this, title, helpText, true));
        return *m_groups.back();
    }

    // Sets the fallback source for options declaring `.configKey(...)`.
    // The callback returns true and fills `value` when the key exists.
    // Propagates to already-registered subcommands.
    CommandParser& setConfigLookup(ConfigLookup lookup) {
        m_configLookup = std::move(lookup);
        for (auto& entry : m_subcommands) {
            entry.parser->setConfigLookup(m_configLookup);
        }
        return *this;
    }

    // Registers a `--version` flag (no short name) that reports `version` and
    // exits. Parsing short-circuits on `--version` exactly like `--help`, and
    // `--help` wins when both appear. The flag propagates to subcommands --
    // both already-registered ones and ones added later -- so
    // `prog clone --version` reports the top-level version. Without a call to
    // setVersion, `--version` stays an unknown option.
    CommandParser& setVersion(const std::string& version) {
        m_versionText = version;
        if (m_versionFlag == nullptr) {
            std::unique_ptr<detail::CommandFlag> versionFlag(
                new detail::CommandFlag("version", '\0', "show version information and exit"));
            detail::CommandFlag* raw = versionFlag.get();
            registerOption(std::move(versionFlag));
            m_versionFlag = raw;
        }
        for (auto& entry : m_subcommands) {
            entry.parser->setVersion(version);
        }
        return *this;
    }

    // Registers a git-style subcommand and returns its own parser so arguments,
    // flags and positionals can be declared on it:
    //
    //   parser.addSubcommand("clone", "clone a repository")
    //         .addArgument<int>("--depth", "-d").defaultValue(0);
    //
    // Throws std::invalid_argument for an empty name, a name starting with '-',
    // or a name that is already registered.
    //
    // Once a parser registers subcommands, the first non-option token is always
    // treated as the subcommand name, so positional arguments declared on the
    // same parser are unreachable; declare positionals on the subcommand parser
    // instead.
    CommandParser& addSubcommand(const std::string& name,
                                 const std::string& help = std::string()) {
        if (name.empty()) {
            throw std::invalid_argument("subcommand name must not be empty");
        }
        if (name[0] == '-') {
            throw std::invalid_argument("invalid subcommand name '" + name + "'");
        }
        if (findSubcommand(name) != nullptr) {
            throw std::invalid_argument("duplicate subcommand '" + name + "'");
        }
        SubcommandEntry entry;
        entry.name = name;
        entry.help = help;
        entry.parser.reset(new CommandParser(m_program + " " + name, help));
        entry.parser->m_configLookup = m_configLookup;
        if (m_versionFlag != nullptr) {
            entry.parser->setVersion(m_versionText);
        }
        CommandParser* raw = entry.parser.get();
        m_subcommands.push_back(std::move(entry));
        return *raw;
    }

    CommandParser* findSubcommand(const std::string& name) {
        for (auto& entry : m_subcommands) {
            if (entry.name == name) {
                return entry.parser.get();
            }
        }
        return nullptr;
    }

    const CommandParser* findSubcommand(const std::string& name) const {
        for (const auto& entry : m_subcommands) {
            if (entry.name == name) {
                return entry.parser.get();
            }
        }
        return nullptr;
    }

    CommandParser& subcommand(const std::string& name) {
        CommandParser* found = findSubcommand(name);
        if (found == nullptr) {
            throw std::invalid_argument("unknown subcommand '" + name + "'");
        }
        return *found;
    }

    const CommandParser& subcommand(const std::string& name) const {
        const CommandParser* found = findSubcommand(name);
        if (found == nullptr) {
            throw std::invalid_argument("unknown subcommand '" + name + "'");
        }
        return *found;
    }

    bool hasSubcommands() const noexcept { return !m_subcommands.empty(); }

    // Generates a completion script for bash, zsh or fish. The script completes
    // the option/flag names and subcommand names known to this parser (and its
    // subcommands). The program name used by the script is the first token of
    // `m_program` without its directory component.
    std::string completionScript(CompletionShell shell) const {
        switch (shell) {
        case CompletionShell::Bash:
            return bashCompletionScript();
        case CompletionShell::Zsh:
            return zshCompletionScript();
        case CompletionShell::Fish:
            return fishCompletionScript();
        }
        return std::string();
    }

    Result<std::string, std::string> completionScript(const std::string& shell) const {
        const std::string lower = detail::toLower(shell);
        if (lower == "bash") {
            return Result<std::string, std::string>::Ok(
                completionScript(CompletionShell::Bash));
        }
        if (lower == "zsh") {
            return Result<std::string, std::string>::Ok(
                completionScript(CompletionShell::Zsh));
        }
        if (lower == "fish") {
            return Result<std::string, std::string>::Ok(
                completionScript(CompletionShell::Fish));
        }
        return Result<std::string, std::string>::Err(
            "unsupported shell '" + shell + "' (expected bash, zsh or fish)");
    }

    BB_NODISCARD Result<CommandArgs, std::string> parseArgs(int argc,
                                                            const char* const* argv) {
        std::vector<std::string> args;
        for (int index = 1; index < argc; ++index) {
            args.emplace_back(argv[index]);
        }
        return parseArgs(args);
    }

    BB_NODISCARD Result<CommandArgs, std::string> parseArgs(
        const std::vector<std::string>& args) {
        ParseContext context;
        detail::CommandParseResult result = parse(args, context);
        if (result.isErr()) {
            return Result<CommandArgs, std::string>::Err(result.error());
        }

        CommandArgs parsed;
        if (result.value() == detail::CommandParseStatus::HelpRequested) {
            parsed.m_helpRequested = true;
            return Result<CommandArgs, std::string>::Ok(std::move(parsed));
        }
        if (result.value() == detail::CommandParseStatus::VersionRequested) {
            parsed.m_versionRequested = true;
            parsed.m_versionText = m_versionText;
            return Result<CommandArgs, std::string>::Ok(std::move(parsed));
        }

        if (context.subcommandParser != nullptr) {
            Result<CommandArgs, std::string> sub =
                context.subcommandParser->parseArgs(context.subcommandArgs);
            if (sub.isErr()) {
                return Result<CommandArgs, std::string>::Err(sub.error());
            }
            parsed.m_subcommand = context.subcommandName;
            std::shared_ptr<CommandArgs> subArgs(new CommandArgs(std::move(sub.value())));
            if (subArgs->helpRequested()) {
                parsed.m_helpRequested = true;
                parsed.m_subArgs = subArgs;
                return Result<CommandArgs, std::string>::Ok(std::move(parsed));
            }
            if (subArgs->versionRequested()) {
                // A subcommand `--version` bubbles up. The reported text is the
                // top-level version when one was set; otherwise fall back to the
                // subcommand's own text (setVersion may have been called on the
                // subcommand parser directly).
                parsed.m_versionRequested = true;
                parsed.m_versionText =
                    m_versionText.empty() ? subArgs->versionText() : m_versionText;
                parsed.m_subArgs = subArgs;
                return Result<CommandArgs, std::string>::Ok(std::move(parsed));
            }
            parsed.m_subArgs = subArgs;
        }

        for (const auto& entry : m_arguments) {
            parsed.m_values[entry.name] = entry.value();
            if (entry.option->isSet()) {
                parsed.m_provided.insert(entry.name);
            }
        }
        return Result<CommandArgs, std::string>::Ok(std::move(parsed));
    }

    std::string usage() const {
        std::string result = "Usage: " + m_program;
        bool hasOptions = false;
        for (const auto& current : m_options) {
            if (!current->isPositional()) {
                hasOptions = true;
                break;
            }
        }
        if (hasOptions) {
            result += " [options]";
        }
        if (!m_subcommands.empty()) {
            result += " <command>";
        }
        for (const auto* current : m_positionals) {
            result += current->isRequired() ? " <" + current->name() + ">"
                                            : " [<" + current->name() + ">]";
        }
        return result;
    }

    std::string help() const {
        std::ostringstream out;
        out << usage() << "\n";
        if (!m_description.empty()) {
            out << "\n" << m_description << "\n";
        }

        std::vector<std::pair<std::string, std::string>> commandRows;
        for (const auto& current : m_subcommands) {
            commandRows.push_back(std::make_pair("  " + current.name, current.help));
        }
        if (!commandRows.empty()) {
            out << "\nCommands:\n";
            writeRows(out, commandRows);
        }

        std::unordered_set<const detail::CommandOptionBase*> grouped;
        for (const auto& group : m_groups) {
            for (const detail::CommandOptionBase* member : group->members()) {
                grouped.insert(member);
            }
            std::vector<std::pair<std::string, std::string>> rows;
            for (detail::CommandOptionBase* member : group->members()) {
                rows.push_back(std::make_pair(optionLabel(*member), optionDescription(*member)));
            }
            if (rows.empty()) {
                continue;
            }
            std::string heading = group->title();
            if (heading.empty()) {
                heading = group->isExclusive() ? "Mutually exclusive options" : "Options";
            } else if (group->isExclusive()) {
                heading += " (mutually exclusive)";
            }
            if (group->isRequired()) {
                heading += " (one required)";
            }
            out << "\n" << heading << ":\n";
            if (!group->helpText().empty()) {
                out << group->helpText() << "\n";
            }
            writeRows(out, rows);
        }

        std::vector<std::pair<std::string, std::string>> optionRows;
        for (const auto& current : m_options) {
            if (current->isPositional() || grouped.count(current.get()) != 0) {
                continue;
            }
            optionRows.push_back(
                std::make_pair(optionLabel(*current), optionDescription(*current)));
        }
        if (!optionRows.empty()) {
            out << "\nOptions:\n";
            writeRows(out, optionRows);
        }

        std::vector<std::pair<std::string, std::string>> argumentRows;
        for (const auto* current : m_positionals) {
            argumentRows.push_back(
                std::make_pair(positionalLabel(*current), optionDescription(*current)));
        }
        if (!argumentRows.empty()) {
            out << "\nArguments:\n";
            writeRows(out, argumentRows);
        }

        return out.str();
    }

private:
    struct ParsedNames {
        std::string longName;
        std::string positionalName;
        char shortName = '\0';
        bool hasLong = false;
        bool hasShort = false;
        bool hasPositional = false;
    };

    struct RegisteredArgument {
        std::string name;
        detail::CommandOptionBase* option = nullptr;
        std::function<Any()> value;
    };

    static void collectNames(std::vector<std::string>&) {}

    template <typename First, typename... Rest>
    static void collectNames(std::vector<std::string>& out, First&& first, Rest&&... rest) {
        out.emplace_back(std::forward<First>(first));
        collectNames(out, std::forward<Rest>(rest)...);
    }

    static ParsedNames parseNames(const std::vector<std::string>& names) {
        ParsedNames parsed;
        for (const std::string& name : names) {
            if (name.empty()) {
                throw std::invalid_argument("argument name must not be empty");
            }
            if (name[0] == '-') {
                if (name.size() == 2) {
                    if (name[1] == '-' || name[1] == '=') {
                        throw std::invalid_argument("invalid option name '" + name + "'");
                    }
                    if (parsed.hasShort) {
                        throw std::invalid_argument("multiple short names for one argument");
                    }
                    parsed.shortName = name[1];
                    parsed.hasShort = true;
                } else if (name.size() > 2 && name[1] == '-') {
                    const std::string longName = name.substr(2);
                    if (longName.empty() || longName[0] == '-' ||
                        longName.find('=') != std::string::npos) {
                        throw std::invalid_argument("invalid option name '" + name + "'");
                    }
                    if (parsed.hasLong) {
                        throw std::invalid_argument("multiple long names for one argument");
                    }
                    parsed.longName = longName;
                    parsed.hasLong = true;
                } else {
                    throw std::invalid_argument("invalid option name '" + name + "'");
                }
            } else {
                if (parsed.hasPositional) {
                    throw std::invalid_argument("multiple positional names for one argument");
                }
                parsed.positionalName = name;
                parsed.hasPositional = true;
            }
        }
        if (parsed.hasPositional && (parsed.hasLong || parsed.hasShort)) {
            throw std::invalid_argument("cannot mix positional and option names");
        }
        if (!parsed.hasPositional && !parsed.hasLong && !parsed.hasShort) {
            throw std::invalid_argument("argument needs at least one name");
        }
        return parsed;
    }

    void registerOption(std::unique_ptr<detail::CommandOptionBase> created) {
        if (created->name().empty()) {
            throw std::invalid_argument("option name must not be empty");
        }
        if (m_longIndex.find(created->name()) != m_longIndex.end()) {
            throw std::invalid_argument("duplicate option '--" + created->name() + "'");
        }
        if (created->shortName() != '\0' &&
            m_shortIndex.find(created->shortName()) != m_shortIndex.end()) {
            throw std::invalid_argument(std::string("duplicate short option '-") +
                                        created->shortName() + "'");
        }

        detail::CommandOptionBase* raw = created.get();
        m_longIndex[raw->name()] = raw;
        if (raw->shortName() != '\0') {
            m_shortIndex[raw->shortName()] = raw;
        }
        m_options.push_back(std::move(created));
    }

    template <typename T>
    detail::CommandOption<T>& addOption(const std::string& name, char shortName,
                                        const std::string& optionHelp, T defaultValue) {
        std::unique_ptr<detail::CommandOption<T>> created(
            new detail::CommandOption<T>(name, shortName, optionHelp, std::move(defaultValue)));
        detail::CommandOption<T>* raw = created.get();
        registerOption(std::move(created));
        return *raw;
    }

    template <typename T>
    detail::CommandOption<T>& addPositional(std::string name, std::string optionHelp,
                                            T defaultValue, bool required) {
        std::unique_ptr<detail::CommandOption<T>> created(
            new detail::CommandOption<T>(std::move(name), '\0', std::move(optionHelp),
                                         std::move(defaultValue)));
        created->markPositional();
        created->setRequired(required);
        detail::CommandOption<T>* raw = created.get();
        m_positionals.push_back(raw);
        m_options.push_back(std::move(created));
        return *raw;
    }

    template <typename T>
    void registerArgument(const std::string& name, detail::CommandOption<T>& created) {
        RegisteredArgument entry;
        entry.name = name;
        entry.option = &created;
        entry.value = [&created]() { return Any(created.value()); };
        m_arguments.push_back(std::move(entry));
        m_argumentNames.insert(name);
    }

    void registerFlag(const std::string& name, detail::CommandFlag& created) {
        RegisteredArgument entry;
        entry.name = name;
        entry.option = &created;
        entry.value = [&created]() { return Any(created.value()); };
        m_arguments.push_back(std::move(entry));
        m_argumentNames.insert(name);
    }

    // Undoes a registration whose builder rejected its configuration, so a
    // failed `.env(...)` / `.configKey(...)` leaves no half-registered option.
    void rollbackArgument(const std::string& name) {
        for (std::size_t i = 0; i < m_arguments.size(); ++i) {
            if (m_arguments[i].name != name) {
                continue;
            }
            detail::CommandOptionBase* option = m_arguments[i].option;
            m_arguments.erase(m_arguments.begin() + static_cast<std::ptrdiff_t>(i));
            m_longIndex.erase(option->name());
            if (option->shortName() != '\0') {
                m_shortIndex.erase(option->shortName());
            }
            if (option->isPositional()) {
                for (std::size_t p = 0; p < m_positionals.size(); ++p) {
                    if (m_positionals[p] == option) {
                        m_positionals.erase(m_positionals.begin() +
                                            static_cast<std::ptrdiff_t>(p));
                        break;
                    }
                }
            }
            for (std::size_t o = 0; o < m_options.size(); ++o) {
                if (m_options[o].get() == option) {
                    m_options.erase(m_options.begin() + static_cast<std::ptrdiff_t>(o));
                    break;
                }
            }
            m_argumentNames.erase(name);
            return;
        }
    }

    detail::CommandParseResult parse(const std::vector<std::string>& args,
                                     ParseContext& context) {
        resetAll();
        context.subcommandName.clear();
        context.subcommandArgs.clear();
        context.subcommandParser = nullptr;

        std::size_t positionalIndex = 0;
        bool afterTerminator = false;
        std::string error;

        for (std::size_t index = 0; index < args.size(); ++index) {
            const std::string& token = args[index];

            if (afterTerminator) {
                if (!assignPositional(token, positionalIndex, error)) {
                    return detail::CommandParseResult::Err(error);
                }
                continue;
            }

            if (token == "--") {
                afterTerminator = true;
                continue;
            }

            if (token.size() > 2 && token[0] == '-' && token[1] == '-') {
                const std::string body = token.substr(2);
                const std::size_t equals = body.find('=');
                const std::string name = equals == std::string::npos ? body : body.substr(0, equals);
                const bool hasInlineValue = equals != std::string::npos;

                std::unordered_map<std::string, detail::CommandOptionBase*>::const_iterator found =
                    m_longIndex.find(name);
                if (found == m_longIndex.end()) {
                    return detail::CommandParseResult::Err("unknown option '--" + name + "'");
                }

                detail::CommandOptionBase* current = found->second;
                if (current->isFlag()) {
                    if (hasInlineValue) {
                        return detail::CommandParseResult::Err("option '--" + name +
                                                               "' does not take a value");
                    }
                    current->setFlag();
                    if (current == m_helpFlag) {
                        // `--help` wins over anything that follows, including an
                        // unknown option, an unknown subcommand or a surplus
                        // positional token: the user asked for usage, not for a
                        // parse error.
                        context.subcommandName.clear();
                        context.subcommandArgs.clear();
                        context.subcommandParser = nullptr;
                        return detail::CommandParseResult::Ok(
                            detail::CommandParseStatus::HelpRequested);
                    }
                    if (current == m_versionFlag) {
                        // `--version` short-circuits like `--help`, but `--help`
                        // wins when both appear, so a later `--help` token still
                        // turns this into a help request.
                        context.subcommandName.clear();
                        context.subcommandArgs.clear();
                        context.subcommandParser = nullptr;
                        if (hasHelpToken(args, index + 1)) {
                            return detail::CommandParseResult::Ok(
                                detail::CommandParseStatus::HelpRequested);
                        }
                        return detail::CommandParseResult::Ok(
                            detail::CommandParseStatus::VersionRequested);
                    }
                    continue;
                }

                if (hasInlineValue) {
                    if (!current->assign(body.substr(equals + 1), error)) {
                        return detail::CommandParseResult::Err(error);
                    }
                    continue;
                }

                if (index + 1 >= args.size()) {
                    return detail::CommandParseResult::Err("option '--" + name +
                                                           "' requires a value");
                }
                if (!current->assign(args[++index], error)) {
                    return detail::CommandParseResult::Err(error);
                }
                continue;
            }

            if (token.size() > 1 && token[0] == '-') {
                for (std::size_t offset = 1; offset < token.size(); ++offset) {
                    const char shortName = token[offset];
                    std::unordered_map<char, detail::CommandOptionBase*>::const_iterator found =
                        m_shortIndex.find(shortName);
                    if (found == m_shortIndex.end()) {
                        return detail::CommandParseResult::Err(std::string("unknown option '-") +
                                                               shortName + "'");
                    }

                    detail::CommandOptionBase* current = found->second;
                    if (current->isFlag()) {
                        current->setFlag();
                        continue;
                    }

                    std::string attached = token.substr(offset + 1);
                    bool hadEquals = false;
                    if (!attached.empty() && attached[0] == '=') {
                        attached.erase(0, 1);
                        hadEquals = true;
                    }

                    if (!attached.empty() || hadEquals) {
                        if (!current->assign(attached, error)) {
                            return detail::CommandParseResult::Err(error);
                        }
                    } else {
                        if (index + 1 >= args.size()) {
                            return detail::CommandParseResult::Err(std::string("option '-") +
                                                                   shortName +
                                                                   "' requires a value");
                        }
                        if (!current->assign(args[++index], error)) {
                            return detail::CommandParseResult::Err(error);
                        }
                    }
                    break;
                }
                continue;
            }

            // First non-option token (not after `--`) names the subcommand when
            // any are registered; the remaining tokens belong to its parser.
            // Tokens after `--` keep their positional meaning on this parser.
            if (!m_subcommands.empty()) {
                CommandParser* selected = findSubcommand(token);
                if (selected == nullptr) {
                    return detail::CommandParseResult::Err("unknown subcommand '" + token + "'");
                }
                context.subcommandName = token;
                context.subcommandParser = selected;
                context.subcommandArgs.assign(
                    args.begin() + static_cast<std::ptrdiff_t>(index + 1), args.end());
                break;
            }

            if (!assignPositional(token, positionalIndex, error)) {
                return detail::CommandParseResult::Err(error);
            }
        }

        if (m_helpFlag->isSet()) {
            // A top-level `--help` wins even if a subcommand token followed it.
            context.subcommandName.clear();
            context.subcommandArgs.clear();
            context.subcommandParser = nullptr;
            return detail::CommandParseResult::Ok(detail::CommandParseStatus::HelpRequested);
        }

        // Fallback sources for options not set on the command line, in order:
        // environment variable, then config lookup, then the declared default.
        for (const auto& current : m_options) {
            if (current->isSet()) {
                continue;
            }
            if (!current->envVar().empty()) {
                const char* envValue = detail::lookupEnvironment(current->envVar().c_str());
                if (envValue != nullptr) {
                    if (!applyFallbackValue(*current, std::string(envValue),
                                            "environment variable " + current->envVar(), error)) {
                        return detail::CommandParseResult::Err(error);
                    }
                    continue;
                }
            }
            if (!current->configKey().empty() && m_configLookup) {
                std::string configValue;
                std::string lookupError;
                if (m_configLookup(current->configKey(), configValue, lookupError)) {
                    if (!applyFallbackValue(*current, configValue,
                                            "config key '" + current->configKey() + "'", error)) {
                        return detail::CommandParseResult::Err(error);
                    }
                } else if (!lookupError.empty()) {
                    return detail::CommandParseResult::Err(lookupError);
                }
            }
        }

        for (const auto& group : m_groups) {
            if (!group->isExclusive()) {
                continue;
            }
            std::vector<std::string> selected;
            for (detail::CommandOptionBase* member : group->members()) {
                if (member->isSelected()) {
                    selected.push_back("--" + member->name());
                }
            }
            const std::string prefix =
                group->title().empty() ? std::string() : "group '" + group->title() + "': ";
            if (selected.size() > 1) {
                std::string list;
                for (std::size_t i = 0; i < selected.size(); ++i) {
                    if (i != 0) {
                        list += ", ";
                    }
                    list += selected[i];
                }
                return detail::CommandParseResult::Err(prefix + "options " + list +
                                                       " are mutually exclusive");
            }
            if (group->isRequired() && selected.empty()) {
                std::string list;
                for (detail::CommandOptionBase* member : group->members()) {
                    if (!list.empty()) {
                        list += ", ";
                    }
                    list += "--" + member->name();
                }
                return detail::CommandParseResult::Err(prefix + "one of " + list +
                                                       " is required");
            }
        }

        for (const auto& current : m_options) {
            if (!current->isRequired() || current->isSet()) {
                continue;
            }
            if (current->isPositional()) {
                return detail::CommandParseResult::Err("missing required argument '<" +
                                                       current->name() + ">'");
            }
            return detail::CommandParseResult::Err("missing required option '--" +
                                                   current->name() + "'");
        }

        return detail::CommandParseResult::Ok(detail::CommandParseStatus::Parsed);
    }

    bool assignPositional(const std::string& token, std::size_t& index, std::string& error) {
        if (index >= m_positionals.size()) {
            error = "unexpected argument '" + token + "'";
            return false;
        }
        detail::CommandOptionBase* current = m_positionals[index++];
        return current->assign(token, error);
    }

    // Whether a `--help` token appears at or after `start`, stopping at the `--`
    // terminator (after which `--help` is a positional value). Used to let
    // `--help` win over `--version` regardless of their order. This scans the
    // raw token list, so a `--help` that would otherwise be consumed as an
    // option value still counts; that is intentional, because the help request
    // short-circuits parsing before any value is assigned.
    static bool hasHelpToken(const std::vector<std::string>& args, std::size_t start) {
        for (std::size_t index = start; index < args.size(); ++index) {
            if (args[index] == "--") {
                return false;
            }
            if (args[index] == "--help") {
                return true;
            }
        }
        return false;
    }

    static bool applyFallbackValue(detail::CommandOptionBase& option, const std::string& text,
                                   const std::string& source, std::string& error) {
        if (option.isFlag()) {
            const Result<bool, std::string> parsed = CommandValue<bool>::parse(text);
            if (parsed.isErr()) {
                error = source + ": " + parsed.error();
                return false;
            }
            option.setFlagValue(parsed.value());
            return true;
        }
        std::string optionError;
        if (!option.assign(text, optionError)) {
            error = source + ": " + optionError;
            return false;
        }
        return true;
    }

    void resetAll() {
        for (auto& current : m_options) {
            current->reset();
        }
    }

    static std::string optionLabel(const detail::CommandOptionBase& current) {
        std::string label;
        if (current.shortName() != '\0') {
            label = std::string("  -") + current.shortName() + ", --" + current.name();
        } else {
            label = "      --" + current.name();
        }
        if (!current.isFlag()) {
            label += " <";
            label += current.typeName();
            label += ">";
        }
        return label;
    }

    static std::string positionalLabel(const detail::CommandOptionBase& current) {
        return current.isRequired() ? "  <" + current.name() + ">"
                                    : "  [<" + current.name() + ">]";
    }

    static std::string optionDescription(const detail::CommandOptionBase& current) {
        std::string description = current.help();
        auto append = [&description](const std::string& text) {
            if (!description.empty()) {
                description += " ";
            }
            description += text;
        };
        if (current.isRequired()) {
            append("(required)");
        } else if (!current.isFlag()) {
            append("(default: " + current.defaultValueText() + ")");
        }
        if (!current.envVar().empty()) {
            append("[env: " + current.envVar() + "]");
        }
        if (!current.configKey().empty()) {
            append("[config: " + current.configKey() + "]");
        }
        return description;
    }

    static void writeRows(std::ostream& out,
                          const std::vector<std::pair<std::string, std::string>>& rows) {
        std::size_t width = 0;
        for (const auto& row : rows) {
            if (row.first.size() > width) {
                width = row.first.size();
            }
        }
        for (const auto& row : rows) {
            out << row.first;
            if (!row.second.empty()) {
                out << std::string(width - row.first.size() + 2, ' ') << row.second;
            }
            out << "\n";
        }
    }

    struct CompletionOption {
        std::string longName;
        char shortName = '\0';
        bool isFlag = false;
        std::string help;
    };

    void collectCompletionData(
        std::vector<CompletionOption>& options,
        std::vector<std::pair<std::string, std::string>>& commands) const {
        for (const auto& current : m_options) {
            if (current->isPositional()) {
                continue;
            }
            CompletionOption item;
            item.longName = current->name();
            item.shortName = current->shortName();
            item.isFlag = current->isFlag();
            item.help = current->help();
            options.push_back(item);
        }
        for (const auto& entry : m_subcommands) {
            commands.push_back(std::make_pair(entry.name, entry.help));
            entry.parser->collectCompletionData(options, commands);
        }
    }

    static std::string completionProgramName(const std::string& program) {
        const std::size_t space = program.find(' ');
        std::string text = program.substr(0, space == std::string::npos ? program.size() : space);
        const std::size_t slash = text.find_last_of("/\\");
        if (slash != std::string::npos) {
            text = text.substr(slash + 1);
        }
        if (text.empty()) {
            text = "program";
        }
        return text;
    }

    static std::string completionIdentifier(const std::string& text) {
        std::string result;
        result.reserve(text.size());
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char ch = text[i];
            const bool keep = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                              (ch >= '0' && ch <= '9');
            result.push_back(keep ? ch : '_');
        }
        if (result.empty()) {
            result = "program";
        }
        return result;
    }

    static std::string escapePosixSingleQuotes(const std::string& text) {
        std::string result;
        result.reserve(text.size());
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\'') {
                result += "'\\''";
            } else {
                result.push_back(text[i]);
            }
        }
        return result;
    }

    static std::string escapeFishSingleQuotes(const std::string& text) {
        std::string result;
        result.reserve(text.size());
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\'' || text[i] == '\\') {
                result.push_back('\\');
            }
            result.push_back(text[i]);
        }
        return result;
    }

    static bool hasCompletionLongName(const CompletionOption& option) {
        if (option.longName.empty()) {
            return false;
        }
        return option.longName.size() > 1 || option.shortName != option.longName[0];
    }

    std::string bashCompletionScript() const {
        const std::string program = completionProgramName(m_program);
        const std::string functionName =
            "_bbcore_" + completionIdentifier(program) + "_complete";
        std::vector<CompletionOption> options;
        std::vector<std::pair<std::string, std::string>> commands;
        collectCompletionData(options, commands);

        std::unordered_set<std::string> seen;
        std::string words;
        std::string valueOptions;
        auto addWord = [&](const std::string& word) {
            if (word.empty() || !seen.insert(word).second) {
                return;
            }
            if (!words.empty()) {
                words += " ";
            }
            words += word;
        };
        auto addValueOption = [&](const std::string& label) {
            if (!valueOptions.empty()) {
                valueOptions += "|";
            }
            valueOptions += label;
        };
        for (const auto& command : commands) {
            addWord(command.first);
        }
        for (const auto& option : options) {
            const bool longName = hasCompletionLongName(option);
            if (longName) {
                addWord("--" + option.longName);
            }
            if (option.shortName != '\0') {
                addWord(std::string("-") + option.shortName);
            }
            if (!option.isFlag) {
                if (longName) {
                    addValueOption("--" + option.longName);
                }
                if (option.shortName != '\0') {
                    addValueOption(std::string("-") + option.shortName);
                }
            }
        }

        std::ostringstream out;
        out << "# bash completion for " << program << " generated by bb-core\n";
        out << functionName << "() {\n";
        out << "    local cur=\"${COMP_WORDS[COMP_CWORD]}\"\n";
        out << "    local prev=\"${COMP_WORDS[COMP_CWORD-1]}\"\n";
        if (!valueOptions.empty()) {
            out << "    case \"${prev}\" in\n";
            out << "        " << valueOptions << ")\n";
            out << "            COMPREPLY=()\n";
            out << "            return 0\n";
            out << "            ;;\n";
            out << "    esac\n";
        }
        out << "    local words='" << escapePosixSingleQuotes(words) << "'\n";
        out << "    COMPREPLY=( $(compgen -W \"${words}\" -- \"${cur}\") )\n";
        out << "    return 0\n";
        out << "}\n";
        out << "complete -F " << functionName << " " << program << "\n";
        return out.str();
    }

    std::string zshCompletionScript() const {
        const std::string program = completionProgramName(m_program);
        const std::string functionName =
            "_bbcore_" + completionIdentifier(program) + "_complete";
        std::vector<CompletionOption> options;
        std::vector<std::pair<std::string, std::string>> commands;
        collectCompletionData(options, commands);
        std::ostringstream out;
        out << "#compdef " << program << "\n";
        out << functionName << "() {\n";
        out << "    local -a commands options\n";
        out << "    commands=(\n";
        for (const auto& command : commands) {
            out << "        '"
                << escapePosixSingleQuotes(command.first + ":" + command.second) << "'\n";
        }
        out << "    )\n";
        out << "    options=(\n";
        for (const auto& option : options) {
            if (hasCompletionLongName(option)) {
                out << "        '"
                    << escapePosixSingleQuotes("--" + option.longName + ":" + option.help)
                    << "'\n";
            }
            if (option.shortName != '\0') {
                out << "        '"
                    << escapePosixSingleQuotes(std::string("-") + option.shortName + ":" +
                                               option.help)
                    << "'\n";
            }
        }
        out << "    )\n";
        out << "    _describe 'command' commands\n";
        out << "    _describe 'option' options\n";
        out << "}\n";
        out << "compdef " << functionName << " " << program << "\n";
        return out.str();
    }

    std::string fishCompletionScript() const {
        const std::string program = completionProgramName(m_program);
        std::vector<CompletionOption> options;
        std::vector<std::pair<std::string, std::string>> commands;
        collectCompletionData(options, commands);
        std::ostringstream out;
        out << "# fish completion for " << program << " generated by bb-core\n";
        out << "complete -c " << program << " -e\n";
        for (const auto& command : commands) {
            out << "complete -c " << program << " -f -n \"__fish_use_subcommand\" -a '"
                << escapeFishSingleQuotes(command.first) << "'";
            if (!command.second.empty()) {
                out << " -d '" << escapeFishSingleQuotes(command.second) << "'";
            }
            out << "\n";
        }
        for (const auto& option : options) {
            out << "complete -c " << program;
            if (option.shortName != '\0') {
                out << " -s " << option.shortName;
            }
            if (hasCompletionLongName(option)) {
                out << " -l '" << escapeFishSingleQuotes(option.longName) << "'";
            }
            if (!option.isFlag) {
                out << " -r";
            }
            if (!option.help.empty()) {
                out << " -d '" << escapeFishSingleQuotes(option.help) << "'";
            }
            out << "\n";
        }
        return out.str();
    }

    std::string m_program;
    std::string m_description;
    std::vector<std::unique_ptr<detail::CommandOptionBase>> m_options;
    std::vector<detail::CommandOptionBase*> m_positionals;
    std::unordered_map<std::string, detail::CommandOptionBase*> m_longIndex;
    std::unordered_map<char, detail::CommandOptionBase*> m_shortIndex;
    detail::CommandFlag* m_helpFlag = nullptr;
    detail::CommandFlag* m_versionFlag = nullptr;
    std::string m_versionText;
    std::vector<RegisteredArgument> m_arguments;
    std::unordered_set<std::string> m_argumentNames;
    std::vector<std::unique_ptr<CommandGroup>> m_groups;
    ConfigLookup m_configLookup;
    std::vector<SubcommandEntry> m_subcommands;
};

} // namespace bbcore
