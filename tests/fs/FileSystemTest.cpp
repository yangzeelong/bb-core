#include "bbcore/fs/FileSystem.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using namespace bbcore;
using namespace bbcore::fs;

namespace {

long currentProcessId() {
#ifdef _WIN32
    return static_cast<long>(_getpid());
#else
    return static_cast<long>(::getpid());
#endif
}

// Fails the current test when `dir` still holds an atomic-write temporary.
void expectNoTemporaryLeftovers(const Path& dir) {
    const Result<std::vector<Path>, std::string> entries = listDirectory(dir);
    ASSERT_TRUE(entries.isOk()) << entries.error();
    for (const Path& entry : entries.value()) {
        EXPECT_EQ(entry.name().find(".bbcore_"), std::string::npos)
            << "leftover temporary: " << entry.asPosix();
    }
}

class FileSystemTest : public ::testing::Test {
protected:
    void SetUp() override {
        const Result<Path, std::string> temp = tempDirectoryPath();
        ASSERT_TRUE(temp.isOk()) << temp.error();
        m_base = temp.value() / ("bbcore_fs_test_" + std::to_string(currentProcessId()));
        m_hasBase = true;
        const Result<Unit, std::string> removed = removeAll(m_base);
        ASSERT_TRUE(removed.isOk()) << removed.error();
        const Result<Unit, std::string> created = createDirectories(m_base);
        ASSERT_TRUE(created.isOk()) << created.error();
    }

    void TearDown() override {
        if (m_hasBase) {
            const Result<Unit, std::string> removed = removeAll(m_base);
            EXPECT_TRUE(removed.isOk()) << removed.error();
        }
    }

    Path m_base;
    bool m_hasBase = false;
};

} // namespace

TEST_F(FileSystemTest, QueriesAndFileSize) {
    const Path missing = m_base / "missing.txt";
    const Result<bool, std::string> missingExists = exists(missing);
    ASSERT_TRUE(missingExists.isOk());
    EXPECT_FALSE(missingExists.value());
    EXPECT_FALSE(isFile(missing).value());
    EXPECT_FALSE(isDirectory(missing).value());
    EXPECT_TRUE(fileSize(missing).isErr());

    const Path file = m_base / "sample.txt";
    const std::string content = "hello fs";
    ASSERT_TRUE(writeText(file, content).isOk());
    EXPECT_TRUE(exists(file).value());
    EXPECT_TRUE(isFile(file).value());
    EXPECT_FALSE(isDirectory(file).value());
    const Result<std::uint64_t, std::string> size = fileSize(file);
    ASSERT_TRUE(size.isOk());
    EXPECT_EQ(size.value(), static_cast<std::uint64_t>(content.size()));

    const Path dir = m_base / "sub";
    ASSERT_TRUE(createDirectory(dir).isOk());
    EXPECT_TRUE(exists(dir).value());
    EXPECT_TRUE(isDirectory(dir).value());
    EXPECT_FALSE(isFile(dir).value());
    EXPECT_TRUE(fileSize(dir).isErr());

    EXPECT_TRUE(file.exists().value());
    EXPECT_TRUE(file.isFile().value());
    EXPECT_FALSE(file.isDir().value());
    EXPECT_FALSE(file.isDirectory().value());
    EXPECT_EQ(file.fileSize().value(), static_cast<std::uint64_t>(content.size()));
    EXPECT_TRUE(dir.isDir().value());
    EXPECT_FALSE(missing.exists().value());
}

TEST_F(FileSystemTest, TextReadWrite) {
    const Path dir = m_base / "dir";
    ASSERT_TRUE(createDirectory(dir).isOk());
    const Path file = dir / "note.txt";
    const std::string text = "hello\n中文内容\nline3";
    ASSERT_TRUE(writeText(file, text).isOk());
    const Result<std::string, std::string> read = readText(file);
    ASSERT_TRUE(read.isOk());
    EXPECT_EQ(read.value(), text);

    ASSERT_TRUE(writeText(file, "short").isOk());
    EXPECT_EQ(readText(file).value(), "short");

    const Path empty = dir / "empty.txt";
    ASSERT_TRUE(writeText(empty, "").isOk());
    ASSERT_TRUE(empty.exists().isOk());
    EXPECT_TRUE(empty.exists().value());
    EXPECT_EQ(readText(empty).value(), "");
    EXPECT_EQ(fileSize(empty).value(), 0u);

    EXPECT_TRUE(writeText(dir / "missing" / "x.txt", "x").isErr());
    EXPECT_TRUE(readText(dir / "missing.txt").isErr());
    EXPECT_TRUE(readText(dir).isErr());
    EXPECT_TRUE(writeText(dir, "x").isErr());

    EXPECT_TRUE(file.writeText("via member").isOk());
    const Result<std::string, std::string> memberRead = file.readText();
    ASSERT_TRUE(memberRead.isOk());
    EXPECT_EQ(memberRead.value(), "via member");
}

