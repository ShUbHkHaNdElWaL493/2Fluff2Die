#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "logger/logger.hpp"

using ns_2f2d::Logger;
using ns_2f2d::LogLevel;

namespace
{
    std::string readFile(const std::filesystem::path& path)
    {
        std::ifstream in(path);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    // Cleanup must never throw: a leftover temp file is not a test failure
    void removeAllQuietly(const std::filesystem::path& path)
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
} // namespace

TEST_CASE("logLevelFromStr parses names case-insensitively")
{
    CHECK(ns_2f2d::logLevelFromStr("debug") == LogLevel::Debug);
    CHECK(ns_2f2d::logLevelFromStr("INFO") == LogLevel::Info);
    CHECK(ns_2f2d::logLevelFromStr("Warning") == LogLevel::Warn);
    CHECK(ns_2f2d::logLevelFromStr("error") == LogLevel::Error);
    CHECK(ns_2f2d::logLevelFromStr("fatal") == LogLevel::Fatal);
    CHECK_FALSE(ns_2f2d::logLevelFromStr("verbose").has_value());
}

TEST_CASE("level filtering")
{
    Logger& logger = Logger::get();
    logger.setLevel(LogLevel::Warn);
    CHECK_FALSE(logger.enabled(LogLevel::Debug));
    CHECK_FALSE(logger.enabled(LogLevel::Info));
    CHECK(logger.enabled(LogLevel::Warn));
    CHECK(logger.enabled(LogLevel::Fatal));

    // A filtered-out macro must not evaluate its arguments
    int evaluated = 0;
    LOG_DEBUG("side effect " << ++evaluated);
    CHECK(evaluated == 0);
}

TEST_CASE("file logging writes escaped JSON Lines")
{
    const auto dir = std::filesystem::temp_directory_path() / "f2d_logger_test";
    removeAllQuietly(dir);

    Logger& logger = Logger::get();
    REQUIRE(logger.init(LogLevel::Debug, true, dir));
    const auto path = logger.logFilePath();
    REQUIRE(std::filesystem::exists(path));

    LOG_WARN("quote \" backslash \\ newline\n tab\t done");
    logger.shutdown();

    const std::string text = readFile(path);
    CHECK(text.find(R"("level":"WARN")") != std::string::npos);
    CHECK(text.find(R"("file":"logger_test.cpp")") != std::string::npos);
    CHECK(text.find(R"(quote \" backslash \\ newline\n tab\t done)") != std::string::npos);

    // Every line is one JSON object. The stream is scoped so the file is closed before
    // the cleanup: Windows cannot delete a file that is still open.
    {
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);)
        {
            CHECK(line.front() == '{');
            CHECK(line.back() == '}');
        }
    }

    removeAllQuietly(dir);
}

TEST_CASE("unusable log directory falls back to console")
{
    // A regular file where the directory should be: create_directories must fail
    const auto blocker = std::filesystem::temp_directory_path() / "f2d_logger_blocker";
    std::ofstream(blocker) << "x";

    Logger& logger = Logger::get();
    CHECK_FALSE(logger.init(LogLevel::Info, true, blocker / "log"));
    CHECK(logger.logFilePath().empty());
    LOG_INFO("still works on the console");
    logger.shutdown();

    removeAllQuietly(blocker);
}
