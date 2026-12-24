#include "bbcore/fs/TempDir.hpp"

#include "bbcore/fs/File.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace bbcore;
using namespace bbcore::fs;

TEST(TempDirTest, CreatesDirectoryAndCleansUpRecursively) {
    const Result<Path, std::string> temp = tempDirectoryPath();
    ASSERT_TRUE(temp.isOk()) << temp.error();

    Result<TempDir, std::string> created = TempDir::create("bbcore_td_test");
    ASSERT_TRUE(created.isOk()) << created.error();
    TempDir dir = std::move(created.value());
    EXPECT_TRUE(dir.valid());
    const Path root = dir.path();
    EXPECT_EQ(root.parent(), temp.value());
    const Result<bool, std::string> isDirResult = isDirectory(root);
    ASSERT_TRUE(isDirResult.isOk()) << isDirResult.error();
    EXPECT_TRUE(isDirResult.value());

    ASSERT_TRUE(writeText(root / "top.txt", "top").isOk());
    ASSERT_TRUE(createDirectories(root / "nested" / "deep").isOk());
    ASSERT_TRUE(writeText(root / "nested" / "deep" / "leaf.txt", "leaf").isOk());

    {
        TempDir moved = std::move(dir);
        EXPECT_FALSE(dir.valid());
        EXPECT_TRUE(moved.valid());
        EXPECT_EQ(moved.path(), root);
        EXPECT_TRUE(isFile(root / "nested" / "deep" / "leaf.txt").value());
    }
    EXPECT_FALSE(dir.valid());
    EXPECT_FALSE(exists(root).value());
}

TEST(TempDirTest, CreatesUniqueDirectories) {
    const int count = 8;
    std::vector<TempDir> dirs;
    std::set<std::string> seen;
    for (int i = 0; i < count; ++i) {
        Result<TempDir, std::string> created = TempDir::create("bbcore_unique");
        ASSERT_TRUE(created.isOk()) << created.error();
        TempDir dir = std::move(created.value());
        ASSERT_TRUE(dir.valid());
        const Path path = dir.path();
        EXPECT_TRUE(seen.insert(path.asPosix()).second);
        EXPECT_TRUE(isDirectory(path).value());
        dirs.push_back(std::move(dir));
    }
    ASSERT_EQ(dirs.size(), static_cast<std::size_t>(count));

    std::vector<Path> paths;
    for (const TempDir& dir : dirs) {
        paths.push_back(dir.path());
    }
    dirs.clear();
    for (const Path& path : paths) {
        EXPECT_FALSE(exists(path).value());
    }
}

TEST(TempDirTest, MoveAndMoveAssignment) {
    Result<TempDir, std::string> firstCreated = TempDir::create("bbcore_move");
    ASSERT_TRUE(firstCreated.isOk()) << firstCreated.error();
    TempDir first = std::move(firstCreated.value());
    const Path firstPath = first.path();

    TempDir second(std::move(first));
    EXPECT_FALSE(first.valid());
    EXPECT_TRUE(second.valid());
    EXPECT_EQ(second.path(), firstPath);
    EXPECT_TRUE(isDirectory(firstPath).value());

    Result<TempDir, std::string> thirdCreated = TempDir::create("bbcore_move");
    ASSERT_TRUE(thirdCreated.isOk()) << thirdCreated.error();
    TempDir third = std::move(thirdCreated.value());
    const Path thirdPath = third.path();
    EXPECT_NE(thirdPath, firstPath);

    // Move assignment removes the previously owned directory first.
    second = std::move(third);
    EXPECT_FALSE(third.valid());
    EXPECT_TRUE(second.valid());
    EXPECT_EQ(second.path(), thirdPath);
    EXPECT_FALSE(exists(firstPath).value());
    EXPECT_TRUE(isDirectory(thirdPath).value());

    TempDir empty;
    EXPECT_FALSE(empty.valid());
    second = std::move(empty);
    EXPECT_FALSE(second.valid());
    EXPECT_FALSE(exists(thirdPath).value());
}

TEST(TempDirTest, ExplicitRemove) {
    Result<TempDir, std::string> created = TempDir::create("bbcore_remove");
    ASSERT_TRUE(created.isOk()) << created.error();
    TempDir dir = std::move(created.value());
    const Path path = dir.path();
    ASSERT_TRUE(createDirectories(path / "sub").isOk());
    ASSERT_TRUE(writeText(path / "sub" / "f.txt", "f").isOk());

    const Result<Unit, std::string> removed = dir.remove();
    ASSERT_TRUE(removed.isOk()) << removed.error();
    EXPECT_FALSE(dir.valid());
    EXPECT_FALSE(exists(path).value());

    // Removing again is a no-op that still succeeds.
    EXPECT_TRUE(dir.remove().isOk());
    EXPECT_FALSE(dir.valid());
}

