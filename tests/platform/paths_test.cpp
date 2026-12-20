#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <system_error>

#include "platform/paths.hpp"

using ns_2f2d::ensureDirectory;
using ns_2f2d::savePath;
using ns_2f2d::userDataDir;

TEST(PathsTest, UserDataDirExistsAndEndsWithSeparator)
{
    const std::filesystem::path dir = userDataDir();
    EXPECT_FALSE(dir.empty());
    EXPECT_TRUE(std::filesystem::is_directory(dir)) << dir.string();
    EXPECT_FALSE(dir.has_filename()) << "path should end with a separator: " << dir.string();
}

TEST(PathsTest, SavePathJoinsFileNameUnderUserDir)
{
    const std::filesystem::path path = savePath("profile.json");
    EXPECT_EQ(path.filename().string(), "profile.json");
    EXPECT_EQ(path.parent_path(), userDataDir().parent_path());
}

TEST(PathsTest, EnsureDirectoryCreatesNestedAndReportsFailure)
{
    const auto base = std::filesystem::temp_directory_path() / "f2d_paths_test";
    std::error_code ec;
    std::filesystem::remove_all(base, ec);

    EXPECT_TRUE(ensureDirectory(base / "a" / "b"));
    EXPECT_TRUE(std::filesystem::is_directory(base / "a" / "b"));
    EXPECT_TRUE(ensureDirectory(base / "a" / "b")); // already there is fine

    // A regular file where a directory is wanted must fail
    const auto blocker = base / "blocker";
    {
        std::ofstream out(blocker);
        out << "x";
    }
    EXPECT_FALSE(ensureDirectory(blocker / "sub"));

    std::filesystem::remove_all(base, ec);
}
