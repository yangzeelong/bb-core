#pragma once

#include "bbcore/collections/Bytes.hpp"
#include "bbcore/fs/Path.hpp"
#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"
#include "bbcore/stdx/Unit.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <share.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <wchar.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace bbcore {
namespace fs {

namespace detail {

struct FileStatus {
    bool exists;
    bool isFile;
    bool isDirectory;
    bool isSymlink;
    std::uint64_t size;
    // Last modification time in seconds since the Unix epoch (0 when missing).
    std::int64_t modifiedTime;

    FileStatus()
        : exists(false),
          isFile(false),
          isDirectory(false),
          isSymlink(false),
          size(0),
          modifiedTime(0) {}
};

inline std::string makeError(const char* operation, const Path& path,
                             const std::string& reason) {
    return std::string("fs::") + operation + ": " + path.string() + ": " + reason;
}

#if defined(_WIN32)

// Minimal Win32 declarations with primitive/pointer signatures only. We
// deliberately do not include <windows.h> in a public header, so no Win32
// macros (min/max, DELETE, ERROR, CreateDirectory, ...) leak into consumers.
namespace win32 {
struct FILETIME {
    unsigned long dwLowDateTime;
    unsigned long dwHighDateTime;
};

// Layout mirrors the Win32 WIN32_FIND_DATAW (MAX_PATH is 260, the alternate
// name buffer is 14 wide characters).
struct WIN32_FIND_DATAW {
    unsigned long dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    unsigned long nFileSizeHigh;
    unsigned long nFileSizeLow;
    unsigned long dwReserved0;
    unsigned long dwReserved1;
    wchar_t cFileName[260];
    wchar_t cAlternateFileName[14];
};

extern "C" __declspec(dllimport) int __stdcall MultiByteToWideChar(
    unsigned int codePage, unsigned long flags, const char* multiByteStr,
    int multiByteLen, wchar_t* wideCharStr, int wideCharLen);
extern "C" __declspec(dllimport) int __stdcall WideCharToMultiByte(
    unsigned int codePage, unsigned long flags, const wchar_t* wideCharStr,
    int wideCharLen, char* multiByteStr, int multiByteLen,
    const char* defaultChar, int* usedDefaultChar);
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableW(
    const wchar_t* name, wchar_t* buffer, unsigned long size);
extern "C" __declspec(dllimport) unsigned long __stdcall GetFileAttributesW(
    const wchar_t* fileName);
extern "C" __declspec(dllimport) void* __stdcall FindFirstFileW(
    const wchar_t* fileName, WIN32_FIND_DATAW* findFileData);
extern "C" __declspec(dllimport) int __stdcall FindClose(void* findFile);
extern "C" __declspec(dllimport) unsigned long __stdcall GetLastError();
extern "C" __declspec(dllimport) int __stdcall MoveFileExW(
    const wchar_t* existingFileName, const wchar_t* newFileName,
    unsigned long flags);
} // namespace win32

// INVALID_HANDLE_VALUE is (HANDLE)-1; only ever compared against, never
// dereferenced.
inline void* invalidFindHandle() {
    return reinterpret_cast<void*>(static_cast<std::intptr_t>(-1));
}

// Reparse tags that denote an actual link. Every other reparse point
// (OneDrive placeholders, dedup, AppExecLink, ...) is an ordinary entry.
inline bool isLinkReparseTag(unsigned long tag) {
    const unsigned long kSymlinkTag = 0xA000000Cul;    // IO_REPARSE_TAG_SYMLINK
    const unsigned long kMountPointTag = 0xA0000003ul; // IO_REPARSE_TAG_MOUNT_POINT
    return tag == kSymlinkTag || tag == kMountPointTag;
}

inline std::string platformErrorText(int errorNumber) {
    if (errorNumber != 0) {
        char buffer[256];
        buffer[0] = '\0';
        ::strerror_s(buffer, sizeof(buffer), errorNumber);
        return std::string(buffer);
    }
    return "Win32 error " + std::to_string(static_cast<unsigned long>(win32::GetLastError()));
}

inline Result<std::wstring, std::string> toWide(const std::string& text) {
    if (text.empty()) {
        return Result<std::wstring, std::string>::Ok(std::wstring());
    }
    if (text.size() > static_cast<std::size_t>(INT_MAX)) {
        return Result<std::wstring, std::string>::Err("path is too long");
    }
    const int length = static_cast<int>(text.size());
    const int needed = win32::MultiByteToWideChar(65001u, 0x8ul, text.data(), length, nullptr, 0);
    if (needed <= 0) {
        return Result<std::wstring, std::string>::Err("invalid UTF-8 path");
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    const int written =
        win32::MultiByteToWideChar(65001u, 0x8ul, text.data(), length, &wide[0], needed);
    if (written <= 0) {
        return Result<std::wstring, std::string>::Err("UTF-8 to UTF-16 conversion failed");
    }
    return Result<std::wstring, std::string>::Ok(std::move(wide));
}

inline Result<std::string, std::string> fromWide(const std::wstring& text) {
    if (text.empty()) {
        return Result<std::string, std::string>::Ok(std::string());
    }
    if (text.size() > static_cast<std::size_t>(INT_MAX)) {
        return Result<std::string, std::string>::Err("path is too long");
    }
    const int length = static_cast<int>(text.size());
    const int needed = win32::WideCharToMultiByte(65001u, 0ul, text.data(), length, nullptr, 0,
                                                  nullptr, nullptr);
    if (needed <= 0) {
        return Result<std::string, std::string>::Err("UTF-16 to UTF-8 conversion failed");
    }
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    const int written = win32::WideCharToMultiByte(65001u, 0ul, text.data(), length, &utf8[0],
                                                   needed, nullptr, nullptr);
    if (written <= 0) {
        return Result<std::string, std::string>::Err("UTF-16 to UTF-8 conversion failed");
    }
    return Result<std::string, std::string>::Ok(std::move(utf8));
}

inline std::wstring getEnvironmentWide(const wchar_t* name) {
    const unsigned long needed = win32::GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0) {
        return std::wstring();
    }
    std::vector<wchar_t> buffer(static_cast<std::size_t>(needed), L'\0');
    const unsigned long written =
        win32::GetEnvironmentVariableW(name, buffer.data(), needed);
    if (written == 0) {
        return std::wstring();
    }
    return std::wstring(buffer.data(), static_cast<std::size_t>(written));
}

inline Result<FileStatus, std::string> queryStatus(const Path& path, bool followSymlinks) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<FileStatus, std::string>::Err(makeError("stat", path, wide.error()));
    }
    const wchar_t* widePath = wide.value().c_str();
    // Probe the entry itself first: 0xFFFFFFFF is INVALID_FILE_ATTRIBUTES,
    // 0x400 is FILE_ATTRIBUTE_REPARSE_POINT and 0x10 is
    // FILE_ATTRIBUTE_DIRECTORY. _wstat64 follows reparse points, so these
    // attributes are what let us tell a symlink/junction from its target (and
    // recognize a dangling link at all).
    //
    // FindFirstFileW is used instead of GetFileAttributesW because only the
    // find data carries the reparse tag (dwReserved0). A reparse point is a
    // link only when that tag is a symlink or a mount point; OneDrive
    // placeholders, dedup files and friends are plain entries.
    unsigned long attributes = 0xFFFFFFFFul;
    bool isSymlinkEntry = false;
    {
        win32::WIN32_FIND_DATAW findData;
        std::memset(&findData, 0, sizeof(findData));
        void* findHandle = win32::FindFirstFileW(widePath, &findData);
        if (findHandle != invalidFindHandle()) {
            attributes = findData.dwFileAttributes;
            isSymlinkEntry =
                (attributes & 0x400ul) != 0ul && isLinkReparseTag(findData.dwReserved0);
            win32::FindClose(findHandle);
        } else {
            // FindFirstFileW can fail where GetFileAttributesW still succeeds
            // (root paths, some virtualized paths). Fall back to attributes
            // only and treat the entry as a plain file/directory.
            attributes = win32::GetFileAttributesW(widePath);
        }
    }
    const bool hasAttributes = attributes != 0xFFFFFFFFul;
    const bool attributeDirectory = hasAttributes && (attributes & 0x10ul) != 0ul;