TEST_F(FileSystemTest, BytesReadWrite) {
    const std::vector<std::uint8_t> raw = {0x00, 0x01, 0x02, 0xFF, 0x80, 'A', 0x00};
    const Bytes data = Bytes::Copy(raw.data(), raw.size());
    const Path file = m_base / "blob.bin";
    ASSERT_TRUE(writeBytes(file, data).isOk());
    const Result<Bytes, std::string> read = readBytes(file);
    ASSERT_TRUE(read.isOk());
    EXPECT_EQ(read.value(), data);
    EXPECT_EQ(fileSize(file).value(), static_cast<std::uint64_t>(raw.size()));

    const Bytes empty = Bytes();
    const Path emptyFile = m_base / "empty.bin";
    ASSERT_TRUE(writeBytes(emptyFile, empty).isOk());
    const Result<Bytes, std::string> emptyRead = readBytes(emptyFile);
    ASSERT_TRUE(emptyRead.isOk());
    EXPECT_TRUE(emptyRead.value().empty());

    EXPECT_TRUE(readBytes(m_base / "missing.bin").isErr());

    const Bytes memberData = Bytes::Copy("member bytes");
    ASSERT_TRUE(file.writeBytes(memberData).isOk());
    const Result<Bytes, std::string> memberRead = file.readBytes();
    ASSERT_TRUE(memberRead.isOk());
    EXPECT_EQ(memberRead.value(), memberData);
}

TEST_F(FileSystemTest, DirectoryCreation) {
    const Path one = m_base / "one";
    ASSERT_TRUE(createDirectory(one).isOk());
    EXPECT_TRUE(isDirectory(one).value());
    EXPECT_TRUE(createDirectory(one).isOk());

    EXPECT_TRUE(createDirectory(m_base / "missing" / "nested").isErr());

    const Path deep = m_base / "deep" / "a" / "b" / "c";
    ASSERT_TRUE(createDirectories(deep).isOk());
    EXPECT_TRUE(isDirectory(deep).value());
    EXPECT_TRUE(isDirectory(m_base / "deep").value());
    EXPECT_TRUE(createDirectories(deep).isOk());

    const Path blocker = m_base / "blocker";
    ASSERT_TRUE(writeText(blocker, "not a dir").isOk());
    EXPECT_TRUE(createDirectory(blocker).isErr());
    EXPECT_TRUE(createDirectories(blocker / "child").isErr());

    const Path viaMember = m_base / "member" / "nested";
    ASSERT_TRUE(viaMember.mkdir(true).isOk());
    EXPECT_TRUE(viaMember.isDir().value());
    const Path single = m_base / "single-member";
    ASSERT_TRUE(single.mkdir().isOk());
    EXPECT_TRUE(single.isDirectory().value());
}

