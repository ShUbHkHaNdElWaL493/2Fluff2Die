#include <doctest/doctest.h>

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

TEST_CASE("Config parses keys, sections, comments and quotes")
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
    CHECK(ok);
    CHECK(config.getBool("vsync", false));
    CHECK(config.getString("log_level", "") == "debug");
    CHECK(config.getInt("window.width", 0) == 1280);
    CHECK(config.getInt("window.height", 0) == 720);
    CHECK(config.getString("window.title", "") == "2Fluff2Die # Roost");
    CHECK(config.getFloat("window.scale", 0.0F) == doctest::Approx(1.5F));
    CHECK(config.getFloat("audio.volume", 0.0F) == doctest::Approx(0.8F));
    CHECK(config.size() == 7);
}

TEST_CASE("Config skips bad lines and keeps good ones")
{
    Config config;
    const bool ok = config.loadString("good = 1\n"
                                      "no equals sign\n"
                                      "[broken section\n"
                                      "bad key! = 3\n"
                                      "quote = \"unterminated\n"
                                      "also_good = 2\n",
                                      "test.cfg");
    CHECK_FALSE(ok);
    CHECK(config.getInt("good", 0) == 1);
    CHECK(config.getInt("also_good", 0) == 2);
    CHECK(config.size() == 2);
}

TEST_CASE("Config getters fall back on missing keys and bad values")
{
    Config config;
    config.set("count", "12abc");
    config.set("ratio", "fast");
    config.set("flag", "maybe");
    config.set("yes_flag", "YES");
    config.set("off_flag", "off");
    config.set("negative", "-42");

    CHECK(config.getInt("missing", 7) == 7);
    CHECK(config.getInt("count", 3) == 3);
    CHECK(config.getFloat("ratio", 0.5F) == doctest::Approx(0.5F));
    CHECK(config.getBool("flag", true));
    CHECK(config.getBool("yes_flag", false));
    CHECK_FALSE(config.getBool("off_flag", true));
    CHECK(config.getInt("negative", 0) == -42);
    CHECK(config.getString("missing", "x") == "x");
    CHECK_FALSE(config.has("missing"));
    CHECK(config.has("count"));
}

TEST_CASE("Config command-line arguments override the file")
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
    CHECK(config.loadFile(path));
    CHECK_FALSE(config.loadFile(dir / "missing.cfg"));

    const char* argv[] = {"2Fluff2Die", "--window.width=1920", "--window.fullscreen", "stray", "--=x", "--"};
    config.applyArgs(static_cast<int>(std::size(argv)), argv);

    CHECK(config.getInt("window.width", 0) == 1920);
    CHECK(config.getBool("window.fullscreen", false));
    CHECK(config.size() == 2);

    removeAllQuietly(dir);
}
