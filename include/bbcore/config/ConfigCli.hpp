#pragma once

// ConfigCli.hpp — binds a parsed ConfigParser to CommandParser fallbacks so
// options declaring `.configKey("...")` resolve from the config file.
//
// ConfigCli is a set of free functions in bbcore::config, not a class.
// Lifetime: the lookup returned by makeConfigLookup holds a reference to the
// ConfigParser passed in, so that parser (or the ConfigFile owning it) must
// outlive the bound CommandParser's parseArgs calls. Passing a temporary
// ConfigParser is rejected at compile time by the deleted rvalue overloads,
// because the lookup would otherwise hold a dangling reference.
//
// Error propagation: CommandParser::ConfigLookup returns true when a value was
// found, or false. Returning false with an empty `error` means "key not
// present" and lets the CLI keep its fallback chain (env/default). Returning
// false with a non-empty `error` is a config lookup failure and makes
// CommandParser return Err(error) directly. Missing keys map to the former;
// any other ConfigStatus failure (e.g. a table or malformed value) maps to the
// latter.

#include "bbcore/cli/CommandParser.hpp"
#include "bbcore/config/detail/ConfigParser.hpp"
#include "bbcore/stdx/Result.hpp"

#include <string>

namespace bbcore {
namespace config {

// Creates a CommandParser::ConfigLookup that serves config values by key.
// Scalar values are returned as text; arrays are returned joined by commas so
// vector-typed CLI options can bind TOML/INI arrays through `configKey`.
//
// The returned lookup references `parser`; keep `parser` alive for as long as
// the bound CommandParser may parse arguments. A missing key returns false with
// `error` untouched (the CLI falls back to its default); any other lookup error
// returns false and fills `error` with a message that CommandParser surfaces.
inline CommandParser::ConfigLookup makeConfigLookup(const ConfigParser& parser) {
    return [&parser](const std::string& key, std::string& value, std::string& error) -> bool {
        const Result<std::string, ConfigStatus> text = parser.getText(key);
        if (text.isOk()) {
            value = text.value();
            return true;
        }
        const ConfigStatus& status = text.error();
        if (status.code == ConfigStatus::Code::KeyNotFound) {
            return false;
        }
        error = "config key '" + key + "': " + status.message;
        return false;
    };
}

// Reject temporaries: the lookup captures `parser` by reference, so binding a
// temporary ConfigParser would leave a dangling reference once the full
// expression ends.
inline CommandParser::ConfigLookup makeConfigLookup(const ConfigParser&&) = delete;

// Installs the config lookup on `cli` so options declaring `.configKey("...")`
// fall back to `config`. Precedence is CLI > environment variable > config >
// declared default. `config` must outlive `cli`'s parseArgs calls; the deleted
// rvalue overload rejects temporaries at compile time.
inline void bindConfig(CommandParser& cli, const ConfigParser& config) {
    cli.setConfigLookup(makeConfigLookup(config));
}

inline void bindConfig(CommandParser&, const ConfigParser&&) = delete;

} // namespace config
} // namespace bbcore
