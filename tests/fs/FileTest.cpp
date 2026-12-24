#include "bbcore/fs/File.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using namespace bbcore;
using namespace bbcore::fs;

namespace {

long fileTestProcessId() {
#ifdef _WIN32
    return static_cast<long>(::_getpid());
#else
    return static_cast<long>(::getpid());
#endif
}

class FileTest : public ::testing::Test {
protected:
    void SetUp() override {
        const Result<Path, std::string> temp = tempDirectoryPath();
        ASSERT_TRUE(temp.isOk()) << temp.error();
        m_base = temp.value() / ("bbcore_file_test_" + std::to_string(fileTestProcessId()));
        const Result<Unit, std::string> removed = removeAll(m_base);
        ASSERT_TRUE(removed.isOk()) << removed.error();
        const Result<Unit, std::string> created = createDirectories(m_base);
        ASSERT_TRUE(created.isOk()) << created.error();
    }

    void TearDown() override {
        const Result<Unit, std::string> removed = removeAll(m_base);
        EXPECT_TRUE(removed.isOk()) << removed.error();
    }

    Path m_base;
};

} // namespace

TEST_F(FileTest, WriteReadRoundTrip) {
    const Path file = m_base / "roundtrip.bin";
    const char raw[] = {'a', 'b', '\0', 'c', '\xFF', '\n', '\0', 'z'};
    const std::string payload(raw, sizeof(raw));

    Result<File, std::string> out = File::open(file, FileMode::Write);
    ASSERT_TRUE(out.isOk()) << out.error();
    File writer = std::move(out.value());
    EXPECT_TRUE(writer.isOpen());
    EXPECT_EQ(writer.path(), file);
    ASSERT_TRUE(writer.write(payload.data(), payload.size()).isOk());
    ASSERT_TRUE(writer.flush().isOk());
    ASSERT_TRUE(writer.close().isOk());
    EXPECT_FALSE(writer.isOpen());

    Result<File, std::string> in = File::open(file, FileMode::Read);
    ASSERT_TRUE(in.isOk()) << in.error();
    File reader = std::move(in.value());
    const Result<std::uint64_t, std::string> size = reader.size();
    ASSERT_TRUE(size.isOk()) << size.error();
    EXPECT_EQ(size.value(), static_cast<std::uint64_t>(payload.size()));

    std::vector<char> buffer(payload.size() + 8, '\0');
    const Result<std::size_t, std::string> first = reader.read(buffer.data(), buffer.size());
    ASSERT_TRUE(first.isOk()) << first.error();
    EXPECT_EQ(first.value(), payload.size());
    EXPECT_EQ(std::string(buffer.data(), first.value()), payload);

    char extra[4];
    const Result<std::size_t, std::string> eof = reader.read(extra, sizeof(extra));
    ASSERT_TRUE(eof.isOk()) << eof.error();
    EXPECT_EQ(eof.value(), 0u);

    const Result<std::size_t, std::string> zero = reader.read(nullptr, 0);
    ASSERT_TRUE(zero.isOk()) << zero.error();
    EXPECT_EQ(zero.value(), 0u);
}

TEST_F(FileTest, WriteAllHelpers) {
    const Path file = m_base / "write_all.txt";
    Result<File, std::string> out = File::open(file, FileMode::Write);
    ASSERT_TRUE(out.isOk()) << out.error();
    File writer = std::move(out.value());
    EXPECT_TRUE(writer.write(nullptr, 0).isOk());
    EXPECT_TRUE(writer.write(nullptr, 4).isErr());
    EXPECT_TRUE(writer.writeAll(std::string()).isOk());
    ASSERT_TRUE(writer.writeAll(std::string("abc")).isOk());
    const char tail[] = {'d', 'e'};
    ASSERT_TRUE(writer.writeAll(tail, sizeof(tail)).isOk());
    ASSERT_TRUE(writer.close().isOk());
    EXPECT_EQ(readText(file).value(), "abcde");
}

