#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

#include "core/config.hpp"

using ns_2f2d::Config;

namespace
{
    void removeAllQuietly(const std::filesystem::path& path)
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
} // namespace

TEST(ConfigTest, ParsesKeysSectionsCommentsAndQuotes)
{
    Config config;
    const bool ok = config.loadString(R"(
# top-level comment
; also a comment
vsync = true
log_level = debug   # trailing comment

[window]
width  = 1280
height=720
title = "2Fluff2Die # Roost"   ; quoted '#' kept
scale = 1.5

[ audio ]
volume = 0.8
)");
    EXPECT_TRUE(ok);
    EXPECT_TRUE(config.getBool("vsync", false));
    EXPECT_EQ(config.getString("log_level", ""), "debug");
    EXPECT_EQ(config.getInt("window.width", 0), 1280);
    EXPECT_EQ(config.getInt("window.height", 0), 720);
    EXPECT_EQ(config.getString("window.title", ""), "2Fluff2Die # Roost");
    EXPECT_NEAR(config.getFloat("window.scale", 0.0F), 1.5F, 1e-6);
    EXPECT_NEAR(config.getFloat("audio.volume", 0.0F), 0.8F, 1e-6);
    EXPECT_EQ(config.size(), 7);
}

TEST(ConfigTest, SkipsBadLinesAndKeepsGoodOnes)
{
    Config config;
    const bool ok = config.loadString("good = 1\n"
                                      "no equals sign\n"
                                      "[broken section\n"
                                      "bad key! = 3\n"
                                      "quote = \"unterminated\n"
                                      "also_good = 2\n",
                                      "test.cfg");
    EXPECT_FALSE(ok);
    EXPECT_EQ(config.getInt("good", 0), 1);
    EXPECT_EQ(config.getInt("also_good", 0), 2);
    EXPECT_EQ(config.size(), 2);
}

TEST(ConfigTest, GettersFallBackOnMissingKeysAndBadValues)
{
    Config config;
    config.set("count", "12abc");
    config.set("ratio", "fast");
    config.set("flag", "maybe");
    config.set("yes_flag", "YES");
    config.set("off_flag", "off");
    config.set("negative", "-42");

    EXPECT_EQ(config.getInt("missing", 7), 7);
    EXPECT_EQ(config.getInt("count", 3), 3);
    EXPECT_NEAR(config.getFloat("ratio", 0.5F), 0.5F, 1e-6);
    EXPECT_TRUE(config.getBool("flag", true));
    EXPECT_TRUE(config.getBool("yes_flag", false));
    EXPECT_FALSE(config.getBool("off_flag", true));
    EXPECT_EQ(config.getInt("negative", 0), -42);
    EXPECT_EQ(config.getString("missing", "x"), "x");
    EXPECT_FALSE(config.has("missing"));
    EXPECT_TRUE(config.has("count"));
}

TEST(ConfigTest, CommandLineArgumentsOverrideFile)
{
    const auto dir = std::filesystem::temp_directory_path() / "f2d_config_test";
    removeAllQuietly(dir);
    std::filesystem::create_directories(dir);
    const auto path = dir / "engine.cfg";
    {
        std::ofstream out(path);
        out << "[window]\nwidth = 1280\nfullscreen = false\n";
    }

    Config config;
    EXPECT_TRUE(config.loadFile(path));
    EXPECT_FALSE(config.loadFile(dir / "missing.cfg"));

    const char* argv[] = {"2Fluff2Die", "--window.width=1920", "--window.fullscreen", "stray", "--=x", "--"};
    config.applyArgs(static_cast<int>(std::size(argv)), argv);

    EXPECT_EQ(config.getInt("window.width", 0), 1920);
    EXPECT_TRUE(config.getBool("window.fullscreen", false));
    EXPECT_EQ(config.size(), 2);

    removeAllQuietly(dir);
}