    struct _stat64 info;
    errno = 0;
    if (::_wstat64(widePath, &info) != 0) {
        const int errorNumber = errno;
        if (errorNumber == ENOENT || errorNumber == ENOTDIR) {
            if (!followSymlinks && isSymlinkEntry) {
                // lstat semantics for a dangling symlink/junction.
                FileStatus linkStatus;
                linkStatus.exists = true;
                linkStatus.isFile = false;
                linkStatus.isDirectory = attributeDirectory;
                linkStatus.isSymlink = true;
                linkStatus.size = 0;
                linkStatus.modifiedTime = 0;
                return Result<FileStatus, std::string>::Ok(linkStatus);
            }
            // stat semantics on a dangling link (or a missing path): empty
            // status, matching POSIX stat.
            return Result<FileStatus, std::string>::Ok(FileStatus());
        }
        return Result<FileStatus, std::string>::Err(
            makeError("stat", path, platformErrorText(errorNumber)));
    }
    FileStatus status;
    status.exists = true;
    const unsigned int mode = static_cast<unsigned int>(info.st_mode);
    status.isFile = (mode & static_cast<unsigned int>(_S_IFREG)) != 0;
    status.isDirectory = (mode & static_cast<unsigned int>(_S_IFDIR)) != 0;
    status.size = info.st_size > 0 ? static_cast<std::uint64_t>(info.st_size) : 0u;
    status.modifiedTime = static_cast<std::int64_t>(info.st_mtime);
    if (isSymlinkEntry) {
        status.isSymlink = true;
        if (!followSymlinks) {
            // Describe the reparse point entry itself, not its target.
            status.exists = true;
            status.isSymlink = true;
            status.isDirectory = attributeDirectory;
            status.isFile = false;
            status.size = 0;
            status.modifiedTime = 0;
        }
    }
    return Result<FileStatus, std::string>::Ok(status);
}

inline Result<bool, std::string> createNewFileExclusive(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<bool, std::string>::Err(makeError("createFile", path, wide.error()));
    }
    int fd = -1;
    errno = 0;
    const int rc = ::_wsopen_s(&fd, wide.value().c_str(),
                               _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _SH_DENYRW,
                               _S_IREAD | _S_IWRITE);
    if (rc == 0 && fd >= 0) {
        ::_close(fd);
        return Result<bool, std::string>::Ok(true);
    }
    if (rc == EEXIST) {
        return Result<bool, std::string>::Ok(false);
    }
    const int errorNumber = rc != 0 ? rc : errno;
    return Result<bool, std::string>::Err(makeError(
        "createFile", path, platformErrorText(errorNumber)));
}

inline bool sameFileIdentity(const Path&, const Path&) {
    // POSIX inode identity checks are not meaningful with the CRT stat layout.
    return false;
}

