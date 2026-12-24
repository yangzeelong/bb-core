#pragma once

// ConfigFile.hpp — a config file loaded through ConfigParserFactory that can
// detect on-disk changes and hot-reload atomically.

#include "bbcore/config/ConfigParserFactory.hpp"
#include "bbcore/config/detail/FileIo.hpp"
#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/Unit.hpp"

#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace bbcore {
namespace config {

namespace detail {

inline Result<std::string, std::string> readConfigFileText(const std::string& path) {
#if !defined(_WIN32)
    // A directory can be opened for reading on POSIX; reject it explicitly so a
    // directory path never parses as an empty document.
    struct stat info;
    if (::stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) {
        return Result<std::string, std::string>::Err("config path is a directory: " + path);
    }
#endif
    std::FILE* file = detail::openReadFile(path);
    if (file == nullptr) {
        return Result<std::string, std::string>::Err("config file could not be opened: " + path);
    }
    std::string text;
    char buffer[8192];
    std::string error;
    for (;;) {
        const std::size_t count = std::fread(buffer, 1, sizeof(buffer), file);
        if (count > 0) {
            text.append(buffer, count);
        }
        if (count < sizeof(buffer)) {
            if (std::ferror(file) != 0) {
                error = "config file could not be read: " + path;
            }
            break;
        }
    }
    if (std::fclose(file) != 0 && error.empty()) {
        error = "config file could not be read: " + path;
    }
    if (!error.empty()) {
        return Result<std::string, std::string>::Err(std::move(error));
    }
    return Result<std::string, std::string>::Ok(std::move(text));
}

inline const char* movedFromMessage() { return "ConfigFile has been moved from"; }

} // namespace detail

// Owns a ConfigParser created from a file. `reloadIfChanged()` re-reads the
// file and, when its contents differ from the loaded snapshot, parses the new
// text and swaps it into the existing parser; on a parse error the previous
// configuration stays active. Change detection compares file contents, so it
// works regardless of filesystem timestamp granularity.
//
// Thread-safety: reloading mutates the parser in place, so a ConfigFile must be
// reloaded and read from one thread at a time (poll from a single owner thread).
class ConfigFile {
public:
    static Result<ConfigFile, std::string> open(const std::string& path, ConfigType type) {
        return open(path, std::string(toString(type)));
    }

    static Result<ConfigFile, std::string> open(const std::string& path,
                                                const std::string& typeName) {
        const Result<std::string, std::string> text = detail::readConfigFileText(path);
        if (text.isErr()) {
            return Result<ConfigFile, std::string>::Err(text.error());
        }
        Result<std::unique_ptr<ConfigParser>, std::string> built = build(typeName, text.value());
        if (built.isErr()) {
            return Result<ConfigFile, std::string>::Err(built.error());
        }
        ConfigFile file(path, typeName, std::move(built.value()), text.value());
        return Result<ConfigFile, std::string>::Ok(std::move(file));
    }

    ConfigFile(ConfigFile&&) = default;
    ConfigFile& operator=(ConfigFile&&) = default;
    ConfigFile(const ConfigFile&) = delete;
    ConfigFile& operator=(const ConfigFile&) = delete;

    const std::string& path() const noexcept { return m_path; }
    const std::string& typeName() const noexcept { return m_typeName; }

    // False after the object has been moved from.
    bool valid() const noexcept { return m_parser != nullptr; }

    ConfigParser& parser() {
        if (m_parser == nullptr) {
            throw std::logic_error(detail::movedFromMessage());
        }
        return *m_parser;
    }

    const ConfigParser& parser() const {
        if (m_parser == nullptr) {
            throw std::logic_error(detail::movedFromMessage());
        }
        return *m_parser;
    }

    // Force a re-read and re-parse regardless of whether the file changed.
    Result<Unit, std::string> reload() {
        if (m_parser == nullptr) {
            return Result<Unit, std::string>::Err(detail::movedFromMessage());
        }
        const Result<std::string, std::string> text = detail::readConfigFileText(m_path);
        if (text.isErr()) {
            return Result<Unit, std::string>::Err(text.error());
        }
        Result<std::unique_ptr<ConfigParser>, std::string> built = build(m_typeName, text.value());
        if (built.isErr()) {
            return Result<Unit, std::string>::Err(built.error());
        }
        // Swap the backend in place so the ConfigParser object returned by
        // parser() stays valid across reloads (e.g. a ConfigLookup captured by
        // the CLI). Values or references previously obtained from that parser
        // are not preserved.
        *m_parser = std::move(*built.value());
        m_snapshot = text.value();
        return Result<Unit, std::string>::Ok(Unit{});
    }

    // Re-reads the file and reloads only when the current text differs from the
    // snapshot taken when the file was loaded or last reloaded. Returns
    // Ok(true) when a reload happened, Ok(false) when the file is unchanged,
    // and Err when the file cannot be read or the new contents fail to parse
    // (the previous parser remains active).
    Result<bool, std::string> reloadIfChanged() {
        if (m_parser == nullptr) {
            return Result<bool, std::string>::Err(detail::movedFromMessage());
        }
        const Result<std::string, std::string> text = detail::readConfigFileText(m_path);
        if (text.isErr()) {
            return Result<bool, std::string>::Err(text.error());
        }
        if (text.value() == m_snapshot) {
            return Result<bool, std::string>::Ok(false);
        }
        Result<std::unique_ptr<ConfigParser>, std::string> built = build(m_typeName, text.value());
        if (built.isErr()) {
            return Result<bool, std::string>::Err(built.error());
        }
        // Swap the backend in place so the ConfigParser object returned by
        // parser() stays valid across reloads (e.g. a ConfigLookup captured by
        // the CLI). Values or references previously obtained from that parser
        // are not preserved.
        *m_parser = std::move(*built.value());
        m_snapshot = text.value();
        return Result<bool, std::string>::Ok(true);
    }

private:
    ConfigFile(std::string path, std::string typeName, std::unique_ptr<ConfigParser> parser,
               std::string snapshot)
        : m_path(std::move(path)),
          m_typeName(std::move(typeName)),
          m_parser(std::move(parser)),
          m_snapshot(std::move(snapshot)) {}

    static Result<std::unique_ptr<ConfigParser>, std::string> build(const std::string& typeName,
                                                                      const std::string& text) {
        try {
            ConfigParser created = ConfigParserFactory::create(typeName);
            std::unique_ptr<ConfigParser> parser(new ConfigParser(std::move(created)));
            const Result<void, ConfigStatus> parsed = parser->parseString(text);
            if (parsed.isErr()) {
                return Result<std::unique_ptr<ConfigParser>, std::string>::Err(
                    parsed.error().message);
            }
            return Result<std::unique_ptr<ConfigParser>, std::string>::Ok(std::move(parser));
        } catch (const std::invalid_argument& error) {
            return Result<std::unique_ptr<ConfigParser>, std::string>::Err(error.what());
        }
    }

    std::string m_path;
    std::string m_typeName;
    std::unique_ptr<ConfigParser> m_parser;
    std::string m_snapshot;
};

} // namespace config
} // namespace bbcore
