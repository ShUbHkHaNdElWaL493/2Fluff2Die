#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace ns_2f2d
{
    /**
     * Detects edits to the *.json files under some folders, for hot reload in dev builds.
     * Polling with std::filesystem keeps it identical on Linux, Windows and macOS (no
     * OS-specific watcher, no SDL). The caller passes the time, so tests are deterministic:
     *
     *     watcher.addFolder(root / "archetypes");
     *     if (watcher.poll(seconds_now)) { catalog.load(root, errors); }
     *
     * The first poll after addFolder only records the current state and returns false.
     * Later polls rescan at most once per interval and return true once for each batch of
     * changes (a file added, removed, or whose size or modification time changed).
     * A missing folder counts as empty, not as an error.
     */
    class FileWatcher
    {
        public:

            explicit FileWatcher(double interval_seconds = 0.5) : interval(interval_seconds) {}

            void addFolder(std::filesystem::path folder);

            bool poll(double now_seconds);

        private:

            struct Stamp
            {
                    std::uintmax_t size = 0;
                    std::filesystem::file_time_type modified;

                    bool operator==(const Stamp& other) const
                    {
                        return size == other.size && modified == other.modified;
                    }
            };

            using Snapshot = std::map<std::string, Stamp>;

            Snapshot scan() const;

            double interval;
            double last_scan = 0.0;
            bool primed = false;
            std::vector<std::filesystem::path> folders;
            Snapshot known;
    };
} // namespace ns_2f2d
