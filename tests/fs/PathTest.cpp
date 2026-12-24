#include "bbcore/fs/Path.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace bbcore;
using namespace bbcore::fs;

namespace {

// relativeTo() must succeed for these cases; assert before touching value() so
// a failure is a clean test failure rather than UB under NDEBUG.
std::string Rel(const char* path, const char* base) {
    const Result<Path, std::string> result = Path(path).relativeTo(Path(base));
    EXPECT_TRUE(result.isOk()) << result.error();
    return result.isOk() ? result.value().asPosix() : std::string();
}

}  // namespace

TEST(PathTest, DefaultAndNormalization) {
    EXPECT_EQ(Path().asPosix(), ".");
    EXPECT_EQ(Path("").asPosix(), ".");
    EXPECT_EQ(Path(".").asPosix(), ".");
    EXPECT_EQ(Path("./a/./b/").asPosix(), "a/b");
    EXPECT_EQ(Path("a//b///c").asPosix(), "a/b/c");
    EXPECT_EQ(Path("///usr//local").asPosix(), "/usr/local");
}

TEST(PathTest, PosixBasics) {
    const Path path("/usr/local/bin/python3.12");
    EXPECT_TRUE(path.isAbsolute());
    EXPECT_FALSE(path.isRelative());
    EXPECT_EQ(path.asPosix(), "/usr/local/bin/python3.12");
    EXPECT_EQ(path.name(), "python3.12");
    EXPECT_EQ(path.stem(), "python3");
    EXPECT_EQ(path.suffix(), ".12");
    EXPECT_EQ(path.suffixes(), (std::vector<std::string>{".12"}));
    EXPECT_EQ(path.parent().asPosix(), "/usr/local/bin");
    EXPECT_EQ(path.parents(),
              (std::vector<Path>{Path("/usr/local/bin"), Path("/usr/local"), Path("/usr"),
                                 Path("/")}));

    const Path root("/");
    EXPECT_TRUE(root.isAbsolute());
    EXPECT_EQ(root.name(), "");
    EXPECT_EQ(root.parent().asPosix(), "/");
    EXPECT_TRUE(root.parents().empty());
    EXPECT_EQ((root / "a").asPosix(), "/a");

    const Path relative("a/b");
    EXPECT_TRUE(relative.isRelative());
    EXPECT_FALSE(relative.isAbsolute());
    EXPECT_EQ(relative.parent().asPosix(), "a");
    EXPECT_EQ(relative.parents(), (std::vector<Path>{Path("a"), Path(".")}));

    const Path single("a");
    EXPECT_EQ(single.parent().asPosix(), ".");
    EXPECT_EQ(single.parents(), (std::vector<Path>{Path(".")}));

    EXPECT_TRUE(Path(".").parents().empty());
    EXPECT_EQ(Path(".").name(), "");
}

TEST(PathTest, WindowsDrivePaths) {
    const Path path("C:\\Users\\张三\\Documents\\报告.tar.gz");
    EXPECT_TRUE(path.isAbsolute());
    EXPECT_FALSE(path.isRelative());
    EXPECT_EQ(path.asPosix(), "C:/Users/张三/Documents/报告.tar.gz");
    EXPECT_EQ(path.name(), "报告.tar.gz");
    EXPECT_EQ(path.stem(), "报告.tar");
    EXPECT_EQ(path.suffix(), ".gz");
    EXPECT_EQ(path.suffixes(), (std::vector<std::string>{".tar", ".gz"}));
    EXPECT_EQ(path.parent().asPosix(), "C:/Users/张三/Documents");
    EXPECT_EQ(path.parents(),
              (std::vector<Path>{Path("C:/Users/张三/Documents"), Path("C:/Users/张三"),
                                 Path("C:/Users"), Path("C:/")}));

    const Path driveRoot("C:/");
    EXPECT_TRUE(driveRoot.isAbsolute());
    EXPECT_EQ(driveRoot.parent().asPosix(), "C:/");
    EXPECT_EQ(driveRoot.name(), "");
    EXPECT_TRUE(driveRoot.parents().empty());

    const Path driveOnly("C:");
    EXPECT_TRUE(driveOnly.isRelative());
    EXPECT_EQ(driveOnly.asPosix(), "C:");
    EXPECT_EQ(driveOnly.parent().asPosix(), "C:");
    EXPECT_EQ(driveOnly.name(), "");

    const Path driveRelative("C:foo/bar");
    EXPECT_TRUE(driveRelative.isRelative());
    EXPECT_EQ(driveRelative.name(), "bar");
    EXPECT_EQ(driveRelative.parent().asPosix(), "C:foo");
    EXPECT_EQ(driveRelative.parents(), (std::vector<Path>{Path("C:foo"), Path("C:")}));
}

