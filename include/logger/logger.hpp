#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace ns_2f2d
{
    enum class LogLevel : std::uint8_t
    {
        DEBUG,
        INFO,
        WARN,
        ERROR,
        FATAL
    };

    const char* logLevelToStr(LogLevel level);

    // Accepts "debug", "info", "warn", "error", "fatal" (case-insensitive)
    std::optional<LogLevel> logLevelFromStr(std::string_view str);

    /**
     * Process-wide logger. Use it through the LOG_* macros below.
     *
     * - Console: human-readable lines; DEBUG/INFO/WARN -> stdout, ERROR/FATAL -> stderr.
     * - File:    JSON Lines (one JSON object per line) in <dir>/log_YYYY_MM_DD_HH_MM_SS.jsonl,
     *            with <dir>/latest.jsonl pointing at the newest file (where symlinks work).
     * - Every line is flushed to the OS immediately, so nothing is lost if the game crashes.
     * - Thread-safe.
     * - Usable before init() (console only, INFO level).
     */
    class Logger
    {
        public:

            static Logger& get();

            Logger(const Logger&) = delete;
            Logger& operator=(const Logger&) = delete;

            /**
             * Sets the minimum level and opens the log file.
             * The F2D_LOG_LEVEL environment variable, if set, overrides min_level.
             * Returns false if file logging was requested but could not be set up
             * (logging then continues on the console only).
             */
            bool init(LogLevel min_level = LogLevel::INFO, bool file_logging = true,
                      const std::filesystem::path& dir = "log", std::size_t max_log_files = 20);

            // Flushes and closes the log file. Safe to call more than once.
            void shutdown();

            void setLevel(LogLevel level);
            LogLevel level() const;

            bool enabled(LogLevel level) const
            {
                return level >= min_level.load(std::memory_order_relaxed);
            }

            void write(LogLevel level, std::string_view message, const char* file, int line, const char* func);

            void flush();

            // Path of the current log file, empty if file logging is off
            std::filesystem::path logFilePath() const;

            /**
             * Installs handlers for crashes and uncaught exceptions:
             * SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT (with a backtrace on Linux/macOS)
             * and std::terminate. The crash report goes to stderr and to the log file.
             */
            static void installCrashHandlers();

            // LOG_FATAL ends up here: flushes everything and aborts
            [[noreturn]] void fatalAbort();

        private:

            Logger() = default;
            ~Logger();

            std::atomic<LogLevel> min_level{LogLevel::INFO};
            mutable std::mutex mutex;
            std::FILE* log_file = nullptr;
            std::filesystem::path log_file_path;
            bool console_color_out = false;
            bool console_color_err = false;
    };
} // namespace ns_2f2d

// ---------------------------------------------------------------------------
// Logging macros. The argument is a stream expression:
//     LOG_INFO("Window created: " << width << "x" << height);
// When a level is filtered out, the expression is never evaluated.
// ---------------------------------------------------------------------------
#define F2D_LOG(level, expr)                                                                        \
    do                                                                                              \
    {                                                                                               \
        if (::ns_2f2d::Logger::get().enabled(level))                                                \
        {                                                                                           \
            std::ostringstream f2d_log_ss_;                                                         \
            f2d_log_ss_ << expr;                                                                    \
            ::ns_2f2d::Logger::get().write(level, f2d_log_ss_.str(), __FILE__, __LINE__, __func__); \
        }                                                                                           \
    } while (0)

#define LOG_DEBUG(expr) F2D_LOG(::ns_2f2d::LogLevel::DEBUG, expr)
#define LOG_INFO(expr) F2D_LOG(::ns_2f2d::LogLevel::INFO, expr)
#define LOG_WARN(expr) F2D_LOG(::ns_2f2d::LogLevel::WARN, expr)
#define LOG_ERROR(expr) F2D_LOG(::ns_2f2d::LogLevel::ERROR, expr)

// Logs, flushes and aborts. Use it for unrecoverable states.
#define LOG_FATAL(expr)                            \
    do                                             \
    {                                              \
        F2D_LOG(::ns_2f2d::LogLevel::FATAL, expr); \
        ::ns_2f2d::Logger::get().fatalAbort();     \
    } while (0)

// Like assert(), but logged, kept in release builds, and with a message
#define F2D_ASSERT(cond, expr)                                            \
    do                                                                    \
    {                                                                     \
        if (!(cond)) LOG_FATAL("Assertion failed: (" #cond ") " << expr); \
    } while (0)
