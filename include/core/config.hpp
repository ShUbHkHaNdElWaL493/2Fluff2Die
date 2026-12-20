#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace ns_2f2d
{
    /**
     * Engine settings (window size, vsync, log level, ...) from a simple text file plus
     * command-line overrides. Game data does not belong here; it comes from JSON (data module).
     *
     * File format:
     *     # comment            ; also a comment
     *     [window]             <- section: following keys become window.<key>
     *     width = 1280
     *     title = "2Fluff2Die" # quotes keep spaces and '#'
     *
     * Command line: --window.width=1920, or --fullscreen (same as --fullscreen=true).
     * Later sources override earlier ones, so load the file first, then apply the arguments.
     * Problems are logged as warnings and the bad entry is skipped; getters fall back to
     * their default when a key is missing or its value does not parse.
     */
    class Config
    {
        public:

            // Returns false if the file is missing or unreadable (the config is left as it was)
            bool loadFile(const std::filesystem::path& path);

            // Parses text in the file format; source names it in warnings. Returns false if any line was bad.
            bool loadString(std::string_view text, std::string_view source = "<string>");

            // Applies --key=value arguments; argv[0] and other arguments are ignored
            void applyArgs(int argc, const char* const* argv);

            void set(const std::string& key, const std::string& value);

            bool has(const std::string& key) const;

            int getInt(const std::string& key, int fallback) const;
            float getFloat(const std::string& key, float fallback) const;
            bool getBool(const std::string& key, bool fallback) const;
            std::string getString(const std::string& key, const std::string& fallback) const;

            std::size_t size() const;

        private:

            struct Entry
            {
                    std::string value;
                    std::string origin; // "config.ini:12" or "command line", for warnings
            };

            const Entry* find(const std::string& key) const;

            std::map<std::string, Entry> entries;
    };
} // namespace ns_2f2d