TEST_F(FileTest, AppendAndWriteTruncation) {
    const Path file = m_base / "append.txt";
    Result<File, std::string> first = File::open(file, FileMode::Write);
    ASSERT_TRUE(first.isOk()) << first.error();
    ASSERT_TRUE(first.value().writeAll(std::string("hello")).isOk());
    ASSERT_TRUE(first.value().close().isOk());

    Result<File, std::string> second = File::open(file, FileMode::Append);
    ASSERT_TRUE(second.isOk()) << second.error();
    ASSERT_TRUE(second.value().writeAll(std::string(" world")).isOk());
    ASSERT_TRUE(second.value().close().isOk());
    EXPECT_EQ(readText(file).value(), "hello world");

    // Append creates a file that does not exist yet.
    const Path created = m_base / "append_new.txt";
    Result<File, std::string> third = File::open(created, FileMode::Append);
    ASSERT_TRUE(third.isOk()) << third.error();
    ASSERT_TRUE(third.value().writeAll(std::string("new")).isOk());
    ASSERT_TRUE(third.value().close().isOk());
    EXPECT_EQ(readText(created).value(), "new");

    // Write truncates an existing, longer file.
    ASSERT_TRUE(writeText(file, "a much longer content").isOk());
    Result<File, std::string> truncated = File::open(file, FileMode::Write);
    ASSERT_TRUE(truncated.isOk()) << truncated.error();
    ASSERT_TRUE(truncated.value().writeAll(std::string("ab")).isOk());
    ASSERT_TRUE(truncated.value().flush().isOk());
    EXPECT_EQ(fileSize(file).value(), 2u);
    ASSERT_TRUE(truncated.value().close().isOk());
    EXPECT_EQ(readText(file).value(), "ab");
}

TEST_F(FileTest, SeekBeginCurrentEnd) {
    const Path file = m_base / "seek.txt";
    ASSERT_TRUE(writeText(file, "0123456789").isOk());

    Result<File, std::string> opened = File::open(file, FileMode::ReadWrite);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File handle = std::move(opened.value());
    char buffer[16];

    Result<std::uint64_t, std::string> pos = handle.seek(3, SeekOrigin::Begin);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    EXPECT_EQ(pos.value(), 3u);

    const Result<std::size_t, std::string> read1 = handle.read(buffer, 2);
    ASSERT_TRUE(read1.isOk()) << read1.error();
    ASSERT_EQ(read1.value(), 2u);
    EXPECT_EQ(std::string(buffer, read1.value()), "34");

    pos = handle.seek(1, SeekOrigin::Current);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    EXPECT_EQ(pos.value(), 6u);
    const Result<std::size_t, std::string> read2 = handle.read(buffer, 1);
    ASSERT_TRUE(read2.isOk()) << read2.error();
    ASSERT_EQ(read2.value(), 1u);
    EXPECT_EQ(std::string(buffer, read2.value()), "6");

    pos = handle.seek(-3, SeekOrigin::End);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    EXPECT_EQ(pos.value(), 7u);
    const Result<std::size_t, std::string> read3 = handle.read(buffer, sizeof(buffer));
    ASSERT_TRUE(read3.isOk()) << read3.error();
    ASSERT_EQ(read3.value(), 3u);
    EXPECT_EQ(std::string(buffer, read3.value()), "789");

    pos = handle.seek(0, SeekOrigin::Begin);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    EXPECT_EQ(pos.value(), 0u);
    pos = handle.seek(0, SeekOrigin::End);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    EXPECT_EQ(pos.value(), 10u);
    const Result<std::size_t, std::string> atEnd = handle.read(buffer, sizeof(buffer));
    ASSERT_TRUE(atEnd.isOk()) << atEnd.error();
    EXPECT_EQ(atEnd.value(), 0u);

    // Positions before the start of the file are rejected.
    EXPECT_TRUE(handle.seek(-1, SeekOrigin::Begin).isErr());
    EXPECT_TRUE(handle.seek(-11, SeekOrigin::End).isErr());
    EXPECT_TRUE(handle.seek((std::numeric_limits<std::int64_t>::min)(), SeekOrigin::Begin)
                    .isErr());
    pos = handle.seek(0, SeekOrigin::Begin);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    EXPECT_TRUE(handle.seek(-1, SeekOrigin::Current).isErr());
    const Result<std::size_t, std::string> stillAtStart = handle.read(buffer, 1);
    ASSERT_TRUE(stillAtStart.isOk()) << stillAtStart.error();
    ASSERT_EQ(stillAtStart.value(), 1u);
    EXPECT_EQ(std::string(buffer, stillAtStart.value()), "0");

    // Overwrite in place through the read/write handle.
    pos = handle.seek(0, SeekOrigin::Begin);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    ASSERT_TRUE(handle.write("XX", 2).isOk());
    ASSERT_TRUE(handle.flush().isOk());
    pos = handle.seek(0, SeekOrigin::Begin);
    ASSERT_TRUE(pos.isOk()) << pos.error();
    const Result<std::size_t, std::string> all = handle.read(buffer, 10);
    ASSERT_TRUE(all.isOk()) << all.error();
    ASSERT_EQ(all.value(), 10u);
    EXPECT_EQ(std::string(buffer, all.value()), "XX23456789");
    ASSERT_TRUE(handle.close().isOk());
}