TEST(PathTest, UncPaths) {
    const Path unc("\\\\server\\share\\dir\\file.txt");
    EXPECT_TRUE(unc.isAbsolute());
    EXPECT_EQ(unc.asPosix(), "//server/share/dir/file.txt");
    EXPECT_EQ(unc.name(), "file.txt");
    EXPECT_EQ(unc.parent().asPosix(), "//server/share/dir");
    EXPECT_EQ(unc.parents(), (std::vector<Path>{Path("//server/share/dir"),
                                                Path("//server/share")}));

    const Path shareRoot("//server/share");
    EXPECT_TRUE(shareRoot.isAbsolute());
    EXPECT_EQ(shareRoot.parent().asPosix(), "//server/share");
    EXPECT_EQ(shareRoot.name(), "");
    EXPECT_TRUE(shareRoot.parents().empty());
    EXPECT_EQ((shareRoot / "sub").asPosix(), "//server/share/sub");
}

TEST(PathTest, JoinAndOperatorSlash) {
    EXPECT_EQ((Path("a") / "b").asPosix(), "a/b");
    EXPECT_EQ((Path("a") / "b" / "c.txt").asPosix(), "a/b/c.txt");
    EXPECT_EQ((Path("a") / "b\\c").asPosix(), "a/b/c");
    EXPECT_EQ((Path("/") / "a").asPosix(), "/a");
    EXPECT_EQ((Path(".") / "a").asPosix(), "a");
    EXPECT_EQ((Path("a/b") / ".").asPosix(), "a/b");
    EXPECT_EQ((Path("a") / "..").asPosix(), "a/..");

    // Absolute and UNC right-hand sides replace the left side.
    EXPECT_EQ((Path("/a/b") / "/c").asPosix(), "/c");
    EXPECT_EQ((Path("a") / "/c").asPosix(), "/c");
    EXPECT_EQ((Path("C:/a") / "/b").asPosix(), "/b");
    EXPECT_EQ((Path("a") / "//server/share/x").asPosix(), "//server/share/x");

    // Drive-aware joining.
    EXPECT_EQ((Path("C:/a") / "b").asPosix(), "C:/a/b");
    EXPECT_EQ((Path("C:/a") / "C:b").asPosix(), "C:/a/b");
    EXPECT_EQ((Path("C:/a") / "D:b").asPosix(), "D:b");
    EXPECT_EQ((Path("a") / "C:b").asPosix(), "C:b");

    const Path base("a");
    const Path joined = base.join("b");
    EXPECT_EQ(base.asPosix(), "a");
    EXPECT_EQ(joined.asPosix(), "a/b");

    Path mutablePath("a");
    mutablePath /= "b";
    mutablePath /= "c";
    EXPECT_EQ(mutablePath.asPosix(), "a/b/c");
}

TEST(PathTest, SuffixRules) {
    const Path archive("/x/y/主要文件.final.txt");
    EXPECT_EQ(archive.suffix(), ".txt");
    EXPECT_EQ(archive.stem(), "主要文件.final");
    EXPECT_EQ(archive.suffixes(), (std::vector<std::string>{".final", ".txt"}));

    const Path dotfile(".bashrc");
    EXPECT_EQ(dotfile.suffix(), "");
    EXPECT_EQ(dotfile.stem(), ".bashrc");
    EXPECT_TRUE(dotfile.suffixes().empty());

    const Path trailingDot("file.");
    EXPECT_EQ(trailingDot.suffix(), "");
    EXPECT_EQ(trailingDot.stem(), "file.");
    EXPECT_TRUE(trailingDot.suffixes().empty());

    const Path dotdot("..");
    EXPECT_EQ(dotdot.suffix(), "");
    EXPECT_EQ(dotdot.stem(), "..");
    EXPECT_TRUE(dotdot.suffixes().empty());

    const Path doubleDot("a..b");
    EXPECT_EQ(doubleDot.suffix(), ".b");
    EXPECT_EQ(doubleDot.stem(), "a.");
    EXPECT_EQ(doubleDot.suffixes(), (std::vector<std::string>{".", ".b"}));

    const Path leadingDot("..hidden");
    EXPECT_EQ(leadingDot.suffix(), ".hidden");
    EXPECT_TRUE(leadingDot.suffixes().empty());
}

