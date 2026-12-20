#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>

#include "data/file_watcher.hpp"
#include "test_support.hpp"

using f2d_test::TempDir;
using ns_2f2d::FileWatcher;

namespace
{
    // Moves a file's modification time to a known value, so tests do not depend on the
    // timestamp resolution of the filesystem
    void touch(const std::filesystem::path& file, int seconds_after_epoch_base)
    {
        const auto base = std::filesystem::file_time_type::clock::now();
        std::filesystem::last_write_time(file, base + std::chrono::seconds(seconds_after_epoch_base));
    }
} // namespace

TEST(FileWatcherTest, FirstPollOnlyRecordsTheBaseline)
{
    TempDir dir;
    dir.write("data/a.json", "[]");
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "data");
    EXPECT_FALSE(watcher.poll(0.0));
    EXPECT_FALSE(watcher.poll(1.0));
}

TEST(FileWatcherTest, DetectsAModifiedFileOnce)
{
    TempDir dir;
    const auto file = dir.write("data/a.json", "[]");
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "data");
    watcher.poll(0.0);

    dir.write("data/a.json", "[{}]");
    touch(file, 100);
    EXPECT_TRUE(watcher.poll(1.0));
    EXPECT_FALSE(watcher.poll(2.0)); // already reported
}

TEST(FileWatcherTest, DetectsAMtimeOnlyChange)
{
    TempDir dir;
    const auto file = dir.write("data/a.json", "[]");
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "data");
    watcher.poll(0.0);
    touch(file, 50);
    EXPECT_TRUE(watcher.poll(1.0));
}

TEST(FileWatcherTest, DetectsAddedAndRemovedFiles)
{
    TempDir dir;
    dir.write("data/a.json", "[]");
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "data");
    watcher.poll(0.0);

    const auto added = dir.write("data/sub/b.json", "[]");
    EXPECT_TRUE(watcher.poll(1.0));
    EXPECT_FALSE(watcher.poll(2.0));

    std::filesystem::remove(added);
    EXPECT_TRUE(watcher.poll(3.0));
    EXPECT_FALSE(watcher.poll(4.0));
}

TEST(FileWatcherTest, IgnoresFilesThatAreNotJson)
{
    TempDir dir;
    dir.write("data/a.json", "[]");
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "data");
    watcher.poll(0.0);
    dir.write("data/notes.txt", "hello");
    EXPECT_FALSE(watcher.poll(1.0));
}

TEST(FileWatcherTest, PollsInsideTheIntervalDoNotRescan)
{
    TempDir dir;
    const auto file = dir.write("data/a.json", "[]");
    FileWatcher watcher(1.0);
    watcher.addFolder(dir.path() / "data");
    watcher.poll(10.0);

    touch(file, 100);
    EXPECT_FALSE(watcher.poll(10.4)); // too soon: not even looked at
    EXPECT_TRUE(watcher.poll(11.0));  // the change shows up at the next scan
}

TEST(FileWatcherTest, AMissingFolderCountsAsEmptyAndCanAppearLater)
{
    TempDir dir;
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "later");
    EXPECT_FALSE(watcher.poll(0.0));
    EXPECT_FALSE(watcher.poll(1.0));
    dir.write("later/a.json", "[]");
    EXPECT_TRUE(watcher.poll(2.0));
}

TEST(FileWatcherTest, AddingAFolderRestartsTheBaseline)
{
    TempDir dir;
    dir.write("one/a.json", "[]");
    dir.write("two/b.json", "[]");
    FileWatcher watcher(0.5);
    watcher.addFolder(dir.path() / "one");
    watcher.poll(0.0);
    watcher.addFolder(dir.path() / "two");
    EXPECT_FALSE(watcher.poll(1.0)); // folder two's existing files are baseline, not changes
    dir.write("two/c.json", "[]");
    EXPECT_TRUE(watcher.poll(2.0));
}