TEST_F(FileTest, SizeDoesNotMoveCursor) {
    const Path file = m_base / "size.txt";
    ASSERT_TRUE(writeText(file, "abcdef").isOk());
    Result<File, std::string> opened = File::open(file, FileMode::Read);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File handle = std::move(opened.value());

    char first = '\0';
    const Result<std::size_t, std::string> read1 = handle.read(&first, 1);
    ASSERT_TRUE(read1.isOk()) << read1.error();
    ASSERT_EQ(read1.value(), 1u);
    EXPECT_EQ(first, 'a');

    const Result<std::uint64_t, std::string> size = handle.size();
    ASSERT_TRUE(size.isOk()) << size.error();
    EXPECT_EQ(size.value(), 6u);

    char second = '\0';
    const Result<std::size_t, std::string> read2 = handle.read(&second, 1);
    ASSERT_TRUE(read2.isOk()) << read2.error();
    ASSERT_EQ(read2.value(), 1u);
    EXPECT_EQ(second, 'b');
}

TEST_F(FileTest, ReadOnlyWriteFails) {
    const Path file = m_base / "readonly.txt";
    ASSERT_TRUE(writeText(file, "content").isOk());
    Result<File, std::string> opened = File::open(file, FileMode::Read);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File handle = std::move(opened.value());

    char buffer[16];
    const Result<std::size_t, std::string> read = handle.read(buffer, sizeof(buffer));
    ASSERT_TRUE(read.isOk()) << read.error();
    ASSERT_EQ(read.value(), 7u);
    EXPECT_EQ(std::string(buffer, read.value()), "content");

    EXPECT_TRUE(handle.write("x", 1).isErr());
    EXPECT_TRUE(handle.writeAll(std::string("x")).isErr());
}

TEST_F(FileTest, OpenMissingFails) {
    const Path missing = m_base / "missing_file.txt";
    const Result<File, std::string> readOpen = File::open(missing, FileMode::Read);
    ASSERT_TRUE(readOpen.isErr());
    EXPECT_NE(readOpen.error().find("File::open"), std::string::npos);
    EXPECT_NE(readOpen.error().find("missing_file.txt"), std::string::npos);

    const Result<File, std::string> rwOpen = File::open(missing, FileMode::ReadWrite);
    ASSERT_TRUE(rwOpen.isErr());
    EXPECT_FALSE(exists(missing).value());

    Result<File, std::string> writeOpen = File::open(missing, FileMode::Write);
    ASSERT_TRUE(writeOpen.isOk()) << writeOpen.error();
    EXPECT_TRUE(writeOpen.value().isOpen());
    EXPECT_TRUE(writeOpen.value().close().isOk());
    EXPECT_TRUE(isFile(missing).value());
}