TEST_F(FileSystemTest, RemoveAndRemoveAll) {
    const Path file = m_base / "remove_me.txt";
    ASSERT_TRUE(writeText(file, "data").isOk());
    ASSERT_TRUE(remove(file).isOk());
    EXPECT_FALSE(exists(file).value());
    EXPECT_TRUE(remove(file).isErr());

    const Path emptyDir = m_base / "empty_dir";
    ASSERT_TRUE(createDirectory(emptyDir).isOk());
    ASSERT_TRUE(remove(emptyDir).isOk());
    EXPECT_FALSE(exists(emptyDir).value());

    const Path nonEmpty = m_base / "non_empty";
    ASSERT_TRUE(createDirectories(nonEmpty / "inner").isOk());
    ASSERT_TRUE(writeText(nonEmpty / "inner" / "f.txt", "x").isOk());
    EXPECT_TRUE(remove(nonEmpty).isErr());
    EXPECT_TRUE(nonEmpty.exists().value());

    const Path tree = m_base / "中文树";
    ASSERT_TRUE(createDirectories(tree / "子目录" / "更深").isOk());
    ASSERT_TRUE(writeText(tree / "root.txt", "root").isOk());
    ASSERT_TRUE(writeText(tree / "子目录" / "a.txt", "a").isOk());
    ASSERT_TRUE(writeText(tree / "子目录" / "更深" / "b.txt", "b").isOk());
    ASSERT_TRUE(removeAll(tree).isOk());
    EXPECT_FALSE(tree.exists().value());
    EXPECT_TRUE(removeAll(tree).isOk());
    EXPECT_TRUE(removeAll(m_base / "does_not_exist").isOk());

    const Path unlinkFile = m_base / "unlink.txt";
    ASSERT_TRUE(writeText(unlinkFile, "u").isOk());
    ASSERT_TRUE(unlinkFile.unlink().isOk());
    EXPECT_FALSE(unlinkFile.exists().value());
    EXPECT_TRUE(unlinkFile.unlink().isErr());

    const Path unlinkDir = m_base / "unlink_dir";
    ASSERT_TRUE(createDirectory(unlinkDir).isOk());
    EXPECT_TRUE(unlinkDir.unlink().isErr());
    EXPECT_TRUE(unlinkDir.exists().value());

    const Path rmdirFile = m_base / "rmdir_file.txt";
    ASSERT_TRUE(writeText(rmdirFile, "f").isOk());
    EXPECT_TRUE(rmdirFile.rmdir().isErr());

    const Path rmdirDir = m_base / "rmdir_dir";
    ASSERT_TRUE(createDirectory(rmdirDir).isOk());
    ASSERT_TRUE(rmdirDir.rmdir().isOk());
    EXPECT_FALSE(rmdirDir.exists().value());

    const Path rmdirNonEmpty = m_base / "rmdir_non_empty";
    ASSERT_TRUE(createDirectories(rmdirNonEmpty / "child").isOk());
    EXPECT_TRUE(rmdirNonEmpty.rmdir().isErr());
}

TEST_F(FileSystemTest, RenameAndCopy) {
    const Path source = m_base / "source.txt";
    const Path target = m_base / "target.txt";
    ASSERT_TRUE(writeText(source, "rename me").isOk());
    ASSERT_TRUE(rename(source, target).isOk());
    EXPECT_FALSE(exists(source).value());
    EXPECT_EQ(readText(target).value(), "rename me");

    const Path other = m_base / "other.txt";
    ASSERT_TRUE(writeText(other, "existing").isOk());
    EXPECT_TRUE(rename(target, other).isErr());
    EXPECT_TRUE(target.exists().value());
    EXPECT_EQ(readText(other).value(), "existing");
    EXPECT_TRUE(rename(m_base / "missing.txt", m_base / "x.txt").isErr());

    const Path dir = m_base / "dir_to_move";
    ASSERT_TRUE(createDirectories(dir / "inner").isOk());
    ASSERT_TRUE(writeText(dir / "inner" / "f.txt", "f").isOk());
    const Path movedDir = m_base / "dir_moved";
    ASSERT_TRUE(rename(dir, movedDir).isOk());
    EXPECT_FALSE(dir.exists().value());
    EXPECT_EQ(readText(movedDir / "inner" / "f.txt").value(), "f");

    const Path copySource = m_base / "copy_source.bin";
    const Path copyTarget = m_base / "copy_target.bin";
    const Bytes payload = Bytes::Copy(std::string("binary\0payload", 14));
    ASSERT_TRUE(writeBytes(copySource, payload).isOk());
    ASSERT_TRUE(copyFile(copySource, copyTarget).isOk());
    EXPECT_EQ(readBytes(copyTarget).value(), payload);

    ASSERT_TRUE(writeText(copyTarget, "old longer content").isOk());
    ASSERT_TRUE(copyFile(copySource, copyTarget).isOk());
    EXPECT_EQ(readBytes(copyTarget).value(), payload);

    EXPECT_TRUE(copyFile(m_base / "missing.bin", copyTarget).isErr());
    EXPECT_TRUE(copyFile(dir, copyTarget).isErr());
    EXPECT_TRUE(copyFile(copySource, m_base / "missing_dir" / "x.bin").isErr());
    EXPECT_TRUE(copyFile(copySource, copySource).isErr());
    EXPECT_TRUE(copyFile(copySource, m_base).isErr());
}