TEST(TempDirTest, TempFileLifecycle) {
    const Result<Path, std::string> temp = tempDirectoryPath();
    ASSERT_TRUE(temp.isOk()) << temp.error();

    Result<TempFile, std::string> created = TempFile::create("bbcore_tf_test", ".dat");
    ASSERT_TRUE(created.isOk()) << created.error();
    TempFile file = std::move(created.value());
    EXPECT_TRUE(file.valid());
    const Path path = file.path();
    EXPECT_EQ(path.parent(), temp.value());
    EXPECT_EQ(path.suffix(), ".dat");
    EXPECT_TRUE(isFile(path).value());
    EXPECT_EQ(fileSize(path).value(), 0u);

    Result<File, std::string> opened = File::open(path, FileMode::Write);
    ASSERT_TRUE(opened.isOk()) << opened.error();
    ASSERT_TRUE(opened.value().writeAll(std::string("payload")).isOk());
    ASSERT_TRUE(opened.value().close().isOk());
    EXPECT_EQ(readText(path).value(), "payload");

    {
        TempFile moved = std::move(file);
        EXPECT_FALSE(file.valid());
        EXPECT_TRUE(moved.valid());
        EXPECT_EQ(moved.path(), path);
        EXPECT_TRUE(isFile(path).value());
        EXPECT_EQ(fileSize(path).value(), 7u);
    }
    EXPECT_FALSE(file.valid());
    EXPECT_FALSE(exists(path).value());
}

TEST(TempDirTest, TempFileUniquenessAndSuffix) {
    const int count = 12;
    std::vector<TempFile> files;
    std::set<std::string> seen;
    for (int i = 0; i < count; ++i) {
        const std::string suffix = (i % 2 == 0) ? std::string(".tmp") : std::string();
        Result<TempFile, std::string> created = TempFile::create("bbcore_multi", suffix);
        ASSERT_TRUE(created.isOk()) << created.error();
        TempFile file = std::move(created.value());
        ASSERT_TRUE(file.valid());
        const Path path = file.path();
        EXPECT_TRUE(seen.insert(path.asPosix()).second);
        EXPECT_EQ(path.suffix(), suffix);
        EXPECT_TRUE(isFile(path).value());
        EXPECT_EQ(fileSize(path).value(), 0u);
        files.push_back(std::move(file));
    }
    ASSERT_EQ(files.size(), static_cast<std::size_t>(count));

    std::vector<Path> paths;
    for (const TempFile& file : files) {
        paths.push_back(file.path());
    }
    files.clear();
    for (const Path& path : paths) {
        EXPECT_FALSE(exists(path).value());
    }
}

TEST(TempDirTest, TempFileExplicitRemove) {
    Result<TempFile, std::string> created = TempFile::create("bbcore_tf_remove");
    ASSERT_TRUE(created.isOk()) << created.error();
    TempFile file = std::move(created.value());
    const Path path = file.path();
    ASSERT_TRUE(writeText(path, "data").isOk());

    const Result<Unit, std::string> removed = file.remove();
    ASSERT_TRUE(removed.isOk()) << removed.error();
    EXPECT_FALSE(file.valid());
    EXPECT_FALSE(exists(path).value());
    EXPECT_TRUE(file.remove().isOk());
    EXPECT_FALSE(file.valid());
}

TEST(TempDirTest, TempFileRemovedExternally) {
    Result<TempFile, std::string> created = TempFile::create("bbcore_tf_ext");
    ASSERT_TRUE(created.isOk()) << created.error();
    TempFile file = std::move(created.value());
    const Path path = file.path();

    ASSERT_TRUE(remove(path).isOk());
    EXPECT_FALSE(exists(path).value());

    const Result<Unit, std::string> removed = file.remove();
    ASSERT_TRUE(removed.isOk()) << removed.error();
    EXPECT_FALSE(file.valid());
}

TEST(TempDirTest, RejectsUnsafeLabels) {
    const Result<Path, std::string> temp = tempDirectoryPath();
    ASSERT_TRUE(temp.isOk()) << temp.error();

    const std::vector<std::string> badPrefixes = {
        "/tmp/evil", "../evil", "..", ".", "a b", "a/b", "a\\b", "a:b"};
    for (const std::string& bad : badPrefixes) {
        const Result<TempDir, std::string> dir = TempDir::create(bad);
        ASSERT_TRUE(dir.isErr()) << bad;
        EXPECT_NE(dir.error().find("TempDir::create"), std::string::npos);
        EXPECT_NE(dir.error().find("invalid prefix"), std::string::npos);

        const Result<TempFile, std::string> file = TempFile::create(bad, ".dat");
        ASSERT_TRUE(file.isErr()) << bad;
        EXPECT_NE(file.error().find("TempFile::create"), std::string::npos);
        EXPECT_NE(file.error().find("invalid prefix"), std::string::npos);
    }

    const std::vector<std::string> badSuffixes = {
        "/../x", "/tmp/x", "..", ".", "a b", "a/b", "a\\b", "a:x"};
    for (const std::string& bad : badSuffixes) {
        const Result<TempFile, std::string> file = TempFile::create("bbcore_bad", bad);
        ASSERT_TRUE(file.isErr()) << bad;
        EXPECT_NE(file.error().find("TempFile::create"), std::string::npos);
        EXPECT_NE(file.error().find("invalid suffix"), std::string::npos);
    }
}