TEST_F(FileTest, ClosedHandleRejectsOperations) {
    const Path file = m_base / "closed.txt";
    Result<File, std::string> opened = File::open(file, FileMode::Write);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File handle = std::move(opened.value());
    ASSERT_TRUE(handle.writeAll(std::string("data")).isOk());
    ASSERT_TRUE(handle.close().isOk());
    EXPECT_FALSE(handle.isOpen());
    EXPECT_TRUE(handle.close().isOk());

    char buffer[4];
    EXPECT_TRUE(handle.read(buffer, sizeof(buffer)).isErr());
    EXPECT_TRUE(handle.write("x", 1).isErr());
    EXPECT_TRUE(handle.flush().isErr());
    EXPECT_TRUE(handle.seek(0, SeekOrigin::Begin).isErr());
    EXPECT_TRUE(handle.size().isErr());
    EXPECT_EQ(readText(file).value(), "data");

    File empty;
    EXPECT_FALSE(empty.isOpen());
    EXPECT_TRUE(empty.close().isOk());
    EXPECT_TRUE(empty.read(buffer, sizeof(buffer)).isErr());
    EXPECT_TRUE(empty.write("x", 1).isErr());
}

TEST_F(FileTest, FlushMakesDataVisible) {
    const Path file = m_base / "flush.tmp";
    Result<File, std::string> opened = File::open(file, FileMode::Write);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File handle = std::move(opened.value());
    ASSERT_TRUE(handle.writeAll(std::string("flushed")).isOk());
    ASSERT_TRUE(handle.flush().isOk());
    const Result<std::uint64_t, std::string> size = fileSize(file);
    ASSERT_TRUE(size.isOk()) << size.error();
    EXPECT_EQ(size.value(), 7u);
    ASSERT_TRUE(handle.close().isOk());
    EXPECT_EQ(readText(file).value(), "flushed");
}

TEST_F(FileTest, ReadAllFromCurrentPosition) {
    const Path file = m_base / "readall.txt";
    ASSERT_TRUE(writeText(file, "abcdef").isOk());

    Result<File, std::string> opened = File::open(file, FileMode::Read);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File handle = std::move(opened.value());

    const Result<std::string, std::string> all = handle.readAll();
    ASSERT_TRUE(all.isOk()) << all.error();
    EXPECT_EQ(all.value(), "abcdef");

    // At EOF the next readAll yields an empty string.
    const Result<std::string, std::string> atEnd = handle.readAll();
    ASSERT_TRUE(atEnd.isOk()) << atEnd.error();
    EXPECT_EQ(atEnd.value(), "");

    ASSERT_TRUE(handle.seek(2, SeekOrigin::Begin).isOk());
    const Result<std::string, std::string> rest = handle.readAll();
    ASSERT_TRUE(rest.isOk()) << rest.error();
    EXPECT_EQ(rest.value(), "cdef");
    ASSERT_TRUE(handle.close().isOk());

    File closed;
    const Result<std::string, std::string> failed = closed.readAll();
    ASSERT_TRUE(failed.isErr());
    EXPECT_NE(failed.error().find("File::readAll"), std::string::npos);
}