TEST_F(FileSystemTest, CopyFileRejectsAliasesOnPosix) {
#ifndef _WIN32
    const Path source = m_base / "copy_alias_source.txt";
    ASSERT_TRUE(writeText(source, "original").isOk());

    const Path link = m_base / "copy_alias_link.txt";
    ASSERT_EQ(0, ::symlink(source.string().c_str(), link.string().c_str()));
    const Result<Unit, std::string> linkCopy = copyFile(source, link);
    ASSERT_TRUE(linkCopy.isErr());
    EXPECT_NE(linkCopy.error().find("same file"), std::string::npos);
    EXPECT_EQ(readText(source).value(), "original");
    EXPECT_EQ(readText(link).value(), "original");

    const Path hard = m_base / "copy_alias_hard.txt";
    ASSERT_EQ(0, ::link(source.string().c_str(), hard.string().c_str()));
    const Result<Unit, std::string> hardCopy = copyFile(source, hard);
    ASSERT_TRUE(hardCopy.isErr());
    EXPECT_NE(hardCopy.error().find("same file"), std::string::npos);
    EXPECT_EQ(readText(source).value(), "original");
    EXPECT_EQ(readText(hard).value(), "original");

    // Overwriting a regular destination still succeeds with the new content.
    const Path target = m_base / "copy_alias_target.txt";
    ASSERT_TRUE(writeText(target, "old content that is longer").isOk());
    ASSERT_TRUE(copyFile(source, target).isOk());
    EXPECT_EQ(readText(target).value(), "original");
#else
    GTEST_SKIP() << "symlink/hardlink alias checks are POSIX-only";
#endif
}

TEST_F(FileSystemTest, ListDirectoryAndIterDir) {
    EXPECT_TRUE(listDirectory(m_base / "missing").isErr());
    const Path file = m_base / "file.txt";
    ASSERT_TRUE(writeText(file, "file").isOk());
    EXPECT_TRUE(listDirectory(file).isErr());

    const Path dir = m_base / "listing";
    ASSERT_TRUE(createDirectory(dir).isOk());
    const Result<std::vector<Path>, std::string> empty = listDirectory(dir);
    ASSERT_TRUE(empty.isOk());
    EXPECT_TRUE(empty.value().empty());

    ASSERT_TRUE(writeText(dir / "b.txt", "b").isOk());
    ASSERT_TRUE(writeText(dir / "a.txt", "a").isOk());
    ASSERT_TRUE(writeText(dir / "中文.txt", "cn").isOk());
    ASSERT_TRUE(createDirectory(dir / "sub").isOk());

    const Result<std::vector<Path>, std::string> entries = listDirectory(dir);
    ASSERT_TRUE(entries.isOk());
    const std::vector<Path> expected = {dir / "a.txt", dir / "b.txt", dir / "sub",
                                        dir / "中文.txt"};
    ASSERT_EQ(entries.value().size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(entries.value()[i], expected[i]);
    }

    const Result<std::vector<Path>, std::string> viaMember = dir.iterDir();
    ASSERT_TRUE(viaMember.isOk());
    ASSERT_EQ(viaMember.value().size(), expected.size());
    EXPECT_EQ(viaMember.value()[0], expected[0]);
}

TEST_F(FileSystemTest, ChineseUtf8Paths) {
    const Path dir = m_base / "中文目录" / "子目录";
    ASSERT_TRUE(createDirectories(dir).isOk());
    const Path file = dir / "文件.txt";
    const std::string content = "你好，bb-core！\n第二行";
    ASSERT_TRUE(writeText(file, content).isOk());
    EXPECT_TRUE(isFile(file).value());
    EXPECT_EQ(readText(file).value(), content);

    const Result<std::vector<Path>, std::string> entries = listDirectory(dir);
    ASSERT_TRUE(entries.isOk());
    ASSERT_EQ(entries.value().size(), 1u);
    EXPECT_EQ(entries.value()[0].name(), "文件.txt");

    const Path renamed = dir / "新名字.txt";
    ASSERT_TRUE(rename(file, renamed).isOk());
    EXPECT_TRUE(renamed.exists().value());

    const Path copied = dir / "副本.txt";
    ASSERT_TRUE(copyFile(renamed, copied).isOk());
    EXPECT_EQ(readText(copied).value(), content);

    ASSERT_TRUE(removeAll(m_base / "中文目录").isOk());
    EXPECT_FALSE((m_base / "中文目录").exists().value());
}