TEST(PathTest, WithNameAndWithSuffix) {
    EXPECT_EQ(Path("/a/b/file.tar.gz").withName("new.txt").asPosix(), "/a/b/new.txt");
    EXPECT_EQ(Path("a/b").withName("..").asPosix(), "a/..");
    EXPECT_EQ(Path("a/b").withName("").asPosix(), "a/b");
    EXPECT_EQ(Path("a/b").withName(".").asPosix(), "a/b");
    EXPECT_EQ(Path("a/b").withName("x/y").asPosix(), "a/b");
    EXPECT_EQ(Path("a/b").withName("x\\y").asPosix(), "a/b");
    EXPECT_EQ(Path("/").withName("x").asPosix(), "/");
    EXPECT_EQ(Path(".").withName("x").asPosix(), ".");

    EXPECT_EQ(Path("/a/b/file.tar.gz").withSuffix(".xz").asPosix(), "/a/b/file.tar.xz");
    EXPECT_EQ(Path("/a/b/file.tar.gz").withSuffix("").asPosix(), "/a/b/file.tar");
    EXPECT_EQ(Path("file").withSuffix(".zip").asPosix(), "file.zip");
    EXPECT_EQ(Path(".bashrc").withSuffix(".bak").asPosix(), ".bashrc.bak");
    EXPECT_EQ(Path("a/b").withSuffix("gz").asPosix(), "a/b");
    EXPECT_EQ(Path("a/b").withSuffix(".").asPosix(), "a/b");
    EXPECT_EQ(Path("a/b").withSuffix(".x/y").asPosix(), "a/b");
    EXPECT_EQ(Path("/").withSuffix(".x").asPosix(), "/");
}

TEST(PathTest, LexicallyNormal) {
    EXPECT_EQ(Path("a/b/../c").lexicallyNormal().asPosix(), "a/c");
    EXPECT_EQ(Path("a/../..").lexicallyNormal().asPosix(), "..");
    EXPECT_EQ(Path("../../a/../b").lexicallyNormal().asPosix(), "../../b");
    EXPECT_EQ(Path("a/..").lexicallyNormal().asPosix(), ".");
    EXPECT_EQ(Path("/a/../../b").lexicallyNormal().asPosix(), "/b");
    EXPECT_EQ(Path("/../..").lexicallyNormal().asPosix(), "/");
    EXPECT_EQ(Path("C:/a/../..").lexicallyNormal().asPosix(), "C:/");
    EXPECT_EQ(Path("C:a/../b").lexicallyNormal().asPosix(), "C:b");
    EXPECT_EQ(Path("//server/share/a/../b").lexicallyNormal().asPosix(), "//server/share/b");
    EXPECT_EQ(Path("//server/share/../../..").lexicallyNormal().asPosix(), "//server/share");
    EXPECT_EQ(Path(".").lexicallyNormal().asPosix(), ".");
}

TEST(PathTest, Equality) {
    EXPECT_EQ(Path("a/./b"), Path("a/b"));
    EXPECT_EQ(Path("a\\b"), Path("a/b"));
    EXPECT_EQ(Path("a/b/"), Path("a/b"));
    EXPECT_NE(Path("a/../b"), Path("b"));
    EXPECT_NE(Path("/a"), Path("a"));
    EXPECT_NE(Path("a/b"), Path("a/c"));
}

TEST(PathTest, NativeAndPosixSeparators) {
    EXPECT_EQ(Path("a\\b/c").asPosix(), "a/b/c");

#ifdef _WIN32
    EXPECT_EQ(Path("a/b").string(), "a\\b");
    EXPECT_EQ(Path("C:/Users/张三/file.txt").string(), "C:\\Users\\张三\\file.txt");
    EXPECT_EQ(Path("\\\\server\\share\\a").string(), "\\\\server\\share\\a");
#else
    EXPECT_EQ(Path("a/b").string(), "a/b");
    EXPECT_EQ(Path("C:/Users/张三/file.txt").string(), "C:/Users/张三/file.txt");
    EXPECT_EQ(Path("\\\\server\\share\\a").string(), "//server/share/a");
#endif
}