TEST_F(FileTest, MoveSemantics) {
    const Path first = m_base / "move_first.txt";
    const Path second = m_base / "move_second.txt";

    Result<File, std::string> opened = File::open(first, FileMode::Write);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    File a = std::move(opened.value());
    ASSERT_TRUE(a.writeAll(std::string("data")).isOk());

    File b(std::move(a));
    EXPECT_FALSE(a.isOpen());
    EXPECT_TRUE(b.isOpen());
    EXPECT_EQ(b.path(), first);
    EXPECT_TRUE(a.close().isOk());
    EXPECT_TRUE(a.write("x", 1).isErr());

    Result<File, std::string> otherOpen = File::open(second, FileMode::Write);
    ASSERT_TRUE(otherOpen.isOk()) << otherOpen.error();
    File c = std::move(otherOpen.value());
    ASSERT_TRUE(c.writeAll(std::string("other")).isOk());

    // Move assignment closes and flushes `b` before taking over `c`.
    b = std::move(c);
    EXPECT_FALSE(c.isOpen());
    EXPECT_TRUE(b.isOpen());
    EXPECT_EQ(b.path(), second);
    EXPECT_EQ(readText(first).value(), "data");

    ASSERT_TRUE(b.writeAll(std::string("!")).isOk());
    ASSERT_TRUE(b.close().isOk());
    EXPECT_EQ(readText(second).value(), "other!");
}

TEST_F(FileTest, MetadataQueries) {
    const Path missing = m_base / "metadata_missing.txt";
    const Result<FileMetadata, std::string> missingMeta = metadata(missing);
    ASSERT_TRUE(missingMeta.isOk()) << missingMeta.error();
    EXPECT_FALSE(missingMeta.value().exists);
    EXPECT_FALSE(missingMeta.value().isFile);
    EXPECT_FALSE(missingMeta.value().isDirectory);
    EXPECT_EQ(missingMeta.value().size, 0u);

    const Path file = m_base / "metadata.txt";
    ASSERT_TRUE(writeText(file, "metadata body").isOk());
    const Result<FileMetadata, std::string> fileMeta = metadata(file);
    ASSERT_TRUE(fileMeta.isOk()) << fileMeta.error();
    EXPECT_TRUE(fileMeta.value().exists);
    EXPECT_TRUE(fileMeta.value().isFile);
    EXPECT_FALSE(fileMeta.value().isDirectory);
    EXPECT_EQ(fileMeta.value().size, static_cast<std::uint64_t>(13u));

    const Path dir = m_base / "metadata_dir";
    ASSERT_TRUE(createDirectory(dir).isOk());
    const Result<FileMetadata, std::string> dirMeta = metadata(dir);
    ASSERT_TRUE(dirMeta.isOk()) << dirMeta.error();
    EXPECT_TRUE(dirMeta.value().exists);
    EXPECT_FALSE(dirMeta.value().isFile);
    EXPECT_TRUE(dirMeta.value().isDirectory);
}

TEST_F(FileTest, Utf8PathRoundTrip) {
    const Path dir = m_base / "中文目录";
    ASSERT_TRUE(createDirectory(dir).isOk());
    const Path file = dir / "数据.bin";
    const std::string content = "内容";

    Result<File, std::string> out = File::open(file, FileMode::Write);
    ASSERT_TRUE(out.isOk()) << out.error();
    ASSERT_TRUE(out.value().writeAll(content).isOk());
    ASSERT_TRUE(out.value().close().isOk());

    const Result<FileMetadata, std::string> meta = metadata(file);
    ASSERT_TRUE(meta.isOk()) << meta.error();
    EXPECT_TRUE(meta.value().exists);
    EXPECT_TRUE(meta.value().isFile);
    EXPECT_EQ(meta.value().size, static_cast<std::uint64_t>(content.size()));

    Result<File, std::string> in = File::open(file, FileMode::Read);
    ASSERT_TRUE(in.isOk()) << in.error();
    char buffer[16];
    const Result<std::size_t, std::string> read = in.value().read(buffer, sizeof(buffer));
    ASSERT_TRUE(read.isOk()) << read.error();
    EXPECT_EQ(std::string(buffer, read.value()), content);
}