TEST_F(FileSystemTest, CurrentAndTempDirectories) {
    const Result<Path, std::string> cwd = currentPath();
    ASSERT_TRUE(cwd.isOk()) << cwd.error();
    EXPECT_TRUE(cwd.value().isAbsolute());
    EXPECT_TRUE(isDirectory(cwd.value()).value());

    const Result<Path, std::string> temp = tempDirectoryPath();
    ASSERT_TRUE(temp.isOk()) << temp.error();
    EXPECT_TRUE(temp.value().isAbsolute());
    EXPECT_TRUE(isDirectory(temp.value()).value());
}

TEST_F(FileSystemTest, MetadataReportsMtimeAndSymlink) {
    const Path file = m_base / "metadata_fields.txt";
    ASSERT_TRUE(writeText(file, "hello").isOk());

    const Result<FileMetadata, std::string> meta = metadata(file);
    ASSERT_TRUE(meta.isOk()) << meta.error();
    EXPECT_TRUE(meta.value().exists);
    EXPECT_TRUE(meta.value().isFile);
    EXPECT_FALSE(meta.value().isDirectory);
    EXPECT_FALSE(meta.value().isSymlink);
    EXPECT_EQ(meta.value().size, 5u);
    EXPECT_GT(meta.value().modifiedTime, 1000000000);

    const Result<FileMetadata, std::string> missing = metadata(m_base / "missing_meta");
    ASSERT_TRUE(missing.isOk()) << missing.error();
    EXPECT_FALSE(missing.value().exists);
    EXPECT_FALSE(missing.value().isSymlink);
    EXPECT_EQ(missing.value().modifiedTime, 0);

#ifdef _WIN32
    GTEST_SKIP() << "creating symlinks requires extra privileges on Windows";
#else
    const Path link = m_base / "metadata_link.txt";
    ASSERT_EQ(0, ::symlink(file.string().c_str(), link.string().c_str()));
    const Result<FileMetadata, std::string> linkMeta = metadata(link);
    ASSERT_TRUE(linkMeta.isOk()) << linkMeta.error();
    EXPECT_TRUE(linkMeta.value().exists);
    EXPECT_TRUE(linkMeta.value().isSymlink);
    EXPECT_TRUE(linkMeta.value().isFile);
    EXPECT_EQ(linkMeta.value().size, 5u);
    EXPECT_EQ(0, ::unlink(link.string().c_str()));
#endif
}

TEST_F(FileSystemTest, ErrorPathsAndMessages) {
    const Path missing = m_base / "missing_read.txt";
    const Result<std::string, std::string> read = readText(missing);
    ASSERT_TRUE(read.isErr());
    EXPECT_FALSE(read.error().empty());
    EXPECT_NE(read.error().find("missing_read.txt"), std::string::npos);

    const Path file = m_base / "not_a_dir.txt";
    ASSERT_TRUE(writeText(file, "x").isOk());
    const Result<bool, std::string> childExists = exists(file / "child");
    ASSERT_TRUE(childExists.isOk());
    EXPECT_FALSE(childExists.value());

    EXPECT_TRUE(createDirectories(file / "child").isErr());
    EXPECT_TRUE(listDirectory(file).isErr());
    EXPECT_TRUE(copyFile(file, file / "child").isErr());
}

TEST_F(FileSystemTest, WriteTextAtomicCreatesAndReplaces) {
    const Path file = m_base / "atomic.txt";
    ASSERT_TRUE(writeTextAtomic(file, "first").isOk());
    EXPECT_TRUE(isFile(file).value());
    EXPECT_EQ(readText(file).value(), "first");
    expectNoTemporaryLeftovers(m_base);

    const std::string updated = "second, longer content";
    ASSERT_TRUE(writeTextAtomic(file, updated).isOk());
    EXPECT_EQ(readText(file).value(), updated);
    EXPECT_EQ(fileSize(file).value(), static_cast<std::uint64_t>(updated.size()));
    expectNoTemporaryLeftovers(m_base);

    // An empty payload truncates the destination, like `writeText` does.
    ASSERT_TRUE(writeTextAtomic(file, "").isOk());
    EXPECT_EQ(fileSize(file).value(), 0u);
    EXPECT_EQ(readText(file).value(), "");
    expectNoTemporaryLeftovers(m_base);
}

