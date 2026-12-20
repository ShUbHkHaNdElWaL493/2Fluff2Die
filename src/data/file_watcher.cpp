#include "data/file_watcher.hpp"

#include <system_error>
#include <utility>

namespace ns_2f2d
{
    namespace fs = std::filesystem;

    void FileWatcher::addFolder(fs::path folder)
    {
        folders.push_back(std::move(folder));
        primed = false; // the new folder joins the baseline on the next poll
    }

    FileWatcher::Snapshot FileWatcher::scan() const
    {
        Snapshot snapshot;
        for (const fs::path& folder : folders)
        {
            std::error_code ec;
            fs::recursive_directory_iterator it(folder, ec);
            const fs::recursive_directory_iterator end;
            for (; !ec && it != end; it.increment(ec))
            {
                std::error_code file_ec;
                if (!it->is_regular_file(file_ec) || it->path().extension() != ".json") continue;
                Stamp stamp;
                stamp.size = it->file_size(file_ec);
                if (file_ec) continue;
                stamp.modified = it->last_write_time(file_ec);
                if (file_ec) continue;
                snapshot[it->path().generic_string()] = stamp;
            }
        }
        return snapshot;
    }

    bool FileWatcher::poll(double now_seconds)
    {
        if (primed && now_seconds < last_scan + interval) return false;
        last_scan = now_seconds;

        Snapshot current = scan();
        if (!primed)
        {
            known = std::move(current);
            primed = true;
            return false;
        }
        if (current == known) return false;
        known = std::move(current);
        return true;
    }
} // namespace ns_2f2d