TEST(PathTest, GlobMatching) {
    EXPECT_TRUE(globMatch("*.txt", "notes.txt"));
    EXPECT_FALSE(globMatch("*.txt", "dir/notes.txt"));
    EXPECT_TRUE(globMatch("dir/*.txt", "dir/notes.txt"));
    EXPECT_FALSE(globMatch("dir/*.txt", "dir/sub/notes.txt"));
    EXPECT_TRUE(globMatch("a?c", "abc"));
    EXPECT_FALSE(globMatch("a?c", "a/c"));
    EXPECT_TRUE(globMatch("**/*.cpp", "main.cpp"));
    EXPECT_TRUE(globMatch("**/*.cpp", "src/core/main.cpp"));
    EXPECT_TRUE(globMatch("src/**/*.cpp", "src/core/main.cpp"));
    EXPECT_TRUE(globMatch("src/**/*.cpp", "src/main.cpp"));
    EXPECT_TRUE(globMatch("src/**", "src/a/b"));
    EXPECT_TRUE(globMatch("[a-c]*.txt", "bell.txt"));
    EXPECT_FALSE(globMatch("[a-c]*.txt", "dell.txt"));
    EXPECT_TRUE(globMatch("[!a-c]*.txt", "dell.txt"));
    EXPECT_FALSE(globMatch("[!a-c]*.txt", "bell.txt"));
    EXPECT_TRUE(globMatch("file[12].dat", "file1.dat"));
    EXPECT_FALSE(globMatch("file[12].dat", "file3.dat"));
    EXPECT_TRUE(globMatch("a/b", "a\\b"));
    // `**/` is only a directory wildcard at the start of a segment.
    EXPECT_FALSE(globMatch("x**/", "x"));
    EXPECT_FALSE(globMatch("a**/b", "ab"));
    EXPECT_TRUE(globMatch("a/**/b", "a/b"));
}

TEST(PathTest, PathMatches) {
    EXPECT_TRUE(Path("src/app/main.cpp").matches("src/**/*.cpp"));
    EXPECT_TRUE(Path("main.cpp").matches("**/*.cpp"));
    EXPECT_TRUE(Path("a/b/c").matches("a/*/c"));
    EXPECT_FALSE(Path("a/b/d").matches("a/*/c"));
    EXPECT_TRUE(Path("logs/app.log").matches("logs/*.log"));
    EXPECT_TRUE(Path("a\\b\\c.txt").matches("a/**/*.txt"));
    EXPECT_FALSE(Path("a/b/c.txt").matches("a/**/*.md"));
    EXPECT_FALSE(Path("x").matches("x**/"));
}

TEST(PathTest, StringViewAndStringConstruction) {
    const std::string text = "dir/sub/file.txt";
    const StringView view(text);
    const Path fromString(text);
    const Path fromStringView(view);
    const Path fromChars("dir/sub/file.txt");
    EXPECT_EQ(fromString.asPosix(), "dir/sub/file.txt");
    EXPECT_EQ(fromStringView, fromString);
    EXPECT_EQ(fromChars, fromString);
}

TEST(PathTest, RelativeTo) {
    // Same directory and direct children.
    EXPECT_EQ(Rel("/a/b", "/a/b"), ".");
    EXPECT_EQ(Rel("/a/b/c", "/a/b"), "c");
    EXPECT_EQ(Rel("/a/b/c/d.txt", "/a"), "b/c/d.txt");
    EXPECT_EQ(Rel("/a/b", "/"), "a/b");

    // Relative bases, including the empty path.
    EXPECT_EQ(Rel("a/b/c", "a"), "b/c");
    EXPECT_EQ(Rel("a/b", "."), "a/b");
    EXPECT_EQ(Rel(".", "."), ".");

    // ".." segments are resolved lexically before the comparison.
    EXPECT_EQ(Rel("a/b/../c", "a"), "c");
    EXPECT_EQ(Rel("a/x/../y", "a/x/.."), "y");
    EXPECT_EQ(Rel("/a/b/../c", "/a"), "c");

    // Not below the base.
    EXPECT_TRUE(Path("/a/b").relativeTo("/a/b/c").isErr());
    EXPECT_TRUE(Path("/a/b").relativeTo("/x").isErr());
    EXPECT_TRUE(Path("a/b").relativeTo("a/b/c").isErr());

    // Different roots: absolute vs relative, drive letters, UNC shares.
    EXPECT_TRUE(Path("a/b").relativeTo("/a").isErr());
    EXPECT_TRUE(Path("/a/b").relativeTo("a").isErr());
    EXPECT_TRUE(Path("C:/a/b").relativeTo("D:/a").isErr());
    EXPECT_TRUE(Path("C:/a/b").relativeTo("//server/share/a").isErr());
    EXPECT_TRUE(Path("//server/share/a").relativeTo("//other/share/a").isErr());

    // Matching roots still work.
    EXPECT_EQ(Rel("C:/a/b", "C:/a"), "b");
    EXPECT_EQ(Rel("//server/share/a/b", "//server/share/a"), "b");
    EXPECT_EQ(Rel("//server/share/a", "//server/share"), "a");
}

