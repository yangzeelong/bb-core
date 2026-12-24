#pragma once

#include "bbcore/fs/FileSystem.hpp"
#include "bbcore/fs/Path.hpp"
#include "bbcore/stdx/Result.hpp"
#include "bbcore/stdx/Unit.hpp"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>

#if !defined(_WIN32)
#include <sys/types.h>
#endif

namespace bbcore {
namespace fs {

enum class FileMode {
    // Read-only; fails if the file does not exist.
    Read,
    // Write-only; creates the file or truncates it to zero length.
    Write,
    // Write-only; creates the file if missing and appends every write to the end.
    Append,
    // Read and write; requires the file to already exist and does not truncate it.
    ReadWrite
};

enum class SeekOrigin { Begin, Current, End };

namespace detail {

#ifdef _WIN32

inline Result<std::FILE*, std::string> openFileWithMode(const Path& path, FileMode mode) {
    const Result<std::wstring, std::string> wide = toWide(path.string());
    if (wide.isErr()) {
        return Result<std::FILE*, std::string>::Err(makeError("File::open", path, wide.error()));
    }
    const wchar_t* modeText = L"rb";
    switch (mode) {
    case FileMode::Read:
        modeText = L"rb";
        break;
    case FileMode::Write:
        modeText = L"wb";
        break;
    case FileMode::Append:
        modeText = L"ab";
        break;
    case FileMode::ReadWrite:
        modeText = L"r+b";
        break;
    }
    std::FILE* file = nullptr;
    errno = 0;
    const int openResult = ::_wfopen_s(&file, wide.value().c_str(), modeText);
    if (openResult != 0 || file == nullptr) {
        const int errorNumber = errno != 0 ? errno : openResult;
        return Result<std::FILE*, std::string>::Err(
            makeError("File::open", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

inline int fileSeekRaw(std::FILE* file, std::int64_t offset, int origin) {
    return static_cast<int>(::_fseeki64(file, offset, origin));
}

inline std::int64_t fileTellRaw(std::FILE* file) {
    return static_cast<std::int64_t>(::_ftelli64(file));
}

#else

inline Result<std::FILE*, std::string> openFileWithMode(const Path& path, FileMode mode) {
    const char* modeText = "rb";
    switch (mode) {
    case FileMode::Read:
        modeText = "rb";
        break;
    case FileMode::Write:
        modeText = "wb";
        break;
    case FileMode::Append:
        modeText = "ab";
        break;
    case FileMode::ReadWrite:
        modeText = "r+b";
        break;
    }
    const std::string native = path.string();
    errno = 0;
    std::FILE* file = std::fopen(native.c_str(), modeText);
    if (file == nullptr) {
        const int errorNumber = errno;
        return Result<std::FILE*, std::string>::Err(
            makeError("File::open", path, platformErrorText(errorNumber)));
    }
    return Result<std::FILE*, std::string>::Ok(file);
}

inline int fileSeekRaw(std::FILE* file, std::int64_t offset, int origin) {
    return static_cast<int>(::fseeko(file, static_cast<off_t>(offset), origin));
}

inline std::int64_t fileTellRaw(std::FILE* file) {
    return static_cast<std::int64_t>(::ftello(file));
}

#endif

} // namespace detail

// RAII handle around a binary file stream.
//
// The handle is move-only: moving transfers ownership and leaves the source
// closed. The destructor closes an open file and ignores close errors; call
// `close()` explicitly to observe them. All operations on a closed handle
// return an error, except `close()` itself, which is idempotent.
class File {
public:
    File() noexcept : m_file(nullptr), m_open(false), m_path() {}

    ~File() noexcept { release(); }

    File(const File&) = delete;
    File& operator=(const File&) = delete;

    File(File&& other) noexcept
        : m_file(other.m_file), m_open(other.m_open), m_path(std::move(other.m_path)) {
        other.m_file = nullptr;
        other.m_open = false;
        other.m_path = Path();
    }

    File& operator=(File&& other) noexcept {
        if (this != &other) {
            release();
            m_file = other.m_file;
            m_open = other.m_open;
            m_path = std::move(other.m_path);
            other.m_file = nullptr;
            other.m_open = false;
            other.m_path = Path();
        }
        return *this;
    }

    // Opens `path` in the requested mode. See `FileMode` for the exact
    // creation/truncation semantics.
    static Result<File, std::string> open(const Path& path, FileMode mode) {
        const Result<std::FILE*, std::string> opened = detail::openFileWithMode(path, mode);
        if (opened.isErr()) {
            return Result<File, std::string>::Err(opened.error());
        }
        std::FILE* raw = opened.value();
        bool owned = false;
        try {
            File file(raw, path);
            owned = true;
            return Result<File, std::string>::Ok(std::move(file));
        } catch (...) {
            if (!owned) {
                std::fclose(raw);
            }
            throw;
        }
    }

    bool isOpen() const noexcept { return m_open; }

    const Path& path() const noexcept { return m_path; }

    // Closes the file. Closing an already closed handle succeeds.
    Result<Unit, std::string> close() {
        if (!m_open || m_file == nullptr) {
            return Result<Unit, std::string>::Ok(Unit{});
        }
        std::FILE* file = m_file;
        m_file = nullptr;
        m_open = false;
        errno = 0;
        if (std::fclose(file) != 0) {
            const int errorNumber = errno;
            return Result<Unit, std::string>::Err(
                detail::makeError("File::close", m_path, detail::platformErrorText(errorNumber)));
        }
        return Result<Unit, std::string>::Ok(Unit{});
    }

    // Reads up to `size` bytes into `buffer`. Returns the number of bytes
    // actually read; reaching end of file yields Ok(0).
    Result<std::size_t, std::string> read(void* buffer, std::size_t size) {
        if (!isOpen()) {
            return Result<std::size_t, std::string>::Err(notOpenError("File::read"));
        }
        if (size == 0) {
            return Result<std::size_t, std::string>::Ok(0u);
        }
        if (buffer == nullptr) {
            return Result<std::size_t, std::string>::Err(
                detail::makeError("File::read", m_path, "null buffer"));
        }
        errno = 0;
        const std::size_t count = std::fread(buffer, 1, size, m_file);
        if (count < size && std::ferror(m_file) != 0) {
            const int errorNumber = errno;
            return Result<std::size_t, std::string>::Err(
                detail::makeError("File::read", m_path, detail::platformErrorText(errorNumber)));
        }
        return Result<std::size_t, std::string>::Ok(count);
    }

    // Writes all `size` bytes or returns an error.
    Result<Unit, std::string> write(const void* data, std::size_t size) {
        if (!isOpen()) {
            return Result<Unit, std::string>::Err(notOpenError("File::write"));
        }
        if (size == 0) {
            return Result<Unit, std::string>::Ok(Unit{});
        }
        if (data == nullptr) {
            return Result<Unit, std::string>::Err(
                detail::makeError("File::write", m_path, "null data"));
        }
        const char* bytes = static_cast<const char*>(data);
        std::size_t total = 0;
        while (total < size) {
            errno = 0;
            const std::size_t count = std::fwrite(bytes + total, 1, size - total, m_file);
            if (count == 0) {
                const int errorNumber = errno;
                return Result<Unit, std::string>::Err(detail::makeError(
                    "File::write", m_path, detail::platformErrorText(errorNumber)));
            }
            total += count;
        }
        return Result<Unit, std::string>::Ok(Unit{});
    }

    Result<Unit, std::string> writeAll(const std::string& text) {
        return write(text.data(), text.size());
    }

    Result<Unit, std::string> writeAll(const void* data, std::size_t size) {
        return write(data, size);
    }

    // Reads from the current position to the end of the file and returns all
    // remaining bytes. An empty remaining range yields Ok("").
    Result<std::string, std::string> readAll() {
        if (!isOpen()) {
            return Result<std::string, std::string>::Err(notOpenError("File::readAll"));
        }
        std::string result;
        char buffer[8192];
        for (;;) {
            errno = 0;
            const std::size_t count = std::fread(buffer, 1, sizeof(buffer), m_file);
            if (count > 0) {
                result.append(buffer, count);
            }
            if (count < sizeof(buffer)) {
                if (std::ferror(m_file) != 0) {
                    const int errorNumber = errno;
                    return Result<std::string, std::string>::Err(detail::makeError(
                        "File::readAll", m_path, detail::platformErrorText(errorNumber)));
                }
                break;
            }
        }
        return Result<std::string, std::string>::Ok(std::move(result));
    }

    Result<Unit, std::string> flush() {
        if (!isOpen()) {
            return Result<Unit, std::string>::Err(notOpenError("File::flush"));
        }
        errno = 0;
        if (std::fflush(m_file) != 0) {
            const int errorNumber = errno;
            return Result<Unit, std::string>::Err(
                detail::makeError("File::flush", m_path, detail::platformErrorText(errorNumber)));
        }
        return Result<Unit, std::string>::Ok(Unit{});
    }

    // Repositions the read/write cursor and returns the new absolute offset.
    // The resulting position must be non-negative; seeking before the start of
    // the file or past the 64-bit offset range is an error. On failure the
    // cursor is restored on a best-effort basis; if even that fails the cursor
    // position is unspecified.
    Result<std::uint64_t, std::string> seek(std::int64_t offset, SeekOrigin origin) {
        if (!isOpen()) {
            return Result<std::uint64_t, std::string>::Err(notOpenError("File::seek"));
        }
        std::int64_t base = 0;
        if (origin == SeekOrigin::Current) {
            errno = 0;
            const std::int64_t current = detail::fileTellRaw(m_file);
            if (current < 0) {
                const int errorNumber = errno;
                return Result<std::uint64_t, std::string>::Err(detail::makeError(
                    "File::seek", m_path, detail::platformErrorText(errorNumber)));
            }
            base = current;
        } else if (origin == SeekOrigin::End) {
            errno = 0;
            const std::int64_t saved = detail::fileTellRaw(m_file);
            if (saved < 0) {
                const int errorNumber = errno;
                return Result<std::uint64_t, std::string>::Err(detail::makeError(
                    "File::seek", m_path, detail::platformErrorText(errorNumber)));
            }
            errno = 0;
            if (detail::fileSeekRaw(m_file, 0, SEEK_END) != 0) {
                const int errorNumber = errno;
                detail::fileSeekRaw(m_file, saved, SEEK_SET);
                return Result<std::uint64_t, std::string>::Err(detail::makeError(
                    "File::seek", m_path, detail::platformErrorText(errorNumber)));
            }
            errno = 0;
            const std::int64_t end = detail::fileTellRaw(m_file);
            if (end < 0) {
                const int errorNumber = errno;
                detail::fileSeekRaw(m_file, saved, SEEK_SET);
                return Result<std::uint64_t, std::string>::Err(detail::makeError(
                    "File::seek", m_path, detail::platformErrorText(errorNumber)));
            }
            errno = 0;
            if (detail::fileSeekRaw(m_file, saved, SEEK_SET) != 0) {
                const int errorNumber = errno;
                return Result<std::uint64_t, std::string>::Err(detail::makeError(
                    "File::seek", m_path, detail::platformErrorText(errorNumber)));
            }
            base = end;
        }
        std::int64_t target = 0;
        if (offset < 0) {
            // Convert without negating INT64_MIN, whose negation overflows.
            const std::uint64_t magnitude =
                static_cast<std::uint64_t>(-(offset + 1)) + static_cast<std::uint64_t>(1);
            if (static_cast<std::uint64_t>(base) < magnitude) {
                return Result<std::uint64_t, std::string>::Err(
                    detail::makeError("File::seek", m_path, "seek before start of file"));
            }
            target = static_cast<std::int64_t>(static_cast<std::uint64_t>(base) - magnitude);
        } else {
            const std::uint64_t sum =
                static_cast<std::uint64_t>(base) + static_cast<std::uint64_t>(offset);
            if (sum > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) {
                return Result<std::uint64_t, std::string>::Err(
                    detail::makeError("File::seek", m_path, "seek position overflow"));
            }
            target = static_cast<std::int64_t>(sum);
        }
        errno = 0;
        if (detail::fileSeekRaw(m_file, target, SEEK_SET) != 0) {
            const int errorNumber = errno;
            return Result<std::uint64_t, std::string>::Err(
                detail::makeError("File::seek", m_path, detail::platformErrorText(errorNumber)));
        }
        return Result<std::uint64_t, std::string>::Ok(static_cast<std::uint64_t>(target));
    }

    // Returns the current file size without changing the cursor position.
    // On failure the cursor is restored on a best-effort basis; if even that
    // fails the cursor position is unspecified.
    Result<std::uint64_t, std::string> size() {
        if (!isOpen()) {
            return Result<std::uint64_t, std::string>::Err(notOpenError("File::size"));
        }
        errno = 0;
        const std::int64_t saved = detail::fileTellRaw(m_file);
        if (saved < 0) {
            const int errorNumber = errno;
            return Result<std::uint64_t, std::string>::Err(
                detail::makeError("File::size", m_path, detail::platformErrorText(errorNumber)));
        }
        errno = 0;
        if (detail::fileSeekRaw(m_file, 0, SEEK_END) != 0) {
            const int errorNumber = errno;
            detail::fileSeekRaw(m_file, saved, SEEK_SET);
            return Result<std::uint64_t, std::string>::Err(
                detail::makeError("File::size", m_path, detail::platformErrorText(errorNumber)));
        }
        errno = 0;
        const std::int64_t end = detail::fileTellRaw(m_file);
        if (end < 0) {
            const int errorNumber = errno;
            detail::fileSeekRaw(m_file, saved, SEEK_SET);
            return Result<std::uint64_t, std::string>::Err(
                detail::makeError("File::size", m_path, detail::platformErrorText(errorNumber)));
        }
        errno = 0;
        if (detail::fileSeekRaw(m_file, saved, SEEK_SET) != 0) {
            const int errorNumber = errno;
            return Result<std::uint64_t, std::string>::Err(
                detail::makeError("File::size", m_path, detail::platformErrorText(errorNumber)));
        }
        return Result<std::uint64_t, std::string>::Ok(static_cast<std::uint64_t>(end));
    }

private:
    File(std::FILE* file, const Path& path) : m_file(file), m_open(file != nullptr), m_path(path) {}

    void release() noexcept {
        if (m_file != nullptr) {
            std::fclose(m_file);
            m_file = nullptr;
        }
        m_open = false;
    }

    std::string notOpenError(const char* operation) const {
        return detail::makeError(operation, m_path, "file is not open");
    }

    std::FILE* m_file;
    bool m_open;
    Path m_path;
};

} // namespace fs
} // namespace bbcore
