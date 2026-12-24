#pragma once

// FileIo.hpp — UTF-8 path aware file helpers shared by the config backends.
// Windows opens through the wide-character CRT so non-ASCII paths work; POSIX
// uses the UTF-8 path directly. Used by TomlConfig, IniConfig and ConfigFile;
// the optional JsonConfig/YamlConfig backends still open paths through
// std::ifstream/std::ofstream and therefore do not support non-ASCII paths on
// Windows.

#include <cstdio>
#include <limits>
#include <string>

namespace bbcore {
namespace config {
namespace detail {

#if defined(_WIN32)

namespace win32 {

extern "C" __declspec(dllimport) int __stdcall MultiByteToWideChar(
    unsigned int codePage, unsigned long flags, const char* multiByteStr, int multiByteLen,
    wchar_t* wideCharStr, int wideCharLen);

}  // namespace win32

inline bool utf8ToWide(const std::string& text, std::wstring& out) {
    if (text.empty()) {
        out.clear();
        return true;
    }
    if (text.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        return false;
    }
    const int needed = win32::MultiByteToWideChar(65001 /* CP_UTF8 */, 0, text.c_str(),
                                                  static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return false;
    }
    out.resize(static_cast<std::size_t>(needed));
    const int written = win32::MultiByteToWideChar(65001, 0, text.c_str(),
                                                   static_cast<int>(text.size()), &out[0], needed);
    if (written != needed) {
        out.clear();
        return false;
    }
    return true;
}

#endif

// Opens `path` (UTF-8) for binary reading; returns nullptr on failure.
inline std::FILE* openReadFile(const std::string& path) {
#if defined(_WIN32)
    std::wstring wide;
    if (!utf8ToWide(path, wide)) {
        return nullptr;
    }
    std::FILE* file = nullptr;
    if (::_wfopen_s(&file, wide.c_str(), L"rb") != 0) {
        return nullptr;
    }
    return file;
#else
    return std::fopen(path.c_str(), "rb");
#endif
}

// Outcome of writeFileText: the caller maps CannotOpen to its own "file not
// found" status and WriteFailed to a write error.
enum class WriteFileStatus { Ok, CannotOpen, WriteFailed };

// Truncates and writes `text` to `path` (UTF-8).
inline WriteFileStatus writeFileText(const std::string& path, const std::string& text) {
#if defined(_WIN32)
    std::wstring wide;
    if (!utf8ToWide(path, wide)) {
        return WriteFileStatus::CannotOpen;
    }
    std::FILE* file = nullptr;
    if (::_wfopen_s(&file, wide.c_str(), L"wb") != 0 || file == nullptr) {
        return WriteFileStatus::CannotOpen;
    }
#else
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return WriteFileStatus::CannotOpen;
    }
#endif
    bool ok = true;
    if (!text.empty()) {
        ok = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    }
    if (std::fclose(file) != 0) {
        ok = false;
    }
    return ok ? WriteFileStatus::Ok : WriteFileStatus::WriteFailed;
}

}  // namespace detail
}  // namespace config
}  // namespace bbcore
