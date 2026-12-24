#pragma once

#include "bbcore/fs/FileSystem.hpp"
#include "bbcore/fs/Path.hpp"
#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/StringView.hpp"
#include "bbcore/stdx/Unit.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace bbcore {
namespace fs {

namespace detail {

inline unsigned long tempProcessId() {
#ifdef _WIN32
    return static_cast<unsigned long>(::_getpid());
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

// Process-wide monotonically increasing sequence shared by all translation
// units, so names generated in rapid succession (or across threads) never
// collide.
inline std::uint64_t nextTempSequence() {
    static std::atomic<std::uint64_t> counter(0);
    return counter.fetch_add(1u, std::memory_order_relaxed);
}

inline std::string makeTempName(const std::string& prefix, const std::string& suffix) {
    return prefix + "_" + std::to_string(tempProcessId()) + "_" +
           std::to_string(nextTempSequence()) + suffix;
}

// Labels (prefix/suffix) are embedded into a single file name, so only plain
// name characters are allowed. Empty labels are permitted; "." / ".." and
// anything containing separators, spaces or drive/colon characters are not.
inline bool isValidTempLabel(const std::string& label) {
    if (label == "." || label == "..") {
        return false;
    }
    for (char ch : label) {
        const bool allowed = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                             (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' ||
                             ch == '-';
        if (!allowed) {
            return false;
        }
    }
    return true;
}

} // namespace detail

// RAII owner of a uniquely named temporary directory.
//
// The directory is created under `tempDirectoryPath()`. Moving transfers
// ownership and leaves the source invalid; destroying a valid instance
// recursively removes the directory, ignoring errors. Use `remove()` to remove
// it explicitly and observe errors.
class TempDir {
public:
    TempDir() noexcept : m_path(), m_valid(false) {}

    ~TempDir() noexcept { cleanup(); }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    TempDir(TempDir&& other) noexcept : m_path(std::move(other.m_path)), m_valid(other.m_valid) {
        other.m_valid = false;
        other.m_path = Path();
    }

    TempDir& operator=(TempDir&& other) noexcept {
        if (this != &other) {
            cleanup();
            m_path = std::move(other.m_path);
            m_valid = other.m_valid;
            other.m_valid = false;
            other.m_path = Path();
        }
        return *this;
    }

    static Result<TempDir, std::string> create(const std::string& prefix = "bbcore") {
        if (!detail::isValidTempLabel(prefix)) {
            return Result<TempDir, std::string>::Err(
                detail::makeError("TempDir::create", Path(prefix), "invalid prefix"));
        }
        const int maxAttempts = 1024;
        const Result<Path, std::string> temp = tempDirectoryPath();
        if (temp.isErr()) {
            return Result<TempDir, std::string>::Err(temp.error());
        }
        for (int attempt = 0; attempt < maxAttempts; ++attempt) {
            const Path candidate =
                temp.value() / Path(detail::makeTempName(prefix, std::string()));
            // Probe the entry itself (no symlink following) so a dangling link
            // occupying the name also forces a retry.
            const Result<detail::FileStatus, std::string> present =
                detail::queryStatus(candidate, false);
            if (present.isErr()) {
                return Result<TempDir, std::string>::Err(present.error());
            }
            if (present.value().exists) {
                continue;
            }
            const Result<Unit, std::string> created = detail::createSingleDirectory(candidate);
            if (created.isErr()) {
                const Result<detail::FileStatus, std::string> presentNow =
                    detail::queryStatus(candidate, false);
                if (presentNow.isOk() && presentNow.value().exists) {
                    continue;
                }
                return Result<TempDir, std::string>::Err(created.error());
            }
            TempDir dir;
            dir.m_path = candidate;
            dir.m_valid = true;
            return Result<TempDir, std::string>::Ok(std::move(dir));
        }
        return Result<TempDir, std::string>::Err(detail::makeError(
            "TempDir::create", temp.value(), "unable to create a unique directory"));
    }

    const Path& path() const noexcept { return m_path; }

    bool valid() const noexcept { return m_valid; }

    // Recursively removes the directory. Removing an already invalid instance
    // succeeds; on success the instance becomes invalid.
    Result<Unit, std::string> remove() {
        if (!m_valid) {
            return Result<Unit, std::string>::Ok(Unit{});
        }
        const Result<Unit, std::string> removed = removeAll(m_path);
        if (removed.isErr()) {
            const Result<bool, std::string> still = exists(m_path);
            if (still.isOk() && !still.value()) {
                m_valid = false;
                return Result<Unit, std::string>::Ok(Unit{});
            }
            return removed;
        }
        m_valid = false;
        return Result<Unit, std::string>::Ok(Unit{});
    }

private:
    void cleanup() noexcept {
        if (m_valid) {
            removeAll(m_path);
            m_valid = false;
        }
    }

    Path m_path;
    bool m_valid;
};

// RAII owner of a uniquely named, empty temporary file.
//
// The file is created under `tempDirectoryPath()` as `<prefix>_<pid>_<seq><suffix>`.
// Moving transfers ownership and leaves the source invalid; destroying a valid
// instance deletes the file, ignoring errors. Use `remove()` to delete it
// explicitly and observe errors.
class TempFile {
public:
    TempFile() noexcept : m_path(), m_valid(false) {}

    ~TempFile() noexcept { cleanup(); }

    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    TempFile(TempFile&& other) noexcept : m_path(std::move(other.m_path)), m_valid(other.m_valid) {
        other.m_valid = false;
        other.m_path = Path();
    }

    TempFile& operator=(TempFile&& other) noexcept {
        if (this != &other) {
            cleanup();
            m_path = std::move(other.m_path);
            m_valid = other.m_valid;
            other.m_valid = false;
            other.m_path = Path();
        }
        return *this;
    }

    static Result<TempFile, std::string> create(const std::string& prefix = "bbcore",
                                                const std::string& suffix = "") {
        if (!detail::isValidTempLabel(prefix)) {
            return Result<TempFile, std::string>::Err(
                detail::makeError("TempFile::create", Path(prefix), "invalid prefix"));
        }
        if (!detail::isValidTempLabel(suffix)) {
            return Result<TempFile, std::string>::Err(
                detail::makeError("TempFile::create", Path(suffix), "invalid suffix"));
        }
        const int maxAttempts = 1024;
        const Result<Path, std::string> temp = tempDirectoryPath();
        if (temp.isErr()) {
            return Result<TempFile, std::string>::Err(temp.error());
        }
        for (int attempt = 0; attempt < maxAttempts; ++attempt) {
            const Path candidate = temp.value() / Path(detail::makeTempName(prefix, suffix));
            // Exclusive create (O_EXCL / _O_EXCL) claims the name atomically and
            // never follows a pre-existing symlink at the candidate path.
            const Result<bool, std::string> created =
                detail::createNewFileExclusive(candidate);
            if (created.isErr()) {
                return Result<TempFile, std::string>::Err(created.error());
            }
            if (!created.value()) {
                continue;
            }
            TempFile file;
            file.m_path = candidate;
            file.m_valid = true;
            return Result<TempFile, std::string>::Ok(std::move(file));
        }
        return Result<TempFile, std::string>::Err(detail::makeError(
            "TempFile::create", temp.value(), "unable to create a unique file"));
    }

    const Path& path() const noexcept { return m_path; }

    bool valid() const noexcept { return m_valid; }

    // Deletes the file. Deleting an already invalid instance succeeds; on
    // success the instance becomes invalid.
    Result<Unit, std::string> remove() {
        if (!m_valid) {
            return Result<Unit, std::string>::Ok(Unit{});
        }
        const Result<Unit, std::string> removed = ::bbcore::fs::remove(m_path);
        if (removed.isErr()) {
            const Result<bool, std::string> still = exists(m_path);
            if (still.isOk() && !still.value()) {
                m_valid = false;
                return Result<Unit, std::string>::Ok(Unit{});
            }
            return removed;
        }
        m_valid = false;
        return Result<Unit, std::string>::Ok(Unit{});
    }

private:
    void cleanup() noexcept {
        if (m_valid) {
            ::bbcore::fs::remove(m_path);
            m_valid = false;
        }
    }

    Path m_path;
    bool m_valid;
};

} // namespace fs
} // namespace bbcore