TEST_F(FileSystemTest, WriteTextAtomicReplacesExistingContent) {
    const Path file = m_base / "atomic_replace.txt";
    ASSERT_TRUE(writeText(file, "old content").isOk());
    ASSERT_TRUE(writeTextAtomic(file, "new").isOk());
    EXPECT_EQ(readText(file).value(), "new");
    expectNoTemporaryLeftovers(m_base);

    const std::string longer = "new content that is longer than the old one";
    ASSERT_TRUE(writeTextAtomic(file, longer).isOk());
    EXPECT_EQ(readText(file).value(), longer);
    EXPECT_EQ(fileSize(file).value(), static_cast<std::uint64_t>(longer.size()));
    expectNoTemporaryLeftovers(m_base);
}

TEST_F(FileSystemTest, WriteTextAtomicMissingDirectory) {
    const Path missing = m_base / "no_such_dir" / "file.txt";
    const Result<Unit, std::string> result = writeTextAtomic(missing, "x");
    ASSERT_TRUE(result.isErr());
    EXPECT_NE(result.error().find("fs::writeTextAtomic"), std::string::npos);
    EXPECT_NE(result.error().find("file.txt"), std::string::npos);
    EXPECT_FALSE(exists(missing).value());
    expectNoTemporaryLeftovers(m_base);

    // A regular file used as a directory fails the same way.
    const Path blocker = m_base / "atomic_blocker.txt";
    ASSERT_TRUE(writeText(blocker, "x").isOk());
    const Result<Unit, std::string> blocked = writeTextAtomic(blocker / "child.txt", "x");
    ASSERT_TRUE(blocked.isErr());
    EXPECT_NE(blocked.error().find("fs::writeTextAtomic"), std::string::npos);
    expectNoTemporaryLeftovers(m_base);
}

TEST_F(FileSystemTest, WriteTextAtomicCleansUpTemporaryOnFailure) {
    // Replacing a directory with a file fails after the temporary has already
    // been written, so the temporary must be removed again.
    const Path dir = m_base / "atomic_target_dir";
    ASSERT_TRUE(createDirectory(dir).isOk());
    const Result<Unit, std::string> result = writeTextAtomic(dir, "x");
    ASSERT_TRUE(result.isErr());
    EXPECT_NE(result.error().find("fs::writeTextAtomic"), std::string::npos);
    EXPECT_TRUE(isDirectory(dir).value());

    const Result<std::vector<Path>, std::string> entries = listDirectory(m_base);
    ASSERT_TRUE(entries.isOk()) << entries.error();
    ASSERT_EQ(entries.value().size(), 1u);
    EXPECT_EQ(entries.value()[0].name(), "atomic_target_dir");
}

TEST_F(FileSystemTest, WriteBytesAtomicRoundTrip) {
    const std::vector<std::uint8_t> raw = {0x00, 0xFF, 0x00, 'A', 0x00, 0x7F, 0x00};
    const Bytes data = Bytes::Copy(raw.data(), raw.size());
    const Path file = m_base / "atomic.bin";
    ASSERT_TRUE(writeBytesAtomic(file, data).isOk());
    const Result<Bytes, std::string> read = readBytes(file);
    ASSERT_TRUE(read.isOk());
    EXPECT_EQ(read.value(), data);
    EXPECT_EQ(fileSize(file).value(), static_cast<std::uint64_t>(raw.size()));
    expectNoTemporaryLeftovers(m_base);

    // A shorter payload must not leave the previous tail behind.
    const Bytes shorter = Bytes::Copy(std::string("\0\0", 2));
    ASSERT_TRUE(writeBytesAtomic(file, shorter).isOk());
    EXPECT_EQ(fileSize(file).value(), 2u);
    EXPECT_EQ(readBytes(file).value(), shorter);

    const Bytes empty = Bytes();
    ASSERT_TRUE(writeBytesAtomic(file, empty).isOk());
    EXPECT_EQ(fileSize(file).value(), 0u);
    EXPECT_TRUE(readBytes(file).value().empty());
    expectNoTemporaryLeftovers(m_base);

    EXPECT_TRUE(writeBytesAtomic(m_base / "missing_dir" / "x.bin", data).isErr());
    expectNoTemporaryLeftovers(m_base);
}
