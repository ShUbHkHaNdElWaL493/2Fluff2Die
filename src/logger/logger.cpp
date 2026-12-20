#include "logger/logger.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <system_error>
#include <vector>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #define NOMINMAX
    #define NOGDI // wingdi.h defines ERROR, which would clash with LogLevel::ERROR
    #include <io.h>
    #include <windows.h>
    #define F2D_ISATTY(fd) _isatty(fd)
    #define F2D_FILENO(f) _fileno(f)
#else
    #include <fcntl.h>
    #include <unistd.h>
    #define F2D_ISATTY(fd) isatty(fd)
    #define F2D_FILENO(f) fileno(f)
    #if defined(__GLIBC__) || defined(__APPLE__)
        #include <execinfo.h>
        #define F2D_HAS_BACKTRACE 1
    #endif
#endif

#ifndef F2D_VERSION
    #define F2D_VERSION "unknown"
#endif

namespace ns_2f2d
{
    namespace
    {
        // File descriptor of the open log file, for the crash handler (-1 = none)
        std::atomic<int> g_crash_log_fd{-1};
        // Where the crash handler writes the backtrace: <log file>.crash.txt ("" = stderr only)
        char g_crash_txt_path[1024] = "";

        struct Timestamp
        {
                char text[32]; // "2026-12-19 14:03:22.481"
        };

        std::tm localTime(std::time_t t)
        {
            std::tm tm_buf{};
#if defined(_WIN32)
            localtime_s(&tm_buf, &t);
#else
            localtime_r(&t, &tm_buf);
#endif
            return tm_buf;
        }

        Timestamp makeTimestamp()
        {
            using namespace std::chrono;
            const auto now = system_clock::now();
            const auto ms = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
            const std::tm tm_buf = localTime(system_clock::to_time_t(now));

            Timestamp ts{};
            const std::size_t len = std::strftime(ts.text, sizeof(ts.text), "%Y-%m-%d %H:%M:%S", &tm_buf);
            std::snprintf(ts.text + len, sizeof(ts.text) - len, ".%03d", static_cast<int>(ms));
            return ts;
        }

        // "/home/me/2fluff2die/src/physics/ground.cpp" -> "ground.cpp"
        const char* baseName(const char* path)
        {
            if (path == nullptr) return "?";
            const char* base = path;
            for (const char* p = path; *p != '\0'; ++p)
            {
                if (*p == '/' || *p == '\\') base = p + 1;
            }
            return base;
        }

        void appendJsonEscaped(std::string& out, std::string_view in)
        {
            for (const char c : in)
            {
                switch (c)
                {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    case '\b': out += "\\b"; break;
                    case '\f': out += "\\f"; break;
                    default:
                        if (static_cast<unsigned char>(c) < 0x20)
                        {
                            char buf[8];
                            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                            out += buf;
                        }
                        else
                        {
                            out += c;
                        }
                }
            }
        }

        const char* levelColor(LogLevel level)
        {
            switch (level)
            {
                case LogLevel::DEBUG: return "\x1b[90m";      // grey
                case LogLevel::INFO: return "\x1b[0m";        // default
                case LogLevel::WARN: return "\x1b[33m";       // yellow
                case LogLevel::ERROR: return "\x1b[31m";      // red
                case LogLevel::FATAL: return "\x1b[1;41;97m"; // white on red
            }
            return "\x1b[0m";
        }

        bool colorSupported(std::FILE* stream)
        {
            if (std::getenv("NO_COLOR") != nullptr) return false;
            if (!F2D_ISATTY(F2D_FILENO(stream))) return false;
#if defined(_WIN32)
            // Enable ANSI escape sequences on Windows 10+ consoles
            HANDLE h = GetStdHandle(stream == stderr ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
            DWORD mode = 0;
            if (h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode)) return false;
            return SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
            return true;
#endif
        }

        // Keeps the newest (max_files - 1) old logs, so with the new file there are at most max_files
        void pruneOldLogs(const std::filesystem::path& dir, std::size_t max_files)
        {
            if (max_files == 0) return;
            std::error_code ec;
            std::vector<std::filesystem::path> logs;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
            {
                const std::string name = entry.path().filename().string();
                if (entry.is_regular_file(ec) && name.rfind("log_", 0) == 0 && entry.path().extension() == ".jsonl")
                {
                    logs.push_back(entry.path());
                }
            }
            if (logs.size() < max_files) return;
            // Names embed the timestamp, so lexical order is chronological order
            std::sort(logs.begin(), logs.end());
            const std::size_t to_remove = logs.size() - (max_files - 1);
            for (std::size_t i = 0; i < to_remove; ++i)
                std::filesystem::remove(logs[i], ec);
        }
    } // namespace

