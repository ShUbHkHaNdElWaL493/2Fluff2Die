#include <gtest/gtest.h>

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

TEST(LoggerTest, LogLevelFromStrParsesNamesCaseInsensitively)
{
    EXPECT_EQ(ns_2f2d::logLevelFromStr("debug"), LogLevel::DEBUG);
    EXPECT_EQ(ns_2f2d::logLevelFromStr("INFO"), LogLevel::INFO);
    EXPECT_EQ(ns_2f2d::logLevelFromStr("Warning"), LogLevel::WARN);
    EXPECT_EQ(ns_2f2d::logLevelFromStr("error"), LogLevel::ERROR);
    EXPECT_EQ(ns_2f2d::logLevelFromStr("fatal"), LogLevel::FATAL);
    EXPECT_FALSE(ns_2f2d::logLevelFromStr("verbose").has_value());
}

TEST(LoggerTest, LevelFiltering)
{
    Logger& logger = Logger::get();
    logger.setLevel(LogLevel::WARN);
    EXPECT_FALSE(logger.enabled(LogLevel::DEBUG));
    EXPECT_FALSE(logger.enabled(LogLevel::INFO));
    EXPECT_TRUE(logger.enabled(LogLevel::WARN));
    EXPECT_TRUE(logger.enabled(LogLevel::FATAL));

    // A filtered-out macro must not evaluate its arguments
    int evaluated = 0;
    LOG_DEBUG("side effect " << ++evaluated);
    EXPECT_EQ(evaluated, 0);
}

TEST(LoggerTest, FileLoggingWritesEscapedJsonLines)
{
    const auto dir = std::filesystem::temp_directory_path() / "f2d_logger_test";
    removeAllQuietly(dir);

    Logger& logger = Logger::get();
    ASSERT_TRUE(logger.init(LogLevel::DEBUG, true, dir));
    const auto path = logger.logFilePath();
    ASSERT_TRUE(std::filesystem::exists(path));

    LOG_WARN("quote \" backslash \\ newline\n tab\t done");
    logger.shutdown();

    const std::string text = readFile(path);
    EXPECT_NE(text.find(R"("level":"WARN")"), std::string::npos);
    EXPECT_NE(text.find(R"("file":"logger_test.cpp")"), std::string::npos);
    EXPECT_NE(text.find(R"(quote \" backslash \\ newline\n tab\t done)"), std::string::npos);

    // Every line is one JSON object. The stream is scoped so the file is closed before
    // the cleanup: Windows cannot delete a file that is still open.
    {
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);)
        {
            EXPECT_EQ(line.front(), ('{'));
            EXPECT_EQ(line.back(), '}');
        }
    }

    removeAllQuietly(dir);
}

TEST(LoggerTest, UnusableLogDirectoryFallsBackToConsole)
{
    // A regular file where the directory should be: create_directories must fail
    const auto blocker = std::filesystem::temp_directory_path() / "f2d_logger_blocker";
    std::ofstream(blocker) << "x";

    Logger& logger = Logger::get();
    EXPECT_FALSE(logger.init(LogLevel::INFO, true, blocker / "log"));
    EXPECT_TRUE(logger.logFilePath().empty());
    LOG_INFO("still works on the console");
    logger.shutdown();

    removeAllQuietly(blocker);
}