TEST(PathTest, CommonPrefix) {
    EXPECT_EQ(Path("/a/b/c").commonPrefix(Path("/a/b/d")).asPosix(), "/a/b");
    EXPECT_EQ(Path("/a/b").commonPrefix(Path("/a/b")).asPosix(), "/a/b");
    EXPECT_EQ(Path("/a/b").commonPrefix(Path("/a/b/c")).asPosix(), "/a/b");
    EXPECT_EQ(Path("a/b").commonPrefix(Path("a/b/c")).asPosix(), "a/b");
    EXPECT_EQ(Path("C:/a/b").commonPrefix(Path("C:/a/c")).asPosix(), "C:/a");
    EXPECT_EQ(Path("//server/share/a/x").commonPrefix(Path("//server/share/a/y")).asPosix(),
              "//server/share/a");

    // No shared segment yields the empty path, even when the roots match.
    EXPECT_EQ(Path("/a/b").commonPrefix(Path("/x/y")).asPosix(), ".");
    EXPECT_EQ(Path("a/b").commonPrefix(Path("x/y")).asPosix(), ".");
    EXPECT_EQ(Path(".").commonPrefix(Path("a")).asPosix(), ".");
    EXPECT_EQ(Path("//server/share/a").commonPrefix(Path("//server/share/b")).asPosix(), ".");

    // Roots are not required to match: only the shared segments are kept.
    EXPECT_EQ(Path("/a/b").commonPrefix(Path("a/b")).asPosix(), "a/b");
    EXPECT_EQ(Path("C:/a/b").commonPrefix(Path("D:/a/b")).asPosix(), "a/b");

    // ".." segments are resolved lexically first.
    EXPECT_EQ(Path("a/b/../c").commonPrefix(Path("a/c/d")).asPosix(), "a/c");
}

TEST(PathTest, IsWithin) {
    // Self and descendants.
    EXPECT_TRUE(Path("/a/b").isWithin(Path("/a/b")));
    EXPECT_TRUE(Path("/a/b/c").isWithin(Path("/a/b")));
    EXPECT_TRUE(Path("/a/b/c").isWithin(Path("/")));
    EXPECT_TRUE(Path("a/b/c").isWithin(Path("a/b")));
    EXPECT_TRUE(Path("a/b").isWithin(Path(".")));

    // Ancestors and siblings are not within.
    EXPECT_FALSE(Path("/a").isWithin(Path("/a/b")));
    EXPECT_FALSE(Path("/a/b").isWithin(Path("/x")));
    EXPECT_FALSE(Path("/a/c").isWithin(Path("/a/b")));

    // Segment boundaries: "a/bc" is not inside "a/b".
    EXPECT_FALSE(Path("a/bc").isWithin(Path("a/b")));
    EXPECT_FALSE(Path("a/bc/d").isWithin(Path("a/b")));
    EXPECT_TRUE(Path("a/b/c").isWithin(Path("a/b")));

    // Different roots never match.
    EXPECT_FALSE(Path("/a/b").isWithin(Path("a")));
    EXPECT_FALSE(Path("a/b").isWithin(Path("/a")));
    EXPECT_FALSE(Path("C:/a/b").isWithin(Path("D:/a")));
    EXPECT_FALSE(Path("//server/share/a").isWithin(Path("//other/share/a")));
    EXPECT_TRUE(Path("C:/a/b").isWithin(Path("C:/a")));
    EXPECT_TRUE(Path("//server/share/a/b").isWithin(Path("//server/share/a")));

    // ".." segments are resolved lexically first.
    EXPECT_TRUE(Path("a/b/../c").isWithin(Path("a")));
    EXPECT_FALSE(Path("a/../b").isWithin(Path("a")));
}