    const char* logLevelToStr(LogLevel level)
    {
        switch (level)
        {
            case LogLevel::DEBUG: return "DEBUG";
            case LogLevel::INFO: return "INFO";
            case LogLevel::WARN: return "WARN";
            case LogLevel::ERROR: return "ERROR";
            case LogLevel::FATAL: return "FATAL";
        }
        return "UNKNOWN";
    }

    std::optional<LogLevel> logLevelFromStr(std::string_view str)
    {
        std::string lower(str);
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == "debug") return LogLevel::DEBUG;
        if (lower == "info") return LogLevel::INFO;
        if (lower == "warn" || lower == "warning") return LogLevel::WARN;
        if (lower == "error") return LogLevel::ERROR;
        if (lower == "fatal") return LogLevel::FATAL;
        return std::nullopt;
    }

    Logger& Logger::get()
    {
        static Logger instance;
        return instance;
    }

    Logger::~Logger()
    {
        shutdown();
    }

    bool Logger::init(LogLevel level, bool file_logging, const std::filesystem::path& dir, std::size_t max_log_files)
    {
        bool env_level_invalid = false;
        if (const char* env = std::getenv("F2D_LOG_LEVEL"))
        {
            if (const auto parsed = logLevelFromStr(env))
                level = *parsed;
            else
                env_level_invalid = true;
        }
        setLevel(level);

        std::string file_error;
        {
            std::lock_guard<std::mutex> lock(mutex);

            console_color_out = colorSupported(stdout);
            console_color_err = colorSupported(stderr);

            if (log_file != nullptr)
            {
                g_crash_log_fd.store(-1);
                g_crash_txt_path[0] = '\0';
                std::fclose(log_file);
                log_file = nullptr;
                log_file_path.clear();
            }

            if (file_logging)
            {
                std::error_code ec;
                std::filesystem::create_directories(dir, ec);
                if (ec)
                {
                    file_error = "cannot create log directory '" + dir.string() + "': " + ec.message();
                }
                else
                {
                    pruneOldLogs(dir, max_log_files);

                    const std::tm tm_buf = localTime(std::time(nullptr));
                    char name[64];
                    std::strftime(name, sizeof(name), "log_%Y_%m_%d_%H_%M_%S.jsonl", &tm_buf);
                    const std::filesystem::path path = dir / name;

                    // Append: two runs in the same second share one file instead of erasing it
                    log_file = std::fopen(path.string().c_str(), "a");
                    if (log_file == nullptr)
                    {
                        file_error = "cannot open log file '" + path.string() + "': " + std::strerror(errno);
                    }
                    else
                    {
                        log_file_path = path;
                        g_crash_log_fd.store(F2D_FILENO(log_file));
                        std::snprintf(g_crash_txt_path, sizeof(g_crash_txt_path), "%s",
                                      (dir / (path.stem().string() + ".crash.txt")).string().c_str());

                        // latest.jsonl -> newest log (best effort; needs privileges on Windows)
                        const std::filesystem::path latest = dir / "latest.jsonl";
                        std::filesystem::remove(latest, ec);
                        std::filesystem::create_symlink(name, latest, ec);
                    }
                }
            }
        }

#if defined(F2D_DEBUG)
        constexpr const char* BUILD_TYPE = "debug";
#else
        constexpr const char* BUILD_TYPE = "release";
#endif
        LOG_INFO("2Fluff2Die v" << F2D_VERSION << " (" << BUILD_TYPE << " build), log level "
                                << logLevelToStr(this->level()));

        if (env_level_invalid)
        {
            LOG_WARN("Ignoring invalid F2D_LOG_LEVEL='" << std::getenv("F2D_LOG_LEVEL")
                                                        << "' (expected debug|info|warn|error|fatal)");
        }

        if (!file_error.empty())
        {
            LOG_WARN("File logging disabled, " << file_error);
            return false;
        }
        if (!log_file_path.empty()) LOG_INFO("Logging to " << log_file_path.string());
        return true;
    }

    void Logger::shutdown()
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::fflush(stdout);
        std::fflush(stderr);
        if (log_file != nullptr)
        {
            g_crash_log_fd.store(-1);
            g_crash_txt_path[0] = '\0';
            std::fclose(log_file);
            log_file = nullptr;
            log_file_path.clear();
        }
    }

    void Logger::setLevel(LogLevel level)
    {
        min_level.store(level, std::memory_order_relaxed);
    }

    LogLevel Logger::level() const
    {
        return min_level.load(std::memory_order_relaxed);
    }

    std::filesystem::path Logger::logFilePath() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return log_file_path;
    }

    void Logger::write(LogLevel level, std::string_view message, const char* file, int line, const char* func)
    {
        if (!enabled(level)) return;

        const Timestamp ts = makeTimestamp();
        const char* file_name = baseName(file);
        const bool to_stderr = level >= LogLevel::ERROR;

        // Format outside the lock
        char prefix[160];
        std::snprintf(prefix, sizeof(prefix), "[%s] [%-5s] %s:%d | ", ts.text, logLevelToStr(level), file_name, line);

        std::string json;
        json.reserve(message.size() + 128);
        json += "{\"ts\":\"";
        json += ts.text;
        json += "\",\"level\":\"";
        json += logLevelToStr(level);
        json += "\",\"file\":\"";
        appendJsonEscaped(json, file_name);
        json += "\",\"line\":";
        json += std::to_string(line);
        json += ",\"func\":\"";
        appendJsonEscaped(json, func != nullptr ? func : "?");
        json += "\",\"msg\":\"";
        appendJsonEscaped(json, message);
        json += "\"}\n";

        std::lock_guard<std::mutex> lock(mutex);

        std::FILE* out = to_stderr ? stderr : stdout;
        const bool color = to_stderr ? console_color_err : console_color_out;
        if (to_stderr) std::fflush(stdout); // keep stdout/stderr lines in order
        if (color) std::fputs(levelColor(level), out);
        std::fputs(prefix, out);
        std::fwrite(message.data(), 1, message.size(), out);
        if (color) std::fputs("\x1b[0m", out);
        std::fputc('\n', out);
        std::fflush(out);

        if (log_file != nullptr)
        {
            std::fwrite(json.data(), 1, json.size(), log_file);
            // Hand every line to the OS: it survives a crash of the game
            std::fflush(log_file);
        }
    }

    void Logger::flush()
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::fflush(stdout);
        std::fflush(stderr);
        if (log_file != nullptr) std::fflush(log_file);
    }

    void Logger::fatalAbort()
    {
        flush();
        std::abort();
    }

    // -----------------------------------------------------------------------
    // Crash handling
    // -----------------------------------------------------------------------
    namespace
    {
        // Async-signal-safe write of a C string to a file descriptor (ignored if fd < 0)
        void rawWrite(int fd, const char* text)
        {
            if (fd < 0 || text == nullptr) return;
#if defined(_WIN32)
            _write(fd, text, static_cast<unsigned>(std::strlen(text)));
#else
            const ssize_t ignored = ::write(fd, text, std::strlen(text));
            (void)ignored;
#endif
        }

        const char* signalName(int sig)
        {
            switch (sig)
            {
                case SIGSEGV: return "SIGSEGV (invalid memory access)";
                case SIGFPE: return "SIGFPE (arithmetic error, e.g. integer division by zero)";
                case SIGILL: return "SIGILL (illegal instruction)";
                case SIGABRT: return "SIGABRT (abort: failed assert, LOG_FATAL or std::terminate)";
#if !defined(_WIN32)
                case SIGBUS: return "SIGBUS (bus error)";
#endif
                default: return "unknown signal";
            }
        }

        /**
         * Console: a red FATAL line plus the backtrace.
         * Log file: one valid JSON line (the .jsonl stays parseable) that points to
         * <log file>.crash.txt, which holds the raw backtrace.
         */
        void writeCrashReport(const char* what)
        {
            constexpr int ERR_FD = 2;
            const int log_fd = g_crash_log_fd.load();

            // what is a fixed message with no characters that need JSON escaping
            rawWrite(log_fd, "{\"ts\":\"crash\",\"level\":\"FATAL\",\"file\":\"\",\"line\":0,\"func\":\"\",\"msg\":\"");
            rawWrite(log_fd, what);
#if defined(F2D_HAS_BACKTRACE)
            if (g_crash_txt_path[0] != '\0')
            {
                rawWrite(log_fd, ". Backtrace in ");
                rawWrite(log_fd, g_crash_txt_path);
            }
#endif
            rawWrite(log_fd, "\"}\n");

            rawWrite(ERR_FD, "\n[CRASH] [FATAL] ");
            rawWrite(ERR_FD, what);
            rawWrite(ERR_FD, "\n");

#if defined(F2D_HAS_BACKTRACE)
            void* frames[64];
            const int count = backtrace(frames, 64);

            // Crash file first: it must survive even if the console is gone (closed pipe)
            if (g_crash_txt_path[0] != '\0')
            {
                const int fd = ::open(g_crash_txt_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
                if (fd >= 0)
                {
                    rawWrite(fd, what);
                    rawWrite(fd, "\n");
                    backtrace_symbols_fd(frames, count, fd);
                    ::close(fd);
                }
            }

            rawWrite(ERR_FD, "--- backtrace (resolve with: addr2line -f -C -e <binary> <offset>) ---\n");
            backtrace_symbols_fd(frames, count, ERR_FD);
            rawWrite(ERR_FD, "--- end of backtrace ---\n");
#endif
        }

#if !defined(_WIN32)
        constexpr int CRASH_SIGNALS[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
        struct sigaction g_previous_actions[sizeof(CRASH_SIGNALS) / sizeof(int)];
        std::atomic<bool> g_in_crash_handler{false};

        void posixCrashHandler(int sig, siginfo_t* info, void*)
        {
            // A crash inside the handler itself: give up straight away
            if (g_in_crash_handler.exchange(true))
            {
                signal(sig, SIG_DFL);
                raise(sig);
                return;
            }

            writeCrashReport(signalName(sig));

            // Restore the previous handler (default, or the sanitizer's) and let it run
            for (std::size_t i = 0; i < sizeof(CRASH_SIGNALS) / sizeof(int); ++i)
            {
                if (CRASH_SIGNALS[i] == sig) sigaction(sig, &g_previous_actions[i], nullptr);
            }
            // Signals sent by raise/kill/abort have to be raised again. A hardware fault
            // re-executes the faulting instruction on return and hits the restored handler.
            if (info == nullptr || info->si_code <= 0) raise(sig);
        }
#else
        LONG WINAPI windowsCrashFilter(EXCEPTION_POINTERS* info)
        {
            static char buf[96];
            std::snprintf(buf, sizeof(buf), "Unhandled SEH exception, code 0x%08lx",
                          static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode));
            writeCrashReport(buf);
            return EXCEPTION_CONTINUE_SEARCH;
        }

        void windowsAbortHandler(int sig)
        {
            writeCrashReport(signalName(sig));
        }
#endif

        void terminateHandler()
        {
            std::string what = "std::terminate called without an active exception";
            if (const std::exception_ptr eptr = std::current_exception())
            {
                try
                {
                    std::rethrow_exception(eptr);
                }
                catch (const std::exception& e)
                {
                    what = std::string("Uncaught exception: ") + e.what();
                }
                catch (...)
                {
                    what = "Uncaught exception of unknown type";
                }
            }
            Logger::get().write(LogLevel::FATAL, what, __FILE__, __LINE__, __func__);
            Logger::get().flush();
            std::abort();
        }
    } // namespace

    void Logger::installCrashHandlers()
    {
        std::set_terminate(terminateHandler);

#if !defined(_WIN32)
    #if defined(F2D_HAS_BACKTRACE)
        // The first backtrace() call may allocate (loads libgcc), so do it now, not mid-crash
        void* warmup[1];
        backtrace(warmup, 1);
    #endif

        // A separate stack lets us report stack overflows too
        static char alt_stack[64 * 1024];
        stack_t ss{};
        ss.ss_sp = alt_stack;
        ss.ss_size = sizeof(alt_stack);
        sigaltstack(&ss, nullptr);

        for (std::size_t i = 0; i < sizeof(CRASH_SIGNALS) / sizeof(int); ++i)
        {
            struct sigaction action
            {
            };
            action.sa_sigaction = posixCrashHandler;
            action.sa_flags = SA_SIGINFO | SA_ONSTACK;
            sigemptyset(&action.sa_mask);
            sigaction(CRASH_SIGNALS[i], &action, &g_previous_actions[i]);
        }
#else
        SetUnhandledExceptionFilter(windowsCrashFilter);
        std::signal(SIGABRT, windowsAbortHandler);
#endif

        LOG_DEBUG("Crash handlers installed");
    }
} // namespace ns_2f2d
