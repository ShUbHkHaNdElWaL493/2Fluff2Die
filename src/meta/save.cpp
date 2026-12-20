#include "meta/save.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

#ifdef _WIN32
    #include <io.h>
#else
    #include <unistd.h>
#endif

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        namespace fs = std::filesystem;
        using Json = nlohmann::json;

        constexpr std::uint64_t FNV_OFFSET = 14695981039346656037ULL;
        constexpr std::uint64_t FNV_PRIME = 1099511628211ULL;

        fs::path withSuffix(const fs::path& path, const char* suffix)
        {
            fs::path out = path;
            out += suffix;
            return out;
        }

        bool readInt(const Json& object, const char* key, std::int64_t min, std::int64_t& out, std::string& error)
        {
            const auto it = object.find(key);
            if (it == object.end()) return true;
            if (!it->is_number_integer())
            {
                error = std::string("'") + key + "' must be an integer";
                return false;
            }
            const std::int64_t value = it->get<std::int64_t>();
            if (value < min)
            {
                error = std::string("'") + key + "' is below " + std::to_string(min);
                return false;
            }
            out = value;
            return true;
        }

        bool readBool(const Json& object, const char* key, bool& out, std::string& error)
        {
            const auto it = object.find(key);
            if (it == object.end()) return true;
            if (!it->is_boolean())
            {
                error = std::string("'") + key + "' must be true or false";
                return false;
            }
            out = it->get<bool>();
            return true;
        }

        bool readFile(const fs::path& path, std::string& out)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file) return false;
            std::ostringstream buffer;
            buffer << file.rdbuf();
            out = buffer.str();
            return !file.bad();
        }

        // Flushes the stream's data to the disk, not just to the OS cache
        bool flushToDisk(std::FILE* file)
        {
            if (std::fflush(file) != 0) return false;
#ifdef _WIN32
            return _commit(_fileno(file)) == 0;
#else
            return fsync(fileno(file)) == 0;
#endif
        }

        bool writeFileDurably(const fs::path& path, const std::string& text)
        {
            std::FILE* file = std::fopen(path.string().c_str(), "wb");
            if (file == nullptr) return false;
            const bool wrote = std::fwrite(text.data(), 1, text.size(), file) == text.size();
            const bool flushed = wrote && flushToDisk(file);
            const bool closed = std::fclose(file) == 0;
            return wrote && flushed && closed;
        }

        // Parses, verifies and migrates one file's text. On failure `error` says why.
        bool decode(const std::string& text, const std::vector<Migration>& migrations, MetaProfile& out,
                    std::string& error)
        {
            const Json root = Json::parse(text, nullptr, false);
            if (root.is_discarded() || !root.is_object())
            {
                error = "not valid JSON";
                return false;
            }
            const auto schema_it = root.find("schema");
            const auto checksum_it = root.find("checksum");
            const auto profile_it = root.find("profile");
            if (schema_it == root.end() || !schema_it->is_number_integer() || checksum_it == root.end() ||
                !checksum_it->is_string() || profile_it == root.end() || !profile_it->is_object())
            {
                error = "missing or malformed schema, checksum or profile";
                return false;
            }
            if (checksum_it->get<std::string>() != checksumOf(*profile_it))
            {
                error = "checksum mismatch";
                return false;
            }
            int schema = schema_it->get<int>();
            if (schema > CURRENT_SCHEMA_VERSION)
            {
                error = "schema " + std::to_string(schema) + " is newer than this build understands (" +
                        std::to_string(CURRENT_SCHEMA_VERSION) + ")";
                return false;
            }
            if (schema < 0)
            {
                error = "negative schema version";
                return false;
            }
            Json payload = *profile_it;
            while (schema < CURRENT_SCHEMA_VERSION)
            {
                const auto step = std::find_if(migrations.begin(), migrations.end(),
                                               [schema](const Migration& m) { return m.from_version == schema; });
                if (step == migrations.end() || !step->step)
                {
                    error = "no migration from schema " + std::to_string(schema);
                    return false;
                }
                if (!step->step(payload))
                {
                    error = "migration from schema " + std::to_string(schema) + " failed";
                    return false;
                }
                ++schema;
            }
            return profileFromJson(payload, out, error);
        }

        enum class FileState : std::uint8_t
        {
            MISSING,
            BAD,
            GOOD
        };

        FileState tryLoad(const fs::path& path, const std::vector<Migration>& migrations, MetaProfile& out,
                          std::string& error)
        {
            std::error_code ec;
            if (!fs::exists(path, ec)) return FileState::MISSING;
            std::string text;
            if (!readFile(path, text))
            {
                error = "cannot read the file";
                return FileState::BAD;
            }
            return decode(text, migrations, out, error) ? FileState::GOOD : FileState::BAD;
        }
    } // namespace

    std::uint64_t fnv1a64(std::string_view bytes)
    {
        std::uint64_t hash = FNV_OFFSET;
        for (const char c : bytes)
        {
            hash ^= static_cast<std::uint8_t>(c);
            hash *= FNV_PRIME;
        }
        return hash;
    }

    std::string checksumOf(const Json& payload)
    {
        static constexpr char HEX[] = "0123456789abcdef";
        const std::uint64_t hash = fnv1a64(payload.dump());
        std::string out(16, '0');
        for (int i = 0; i < 16; ++i)
        {
            out[static_cast<std::size_t>(15 - i)] = HEX[(hash >> (4 * i)) & 0xFU];
        }
        return out;
    }

    Json profileToJson(const MetaProfile& profile)
    {
        Json stats;
        stats["runs_started"] = profile.stats.runs_started;
        stats["runs_won"] = profile.stats.runs_won;
        stats["runs_lost"] = profile.stats.runs_lost;
        stats["rooms_cleared"] = profile.stats.rooms_cleared;
        stats["best_rooms_in_run"] = profile.stats.best_rooms_in_run;
        stats["neckbands_earned"] = profile.stats.neckbands_earned;
        Json json;
        json["neckbands"] = profile.neckbands;
        json["next_run_id"] = profile.next_run_id;
        json["last_committed_run_id"] = profile.last_committed_run_id;
        json["nine_lives_unlocked"] = profile.nine_lives_unlocked;
        json["best_heat"] = profile.best_heat;
        json["stats"] = stats;
        return json;
    }

    bool profileFromJson(const Json& json, MetaProfile& profile, std::string& error)
    {
        if (!json.is_object())
        {
            error = "the profile must be an object";
            return false;
        }
        MetaProfile out;
        bool ok = readInt(json, "neckbands", 0, out.neckbands, error) &&
                  readInt(json, "next_run_id", 1, out.next_run_id, error) &&
                  readInt(json, "last_committed_run_id", 0, out.last_committed_run_id, error) &&
                  readBool(json, "nine_lives_unlocked", out.nine_lives_unlocked, error) &&
                  readInt(json, "best_heat", 0, out.best_heat, error);
        const auto stats_it = json.find("stats");
        if (ok && stats_it != json.end())
        {
            if (!stats_it->is_object())
            {
                error = "'stats' must be an object";
                ok = false;
            }
            else
            {
                ok = readInt(*stats_it, "runs_started", 0, out.stats.runs_started, error) &&
                     readInt(*stats_it, "runs_won", 0, out.stats.runs_won, error) &&
                     readInt(*stats_it, "runs_lost", 0, out.stats.runs_lost, error) &&
                     readInt(*stats_it, "rooms_cleared", 0, out.stats.rooms_cleared, error) &&
                     readInt(*stats_it, "best_rooms_in_run", 0, out.stats.best_rooms_in_run, error) &&
                     readInt(*stats_it, "neckbands_earned", 0, out.stats.neckbands_earned, error);
            }
        }
        if (ok && out.next_run_id <= out.last_committed_run_id)
        {
            error = "'next_run_id' is not ahead of 'last_committed_run_id'";
            ok = false;
        }
        if (ok) profile = out;
        return ok;
    }

    const std::vector<Migration>& shippedMigrations()
    {
        static const std::vector<Migration> NONE;
        return NONE;
    }

    bool saveProfile(const fs::path& path, const MetaProfile& profile)
    {
        Json payload = profileToJson(profile);
        Json root;
        root["schema"] = CURRENT_SCHEMA_VERSION;
        root["checksum"] = checksumOf(payload);
        root["profile"] = std::move(payload);

        const fs::path temp = withSuffix(path, ".tmp");
        if (!writeFileDurably(temp, root.dump(2)))
        {
            LOG_ERROR("Save: cannot write " << temp.string());
            std::error_code ignored;
            fs::remove(temp, ignored);
            return false;
        }

        std::error_code ec;
        MetaProfile current;
        std::string ignored_error;
        if (tryLoad(path, shippedMigrations(), current, ignored_error) == FileState::GOOD)
        {
            fs::copy_file(path, withSuffix(path, ".bak"), fs::copy_options::overwrite_existing, ec);
            if (ec) LOG_WARN("Save: could not refresh the backup (" << ec.message() << ")");
        }

        ec.clear();
        fs::rename(temp, path, ec);
        if (ec)
        {
            LOG_ERROR("Save: cannot move " << temp.string() << " over " << path.string() << " (" << ec.message()
                                           << ")");
            std::error_code ignored;
            fs::remove(temp, ignored);
            return false;
        }
        return true;
    }

    LoadResult loadProfile(const fs::path& path, const std::vector<Migration>& migrations)
    {
        LoadResult result;
        std::string error;
        const FileState main_state = tryLoad(path, migrations, result.profile, error);
        if (main_state == FileState::GOOD)
        {
            result.source = LoadSource::MAIN;
            return result;
        }
        if (main_state == FileState::BAD)
        {
            LOG_WARN("Save: " << path.string() << " is unusable (" << error << "); trying the backup");
            result.error = error;
        }

        std::string backup_error;
        const FileState backup_state = tryLoad(withSuffix(path, ".bak"), migrations, result.profile, backup_error);
        if (backup_state == FileState::GOOD)
        {
            result.source = LoadSource::BACKUP;
            return result;
        }
        if (backup_state == FileState::BAD) LOG_WARN("Save: the backup is unusable too (" << backup_error << ")");

        result.profile = MetaProfile{};
        result.source = LoadSource::FRESH;
        return result;
    }
} // namespace ns_2f2d