inline Result<Unit, std::string> replaceFileEntry(const Path& from, const Path& to,
                                                  const char* operation) {
    const Result<std::wstring, std::string> wideFrom = toWide(from.string());
    if (wideFrom.isErr()) {
        return Result<Unit, std::string>::Err(makeError(operation, from, wideFrom.error()));
    }
    const Result<std::wstring, std::string> wideTo = toWide(to.string());
    if (wideTo.isErr()) {
        return Result<Unit, std::string>::Err(makeError(operation, to, wideTo.error()));
    }
    // MOVEFILE_REPLACE_EXISTING (0x1) | MOVEFILE_WRITE_THROUGH (0x8).
    if (win32::MoveFileExW(wideFrom.value().c_str(), wideTo.value().c_str(),
                           0x1ul | 0x8ul) != 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    // Capture GetLastError before any other call can clobber it. The code is a
    // Win32 error, not a CRT errno, so it must not go through
    // platformErrorText (which would look it up in the strerror table).
    const unsigned long lastError = win32::GetLastError();
    return Result<Unit, std::string>::Err(
        makeError(operation, to, "Win32 error " + std::to_string(lastError)));
}

inline Result<Unit, std::string> createSingleDirectory(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<Unit, std::string>::Err(
            makeError("createDirectory", path, wide.error()));
    }
    errno = 0;
    if (::_wmkdir(wide.value().c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("createDirectory", path, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> removeFileEntry(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<Unit, std::string>::Err(makeError("remove", path, wide.error()));
    }
    errno = 0;
    if (::_wremove(wide.value().c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("remove", path, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> removeDirectoryEntry(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<Unit, std::string>::Err(makeError("rmdir", path, wide.error()));
    }
    errno = 0;
    if (::_wrmdir(wide.value().c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("rmdir", path, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> renameEntry(const Path& from, const Path& to) {
    const Result<std::wstring, std::string> wideFrom = toWide(from.string());
    if (wideFrom.isErr()) {
        return Result<Unit, std::string>::Err(makeError("rename", from, wideFrom.error()));
    }
    const Result<std::wstring, std::string> wideTo = toWide(to.string());
    if (wideTo.isErr()) {
        return Result<Unit, std::string>::Err(makeError("rename", to, wideTo.error()));
    }
    errno = 0;
    if (::_wrename(wideFrom.value().c_str(), wideTo.value().c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("rename", from, platformErrorText(errorNumber)));
}

inline Result<std::vector<std::string>, std::string> readDirectoryNames(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<std::vector<std::string>, std::string>::Err(
            makeError("listDirectory", path, wide.error()));
    }
    std::wstring pattern = wide.value();
    if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') {
        pattern.push_back(L'\\');
    }
    pattern.push_back(L'*');
    struct _wfinddata64_t entry;
    errno = 0;
    const intptr_t handle = ::_wfindfirst64(pattern.c_str(), &entry);
    if (handle == static_cast<intptr_t>(-1)) {
        const int errorNumber = errno;
        return Result<std::vector<std::string>, std::string>::Err(
            makeError("listDirectory", path, platformErrorText(errorNumber)));
    }
    std::vector<std::string> names;
    std::string error;
    for (;;) {
        const wchar_t* entryName = entry.name;
        const bool isDot = entryName[0] == L'.' && entryName[1] == L'\0';
        const bool isDotDot =
            entryName[0] == L'.' && entryName[1] == L'.' && entryName[2] == L'\0';
        if (!isDot && !isDotDot) {
            const Result<std::string, std::string> utf8 = fromWide(std::wstring(entryName));
            if (utf8.isErr()) {
                error = makeError("listDirectory", path, utf8.error());
                break;
            }
            names.push_back(utf8.value());
        }
        errno = 0;
        if (::_wfindnext64(handle, &entry) != 0) {
            const int errorNumber = errno;
            if (errorNumber != ENOENT) {
                error = makeError("listDirectory", path, platformErrorText(errorNumber));
            }
            break;
        }
    }
    ::_findclose(handle);
    if (!error.empty()) {
        return Result<std::vector<std::string>, std::string>::Err(std::move(error));
    }
    return Result<std::vector<std::string>, std::string>::Ok(std::move(names));
}

inline Result<Path, std::string> currentDirectoryPath() {
    std::vector<wchar_t> buffer(4096);
    for (;;) {
        errno = 0;
        if (::_wgetcwd(buffer.data(), static_cast<int>(buffer.size())) != nullptr) {
            const Result<std::string, std::string> utf8 = fromWide(std::wstring(buffer.data()));
            if (utf8.isErr()) {
                return Result<Path, std::string>::Err(
                    makeError("currentPath", Path("."), utf8.error()));
            }
            return Result<Path, std::string>::Ok(Path(utf8.value()));
        }
        const int errorNumber = errno;
        if (errorNumber != ERANGE || buffer.size() >= 32768u) {
            return Result<Path, std::string>::Err(
                makeError("currentPath", Path("."), platformErrorText(errorNumber)));
        }
        buffer.resize(buffer.size() * 2);
    }
}

inline Result<Path, std::string> tempDirectoryPathImpl() {
    const wchar_t* names[] = {L"TEMP", L"TMP"};
    for (const wchar_t* name : names) {
        const std::wstring wide = getEnvironmentWide(name);
        if (wide.empty()) {
            continue;
        }
        const Result<std::string, std::string> utf8 = fromWide(wide);
        if (utf8.isErr()) {
            continue;
        }
        const Path candidate(utf8.value());
        const Result<FileStatus, std::string> status = queryStatus(candidate, true);
        if (status.isOk() && status.value().exists && status.value().isDirectory) {
            return Result<Path, std::string>::Ok(candidate);
        }
    }
    return Result<Path, std::string>::Err(
        "fs::tempDirectoryPath: TEMP/TMP is not set or not a directory");
}

inline Result<std::FILE*, std::string> openReadFile(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<std::FILE*, std::string>::Err(makeError("read", path, wide.error()));
    }
    std::FILE* file = nullptr;
    errno = 0;
    const int openResult = ::_wfopen_s(&file, wide.value().c_str(), L"rb");
    if (openResult != 0 || file == nullptr) {
        const int errorNumber = errno != 0 ? errno : openResult;
        return Result<std::FILE*, std::string>::Err(
            makeError("read", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

inline Result<std::FILE*, std::string> openWriteFile(const Path& path) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<std::FILE*, std::string>::Err(makeError("write", path, wide.error()));
    }
    std::FILE* file = nullptr;
    errno = 0;
    const int openResult = ::_wfopen_s(&file, wide.value().c_str(), L"wb");
    if (openResult != 0 || file == nullptr) {
        const int errorNumber = errno != 0 ? errno : openResult;
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

// Opens `path` for writing, creating it exclusively (O_EXCL). Returns
// Ok(nullptr) when the path already exists so callers can retry with another
// name; never follows a pre-existing symlink. `mode` and `exactMode` are
// ignored on Windows.
inline Result<std::FILE*, std::string> openWriteFileExclusive(const Path& path,
                                                              std::uint32_t mode,
                                                              bool exactMode) {
    (void)mode;
    (void)exactMode;
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<std::FILE*, std::string>::Err(makeError("write", path, wide.error()));
    }
    int fd = -1;
    errno = 0;
    const int rc = ::_wsopen_s(&fd, wide.value().c_str(),
                               _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _SH_DENYRW,
                               _S_IREAD | _S_IWRITE);
    if (rc == EEXIST) {
        return Result<std::FILE*, std::string>::Ok(nullptr);
    }
    if (rc != 0 || fd < 0) {
        const int errorNumber = rc != 0 ? rc : errno;
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    std::FILE* file = ::_fdopen(fd, "wb");
    if (file == nullptr) {
        const int errorNumber = errno;
        ::_close(fd);
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

// Windows has no POSIX permission bits; the mode is unused.
inline std::uint32_t sourceFileMode(const Path&) { return 0666u; }

#else // POSIX

inline std::string platformErrorText(int errorNumber) {
    if (errorNumber != 0) {
        return std::string(std::strerror(errorNumber));
    }
    return "unknown error";
}

inline Result<FileStatus, std::string> queryStatus(const Path& path, bool followSymlinks) {
    const std::string native = path.string();
    struct stat info;
    errno = 0;
    const int rc = followSymlinks ? ::stat(native.c_str(), &info) : ::lstat(native.c_str(), &info);
    if (rc != 0) {
        const int errorNumber = errno;
        if (errorNumber == ENOENT || errorNumber == ENOTDIR) {
            return Result<FileStatus, std::string>::Ok(FileStatus());
        }
        return Result<FileStatus, std::string>::Err(
            makeError("stat", path, platformErrorText(errorNumber)));
    }
    FileStatus status;
    status.exists = true;
    status.isFile = S_ISREG(info.st_mode);
    status.isDirectory = S_ISDIR(info.st_mode);
    status.isSymlink = S_ISLNK(info.st_mode);
    status.size = info.st_size > 0 ? static_cast<std::uint64_t>(info.st_size) : 0u;
    status.modifiedTime = static_cast<std::int64_t>(info.st_mtime);
    return Result<FileStatus, std::string>::Ok(status);
}

inline Result<bool, std::string> createNewFileExclusive(const Path& path) {
    const std::string native = path.string();
    errno = 0;
    const int fd = ::open(native.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) {
        ::close(fd);
        return Result<bool, std::string>::Ok(true);
    }
    const int errorNumber = errno;
    if (errorNumber == EEXIST) {
        return Result<bool, std::string>::Ok(false);
    }
    return Result<bool, std::string>::Err(
        makeError("createFile", path, platformErrorText(errorNumber)));
}

inline bool sameFileIdentity(const Path& first, const Path& second) {
    struct stat firstInfo;
    struct stat secondInfo;
    if (::stat(first.string().c_str(), &firstInfo) != 0) {
        return false;
    }
    if (::stat(second.string().c_str(), &secondInfo) != 0) {
        return false;
    }
    return firstInfo.st_dev == secondInfo.st_dev && firstInfo.st_ino == secondInfo.st_ino;
}

inline Result<Unit, std::string> replaceFileEntry(const Path& from, const Path& to,
                                                  const char* operation) {
    const std::string nativeFrom = from.string();
    const std::string nativeTo = to.string();
    errno = 0;
    if (::rename(nativeFrom.c_str(), nativeTo.c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError(operation, to, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> createSingleDirectory(const Path& path) {
    const std::string native = path.string();
    errno = 0;
    if (::mkdir(native.c_str(), 0777) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("createDirectory", path, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> removeFileEntry(const Path& path) {
    const std::string native = path.string();
    errno = 0;
    if (::unlink(native.c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("remove", path, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> removeDirectoryEntry(const Path& path) {
    const std::string native = path.string();
    errno = 0;
    if (::rmdir(native.c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("rmdir", path, platformErrorText(errorNumber)));
}

inline Result<Unit, std::string> renameEntry(const Path& from, const Path& to) {
    const std::string nativeFrom = from.string();
    const std::string nativeTo = to.string();
    errno = 0;
    if (::rename(nativeFrom.c_str(), nativeTo.c_str()) == 0) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const int errorNumber = errno;
    return Result<Unit, std::string>::Err(
        makeError("rename", from, platformErrorText(errorNumber)));
}

inline Result<std::vector<std::string>, std::string> readDirectoryNames(const Path& path) {
    const std::string native = path.string();
    DIR* directory = ::opendir(native.c_str());
    if (directory == nullptr) {
        const int errorNumber = errno;
        return Result<std::vector<std::string>, std::string>::Err(
            makeError("listDirectory", path, platformErrorText(errorNumber)));
    }
    std::vector<std::string> names;
    std::string error;
    for (;;) {
        errno = 0;
        struct dirent* entry = ::readdir(directory);
        if (entry == nullptr) {
            const int errorNumber = errno;
            if (errorNumber != 0) {
                error = makeError("listDirectory", path, platformErrorText(errorNumber));
            }
            break;
        }
        const char* name = entry->d_name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) {
            continue;
        }
        names.emplace_back(name);
    }
    ::closedir(directory);
    if (!error.empty()) {
        return Result<std::vector<std::string>, std::string>::Err(std::move(error));
    }
    return Result<std::vector<std::string>, std::string>::Ok(std::move(names));
}

inline Result<Path, std::string> currentDirectoryPath() {
    std::vector<char> buffer(4096);
    for (;;) {
        errno = 0;
        if (::getcwd(buffer.data(), buffer.size()) != nullptr) {
            return Result<Path, std::string>::Ok(Path(std::string(buffer.data())));
        }
        const int errorNumber = errno;
        if (errorNumber != ERANGE || buffer.size() >= (1u << 20)) {
            return Result<Path, std::string>::Err(
                makeError("currentPath", Path("."), platformErrorText(errorNumber)));
        }
        buffer.resize(buffer.size() * 2);
    }
}

inline Result<Path, std::string> tempDirectoryPathImpl() {
    const char* configured = std::getenv("TMPDIR");
    if (configured != nullptr && configured[0] != '\0') {
        const Path candidate(configured);
        const Result<FileStatus, std::string> status = queryStatus(candidate, true);
        if (status.isOk() && status.value().exists && status.value().isDirectory) {
            return Result<Path, std::string>::Ok(candidate);
        }
    }
    const Path fallback("/tmp");
    const Result<FileStatus, std::string> status = queryStatus(fallback, true);
    if (status.isOk() && status.value().exists && status.value().isDirectory) {
        return Result<Path, std::string>::Ok(fallback);
    }
    return Result<Path, std::string>::Err(
        "fs::tempDirectoryPath: TMPDIR is not set and /tmp is not a directory");
}

inline Result<std::FILE*, std::string> openReadFile(const Path& path) {
    const std::string native = path.string();
    errno = 0;
    std::FILE* file = std::fopen(native.c_str(), "rb");
    if (file == nullptr) {
        const int errorNumber = errno;
        return Result<std::FILE*, std::string>::Err(
            makeError("read", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

inline Result<std::FILE*, std::string> openWriteFile(const Path& path) {
    const std::string native = path.string();
    errno = 0;
    std::FILE* file = std::fopen(native.c_str(), "wb");
    if (file == nullptr) {
        const int errorNumber = errno;
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

// Opens `path` for writing, creating it exclusively (O_EXCL). Returns
// Ok(nullptr) when the path already exists so callers can retry with another
// name; never follows a pre-existing symlink. With `exactMode` the mode is
// applied with fchmod (bypassing the umask) so a copied file keeps its source
// permissions; without it the umask applies as for a plain open.
inline Result<std::FILE*, std::string> openWriteFileExclusive(const Path& path,
                                                              std::uint32_t mode,
                                                              bool exactMode) {
    const std::string native = path.string();
    errno = 0;
    // exactMode opens with 0600 and widens afterwards, so the file is never
    // briefly more permissive than requested; otherwise the requested mode is
    // passed to open() and the umask applies, like a plain fopen("wb").
    const mode_t openMode =
        exactMode ? static_cast<mode_t>(0600) : static_cast<mode_t>(mode & 07777u);
    const int fd = ::open(native.c_str(), O_WRONLY | O_CREAT | O_EXCL, openMode);
    if (fd < 0) {
        const int errorNumber = errno;
        if (errorNumber == EEXIST) {
            return Result<std::FILE*, std::string>::Ok(nullptr);
        }
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    if (exactMode && ::fchmod(fd, static_cast<mode_t>(mode & 07777u)) != 0) {
        const int errorNumber = errno;
        ::close(fd);
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    std::FILE* file = ::fdopen(fd, "wb");
    if (file == nullptr) {
        const int errorNumber = errno;
        ::close(fd);
        return Result<std::FILE*, std::string>::Err(
            makeError("write", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

// Permission bits to give a copy of `path`: the source mode when it can be
// read, otherwise the conventional 0666 (still subject to fchmod above).
inline std::uint32_t sourceFileMode(const Path& path) {
    struct stat info;
    if (::stat(path.string().c_str(), &info) == 0) {
        // Drop setuid/setgid/sticky bits like cp does: a copy must not inherit
        // privilege bits from the source.
        return static_cast<std::uint32_t>(info.st_mode) & 0777u;
    }
    return 0666u;
}

#endif

inline unsigned long currentProcessIdNumber() {
#if defined(_WIN32)
    return static_cast<unsigned long>(::_getpid());
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

inline std::uint64_t nextCopySequence() {
    static std::atomic<std::uint64_t> counter(0);
    return counter.fetch_add(1u, std::memory_order_relaxed);
}

} // namespace detail

inline Result<bool, std::string> exists(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<bool, std::string>::Err(status.error());
    }
    return Result<bool, std::string>::Ok(status.value().exists);
}

inline Result<bool, std::string> isFile(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<bool, std::string>::Err(status.error());
    }
    return Result<bool, std::string>::Ok(status.value().exists && status.value().isFile);
}

inline Result<bool, std::string> isDirectory(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<bool, std::string>::Err(status.error());
    }
    return Result<bool, std::string>::Ok(status.value().exists && status.value().isDirectory);
}

inline Result<std::uint64_t, std::string> fileSize(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<std::uint64_t, std::string>::Err(status.error());
    }
    if (!status.value().exists) {
        return Result<std::uint64_t, std::string>::Err(
            detail::makeError("fileSize", path, "no such file or directory"));
    }
    if (status.value().isDirectory) {
        return Result<std::uint64_t, std::string>::Err(
            detail::makeError("fileSize", path, "is a directory"));
    }
    return Result<std::uint64_t, std::string>::Ok(status.value().size);
}

// Snapshot of the filesystem entry at `path`, as returned by `metadata`.
// A missing path is reported as Ok with `exists == false` rather than an error.
// Type, size and modifiedTime follow symlinks; `isSymlink` describes the entry
// itself (so a symlink to a file has `isSymlink == true, isFile == true`).
// A dangling symlink is reported with `exists == false, isSymlink == true`
// (matching stat + lstat semantics).
// `modifiedTime` is in seconds since the Unix epoch (0 when missing).
struct FileMetadata {
    bool exists;
    bool isFile;
    bool isDirectory;
    bool isSymlink;
    std::uint64_t size;
    std::int64_t modifiedTime;

    FileMetadata()
        : exists(false),
          isFile(false),
          isDirectory(false),
          isSymlink(false),
          size(0),
          modifiedTime(0) {}
};

inline Result<FileMetadata, std::string> metadata(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<FileMetadata, std::string>::Err(status.error());
    }
    FileMetadata result;
    result.exists = status.value().exists;
    result.isFile = status.value().isFile;
    result.isDirectory = status.value().isDirectory;
    result.size = status.value().size;
    result.modifiedTime = status.value().modifiedTime;
    const Result<detail::FileStatus, std::string> entry = detail::queryStatus(path, false);
    if (entry.isOk()) {
        result.isSymlink = entry.value().isSymlink;
    }
    return Result<FileMetadata, std::string>::Ok(result);
}

inline Result<Unit, std::string> createDirectory(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<Unit, std::string>::Err(status.error());
    }
    if (status.value().exists) {
        if (status.value().isDirectory) {
            return Result<Unit, std::string>::Ok(Unit{});
        }
        return Result<Unit, std::string>::Err(
            detail::makeError("createDirectory", path, "path exists and is not a directory"));
    }
    const Result<Unit, std::string> created = detail::createSingleDirectory(path);
    if (created.isErr()) {
        const Result<detail::FileStatus, std::string> again = detail::queryStatus(path, true);
        if (again.isOk() && again.value().exists && again.value().isDirectory) {
            return Result<Unit, std::string>::Ok(Unit{});
        }
        return created;
    }
    return Result<Unit, std::string>::Ok(Unit{});
}

inline Result<Unit, std::string> createDirectories(const Path& path) {
    std::vector<Path> chain;
    Path current = path;
    for (;;) {
        chain.push_back(current);
        const Path next = current.parent();
        if (next == current) {
            break;
        }
        current = next;
    }
    std::reverse(chain.begin(), chain.end());
    for (const Path& entry : chain) {
        const Result<Unit, std::string> result = createDirectory(entry);
        if (result.isErr()) {
            return result;
        }
    }
    return Result<Unit, std::string>::Ok(Unit{});
}

inline Result<Unit, std::string> remove(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, false);
    if (status.isErr()) {
        return Result<Unit, std::string>::Err(status.error());
    }
    if (!status.value().exists) {
        return Result<Unit, std::string>::Err(
            detail::makeError("remove", path, "no such file or directory"));
    }
    if (status.value().isSymlink) {
        if (status.value().isDirectory) {
            return detail::removeDirectoryEntry(path);
        }
        return detail::removeFileEntry(path);
    }
    if (status.value().isDirectory) {
        return detail::removeDirectoryEntry(path);
    }
    return detail::removeFileEntry(path);
}

inline Result<Unit, std::string> removeAll(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, false);
    if (status.isErr()) {
        return Result<Unit, std::string>::Err(status.error());
    }
    if (!status.value().exists) {
        return Result<Unit, std::string>::Ok(Unit{});
    }
    if (status.value().isSymlink) {
        if (status.value().isDirectory) {
            return detail::removeDirectoryEntry(path);
        }
        return detail::removeFileEntry(path);
    }
    if (!status.value().isDirectory) {
        return detail::removeFileEntry(path);
    }
    const Result<std::vector<std::string>, std::string> names = detail::readDirectoryNames(path);
    if (names.isErr()) {
        return Result<Unit, std::string>::Err(names.error());
    }
    for (const std::string& name : names.value()) {
        const Result<Unit, std::string> child = removeAll(path / Path(name));
        if (child.isErr()) {
            return child;
        }
    }
    return detail::removeDirectoryEntry(path);
}

inline Result<Unit, std::string> rename(const Path& from, const Path& to) {
    if (from.lexicallyNormal() == to.lexicallyNormal()) {
        const Result<detail::FileStatus, std::string> status = detail::queryStatus(from, true);
        if (status.isErr()) {
            return Result<Unit, std::string>::Err(status.error());
        }
        if (!status.value().exists) {
            return Result<Unit, std::string>::Err(
                detail::makeError("rename", from, "no such file or directory"));
        }
        return Result<Unit, std::string>::Ok(Unit{});
    }
    const Result<detail::FileStatus, std::string> source = detail::queryStatus(from, true);
    if (source.isErr()) {
        return Result<Unit, std::string>::Err(source.error());
    }
    if (!source.value().exists) {
        return Result<Unit, std::string>::Err(
            detail::makeError("rename", from, "no such file or directory"));
    }
    const Result<detail::FileStatus, std::string> destination = detail::queryStatus(to, true);
    if (destination.isErr()) {
        return Result<Unit, std::string>::Err(destination.error());
    }
    if (destination.value().exists) {
        return Result<Unit, std::string>::Err(
            detail::makeError("rename", to, "destination already exists"));
    }
    return detail::renameEntry(from, to);
}

namespace detail {

// Closes a std::FILE* on scope exit; release() hands ownership back so the
// caller can inspect the fclose result.
class FileHandleGuard {
public:
    explicit FileHandleGuard(std::FILE* file) noexcept : m_file(file) {}

    ~FileHandleGuard() {
        if (m_file != nullptr) {
            std::fclose(m_file);
        }
    }

    std::FILE* get() const noexcept { return m_file; }

    std::FILE* release() noexcept {
        std::FILE* file = m_file;
        m_file = nullptr;
        return file;
    }

private:
    FileHandleGuard(const FileHandleGuard&);
    FileHandleGuard& operator=(const FileHandleGuard&);

    std::FILE* m_file;
};

// Removes a temporary file on scope exit unless dismissed. Declare it before
// the handle guard that owns the file so the handle is closed first.
class TempFileGuard {
public:
    TempFileGuard() noexcept : m_active(false) {}

    explicit TempFileGuard(Path path) : m_path(std::move(path)), m_active(true) {}

    ~TempFileGuard() {
        if (m_active) {
            try {
                removeFileEntry(m_path);
            } catch (...) {
                // A destructor must not propagate; the leftover temporary is
                // the same outcome as a crash between write and rename.
            }
        }
    }

    void arm(Path path) {
        m_path = std::move(path);
        m_active = true;
    }

    void dismiss() noexcept { m_active = false; }

private:
    TempFileGuard(const TempFileGuard&);
    TempFileGuard& operator=(const TempFileGuard&);

    Path m_path;
    bool m_active;
};

// Writes `size` bytes from `data` into a unique temporary file in the
// destination directory and then replaces `path` with it atomically, so a
// reader either sees the previous content or the complete new content. Any
// failure removes the temporary again; a crash between the write and the
// rename can leave a `.bbcore_write_tmp_*` file behind (same trade-off as
// `copyFile`). `operation` only names the caller in error messages.
//
// The guarantee is visibility atomicity, not durability: the data is not
// fsync'ed, so a power loss right after the call may still lose it. When
// `path` is a symlink the link itself is replaced rather than written through
// (unlike `writeText`).
//
// Permissions: the temporary is created through `openWriteFileExclusive` with
// mode 0666 and the umask in effect, i.e. the same bits a plain `writeText`
// would give a newly created file. An existing destination's mode is not
// preserved, which matches what `writeText` gives a newly created file.
inline Result<Unit, std::string> writeFileAtomic(const Path& path, const void* data,
                                                 std::size_t size, const char* operation) {
    // The parent is checked before the temporary exists, so a missing (or non
    // directory) parent is reported against the destination path.
    const Path directory = path.parent();
    const Result<FileStatus, std::string> parent = queryStatus(directory, true);
    if (parent.isErr()) {
        return Result<Unit, std::string>::Err(parent.error());
    }
    if (!parent.value().exists) {
        return Result<Unit, std::string>::Err(
            makeError(operation, path, "no such file or directory"));
    }
    if (!parent.value().isDirectory) {
        return Result<Unit, std::string>::Err(
            makeError(operation, path, "parent is not a directory"));
    }
    Path tempPath;
    std::FILE* outputFile = nullptr;
    for (int attempt = 0; attempt < 100 && outputFile == nullptr; ++attempt) {
        tempPath = directory / Path(".bbcore_write_tmp_" +
                                    std::to_string(currentProcessIdNumber()) + "_" +
                                    std::to_string(nextCopySequence()));
        const Result<std::FILE*, std::string> created =
            openWriteFileExclusive(tempPath, 0666u, false);
        if (created.isErr()) {
            return Result<Unit, std::string>::Err(makeError(operation, path, created.error()));
        }
        outputFile = created.value();
    }
    if (outputFile == nullptr) {
        return Result<Unit, std::string>::Err(
            makeError(operation, path, "cannot create a unique temporary file"));
    }
    // Declared before outputGuard so the handle is closed before the temporary
    // is removed (Windows cannot delete a file that is still open).
    TempFileGuard tempGuard;
    FileHandleGuard outputGuard(outputFile);
    tempGuard.arm(tempPath);
    std::string error;
    if (size > 0) {
        errno = 0;
        const std::size_t written = std::fwrite(data, 1, size, outputGuard.get());
        if (written != size) {
            error = makeError(operation, path, platformErrorText(errno));
        }
    }
    errno = 0;
    if (std::fclose(outputGuard.release()) != 0 && error.empty()) {
        error = makeError(operation, path, platformErrorText(errno));
    }
    if (!error.empty()) {
        return Result<Unit, std::string>::Err(std::move(error));
    }
    const Result<Unit, std::string> replaced = replaceFileEntry(tempPath, path, operation);
    if (replaced.isErr()) {
        return Result<Unit, std::string>::Err(replaced.error());
    }
    tempGuard.dismiss();
    return Result<Unit, std::string>::Ok(Unit{});
}

} // namespace detail

inline Result<Unit, std::string> copyFile(const Path& from, const Path& to) {
    if (from.lexicallyNormal() == to.lexicallyNormal()) {
        return Result<Unit, std::string>::Err(
            detail::makeError("copyFile", from, "source and destination are the same path"));
    }
    const Result<detail::FileStatus, std::string> source = detail::queryStatus(from, true);
    if (source.isErr()) {
        return Result<Unit, std::string>::Err(source.error());
    }
    if (!source.value().exists) {
        return Result<Unit, std::string>::Err(
            detail::makeError("copyFile", from, "no such file or directory"));
    }
    if (!source.value().isFile) {
        return Result<Unit, std::string>::Err(
            detail::makeError("copyFile", from, "not a regular file"));
    }
    const Result<detail::FileStatus, std::string> destination = detail::queryStatus(to, true);
    if (destination.isErr()) {
        return Result<Unit, std::string>::Err(destination.error());
    }
    if (destination.value().exists && destination.value().isDirectory) {
        return Result<Unit, std::string>::Err(
            detail::makeError("copyFile", to, "destination is a directory"));
    }
    if (destination.value().exists && detail::sameFileIdentity(from, to)) {
        return Result<Unit, std::string>::Err(
            detail::makeError("copyFile", from,
                              "source and destination refer to the same file"));
    }
    // Copy into a unique temporary in the destination directory, then replace
    // the destination atomically. A failed copy never truncates or removes an
    // existing destination. The temporary is created with O_EXCL so a
    // pre-existing symlink with a predictable name can never be followed.
    // Note: when `to` is itself a symlink, the link is replaced rather than
    // written through (unlike `cp` without -P semantics). A crash between the
    // temporary write and the rename can leave a `.bbcore_copy_tmp_*` file
    // behind in the destination directory.
    const Result<std::FILE*, std::string> input = detail::openReadFile(from);
    if (input.isErr()) {
        return Result<Unit, std::string>::Err(input.error());
    }
    detail::FileHandleGuard inputGuard(input.value());
    Path tempPath;
    std::FILE* outputFile = nullptr;
    const std::uint32_t mode = detail::sourceFileMode(from);
    for (int attempt = 0; attempt < 100 && outputFile == nullptr; ++attempt) {
        tempPath = to.parent() / Path(".bbcore_copy_tmp_" +
                                      std::to_string(detail::currentProcessIdNumber()) + "_" +
                                      std::to_string(detail::nextCopySequence()));
        const Result<std::FILE*, std::string> created =
            detail::openWriteFileExclusive(tempPath, mode, true);
        if (created.isErr()) {
            return Result<Unit, std::string>::Err(created.error());
        }
        outputFile = created.value();
    }
    if (outputFile == nullptr) {
        return Result<Unit, std::string>::Err(
            detail::makeError("copyFile", to, "cannot create a unique temporary file"));
    }
    // Declared before outputGuard so the handle is closed before the temporary
    // is removed (Windows cannot delete a file that is still open).
    detail::TempFileGuard tempGuard;
    detail::FileHandleGuard outputGuard(outputFile);
    tempGuard.arm(tempPath);
    std::vector<char> buffer(64u * 1024u);
    std::string error;
    for (;;) {
        errno = 0;
        const std::size_t count = std::fread(buffer.data(), 1, buffer.size(), inputGuard.get());
        if (count > 0) {
            errno = 0;
            const std::size_t written = std::fwrite(buffer.data(), 1, count, outputGuard.get());
            if (written != count) {
                error = detail::makeError("copyFile", to, detail::platformErrorText(errno));
                break;
            }
        }
        if (count < buffer.size()) {
            if (std::ferror(inputGuard.get()) != 0) {
                error = detail::makeError("copyFile", from, detail::platformErrorText(errno));
            }
            break;
        }
    }
    std::fclose(inputGuard.release());
    errno = 0;
    if (std::fclose(outputGuard.release()) != 0 && error.empty()) {
        error = detail::makeError("copyFile", to, detail::platformErrorText(errno));
    }
    if (!error.empty()) {
        return Result<Unit, std::string>::Err(std::move(error));
    }
    const Result<Unit, std::string> replaced = detail::replaceFileEntry(tempPath, to, "copyFile");
    if (replaced.isErr()) {
        return Result<Unit, std::string>::Err(replaced.error());
    }
    tempGuard.dismiss();
    return Result<Unit, std::string>::Ok(Unit{});
}

inline Result<Path, std::string> currentPath() {
    return detail::currentDirectoryPath();
}

inline Result<Path, std::string> tempDirectoryPath() {
    return detail::tempDirectoryPathImpl();
}

inline Result<std::vector<Path>, std::string> listDirectory(const Path& path) {
    const Result<detail::FileStatus, std::string> status = detail::queryStatus(path, true);
    if (status.isErr()) {
        return Result<std::vector<Path>, std::string>::Err(status.error());
    }
    if (!status.value().exists) {
        return Result<std::vector<Path>, std::string>::Err(
            detail::makeError("listDirectory", path, "no such file or directory"));
    }
    if (!status.value().isDirectory) {
        return Result<std::vector<Path>, std::string>::Err(
            detail::makeError("listDirectory", path, "not a directory"));
    }
    const Result<std::vector<std::string>, std::string> names = detail::readDirectoryNames(path);
    if (names.isErr()) {
        return Result<std::vector<Path>, std::string>::Err(names.error());
    }
    std::vector<Path> entries;
    entries.reserve(names.value().size());
    for (const std::string& name : names.value()) {
        entries.push_back(path / Path(name));
    }
    std::sort(entries.begin(), entries.end(),
              [](const Path& lhs, const Path& rhs) { return lhs.asPosix() < rhs.asPosix(); });
    return Result<std::vector<Path>, std::string>::Ok(std::move(entries));
}

inline Result<std::string, std::string> readText(const Path& path) {
    const Result<std::FILE*, std::string> file = detail::openReadFile(path);
    if (file.isErr()) {
        return Result<std::string, std::string>::Err(file.error());
    }
    std::string result;
    char buffer[8192];
    for (;;) {
        errno = 0;
        const std::size_t count = std::fread(buffer, 1, sizeof(buffer), file.value());
        if (count > 0) {
            result.append(buffer, count);
        }
        if (count < sizeof(buffer)) {
            if (std::ferror(file.value()) != 0) {
                const int errorNumber = errno;
                std::fclose(file.value());
                return Result<std::string, std::string>::Err(
                    detail::makeError("readText", path, detail::platformErrorText(errorNumber)));
            }
            break;
        }
    }
    std::fclose(file.value());
    return Result<std::string, std::string>::Ok(std::move(result));
}

inline Result<Unit, std::string> writeText(const Path& path, StringView text) {
    const Result<std::FILE*, std::string> file = detail::openWriteFile(path);
    if (file.isErr()) {
        return Result<Unit, std::string>::Err(file.error());
    }
    std::string error;
    if (!text.empty()) {
        errno = 0;
        const std::size_t written =
            std::fwrite(text.data(), 1, text.size(), file.value());
        if (written != text.size()) {
            error = detail::makeError("writeText", path, detail::platformErrorText(errno));
        }
    }
    errno = 0;
    if (std::fclose(file.value()) != 0 && error.empty()) {
        error = detail::makeError("writeText", path, detail::platformErrorText(errno));
    }
    if (!error.empty()) {
        return Result<Unit, std::string>::Err(std::move(error));
    }
    return Result<Unit, std::string>::Ok(Unit{});
}

inline Result<Bytes, std::string> readBytes(const Path& path) {
    const Result<std::FILE*, std::string> file = detail::openReadFile(path);
    if (file.isErr()) {
        return Result<Bytes, std::string>::Err(file.error());
    }
    BytesMut result;
    std::uint8_t buffer[8192];
    for (;;) {
        errno = 0;
        const std::size_t count = std::fread(buffer, 1, sizeof(buffer), file.value());
        if (count > 0) {
            result.append(buffer, count);
        }
        if (count < sizeof(buffer)) {
            if (std::ferror(file.value()) != 0) {
                const int errorNumber = errno;
                std::fclose(file.value());
                return Result<Bytes, std::string>::Err(
                    detail::makeError("readBytes", path, detail::platformErrorText(errorNumber)));
            }
            break;
        }
    }
    std::fclose(file.value());
    return Result<Bytes, std::string>::Ok(result.freeze());
}

inline Result<Unit, std::string> writeBytes(const Path& path, const Bytes& bytes) {
    const Result<std::FILE*, std::string> file = detail::openWriteFile(path);
    if (file.isErr()) {
        return Result<Unit, std::string>::Err(file.error());
    }
    std::string error;
    if (!bytes.empty()) {
        errno = 0;
        const std::size_t written =
            std::fwrite(bytes.data(), 1, bytes.size(), file.value());
        if (written != bytes.size()) {
            error = detail::makeError("writeBytes", path, detail::platformErrorText(errno));
        }
    }
    errno = 0;
    if (std::fclose(file.value()) != 0 && error.empty()) {
        error = detail::makeError("writeBytes", path, detail::platformErrorText(errno));
    }
    if (!error.empty()) {
        return Result<Unit, std::string>::Err(std::move(error));
    }
    return Result<Unit, std::string>::Ok(Unit{});
}

// Writes `text` to a unique temporary file in the destination directory and
// atomically replaces `path` with it, so concurrent readers never observe a
// partially written file. The destination directory must already exist.
// See `detail::writeFileAtomic` for the permission and crash-leftover notes.
inline Result<Unit, std::string> writeTextAtomic(const Path& path, StringView text) {
    return detail::writeFileAtomic(path, text.data(), text.size(), "writeTextAtomic");
}

// Binary counterpart of `writeTextAtomic`; embedded NUL bytes are preserved.
inline Result<Unit, std::string> writeBytesAtomic(const Path& path, const Bytes& bytes) {
    return detail::writeFileAtomic(path, bytes.data(), bytes.size(), "writeBytesAtomic");
}

// Path convenience wrappers (declared in Path.hpp).
inline Result<bool, std::string> Path::exists() const {
    return ::bbcore::fs::exists(*this);
}

inline Result<bool, std::string> Path::isFile() const {
    return ::bbcore::fs::isFile(*this);
}

inline Result<bool, std::string> Path::isDir() const {
    return ::bbcore::fs::isDirectory(*this);
}

inline Result<bool, std::string> Path::isDirectory() const {
    return ::bbcore::fs::isDirectory(*this);
}

inline Result<std::uint64_t, std::string> Path::fileSize() const {
    return ::bbcore::fs::fileSize(*this);
}

inline Result<std::string, std::string> Path::readText() const {
    return ::bbcore::fs::readText(*this);
}

inline Result<Unit, std::string> Path::writeText(StringView text) const {
    return ::bbcore::fs::writeText(*this, text);
}

inline Result<Bytes, std::string> Path::readBytes() const {
    return ::bbcore::fs::readBytes(*this);
}

inline Result<Unit, std::string> Path::writeBytes(const Bytes& bytes) const {
    return ::bbcore::fs::writeBytes(*this, bytes);
}

inline Result<Unit, std::string> Path::mkdir(bool parents) const {
    if (parents) {
        return ::bbcore::fs::createDirectories(*this);
    }
    return ::bbcore::fs::createDirectory(*this);
}

inline Result<Unit, std::string> Path::rmdir() const {
    return ::bbcore::fs::detail::removeDirectoryEntry(*this);
}

inline Result<Unit, std::string> Path::unlink() const {
    return ::bbcore::fs::detail::removeFileEntry(*this);
}

inline Result<std::vector<Path>, std::string> Path::iterDir() const {
    return ::bbcore::fs::listDirectory(*this);
}

} // namespace fs
} // namespace bbcore
