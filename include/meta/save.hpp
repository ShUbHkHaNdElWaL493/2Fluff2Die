#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "meta/profile.hpp"

namespace ns_2f2d
{
    /**
     * Save file layout: { "schema": N, "checksum": "<16 hex digits>", "profile": { ... } }.
     * The checksum is FNV-1a 64 over `profile.dump()`. Files: <path> (current), <path>.bak (the previous
     * good save) and <path>.tmp (only while a save is in flight).
     */
    std::uint64_t fnv1a64(std::string_view bytes);
    std::string checksumOf(const nlohmann::json& payload); // hex of fnv1a64(payload.dump())

    nlohmann::json profileToJson(const MetaProfile& profile);

    // False with `error` set when a value has the wrong type or range; missing keys keep their defaults.
    bool profileFromJson(const nlohmann::json& json, MetaProfile& profile, std::string& error);

    /**
     * One chained step from schema `from_version` to `from_version + 1`, working on the "profile" object.
     * Return false to reject the file.
     */
    struct Migration
    {
            int from_version = 0;
            std::function<bool(nlohmann::json&)> step;
    };
    const std::vector<Migration>& shippedMigrations(); // none yet: schema 1 is the first

    /**
     * Crash-safe save: writes <path>.tmp and flushes it to disk, keeps the current file as <path>.bak (only if
     * it is itself valid, so a good backup is never replaced by a corrupt file), then renames the temp file
     * over <path>. Returns false (and logs) on failure; the previous files stay as they were. The folder must
     * exist.
     */
    bool saveProfile(const std::filesystem::path& path, const MetaProfile& profile);

    enum class LoadSource : std::uint8_t
    {
        MAIN,
        BACKUP,
        FRESH // nothing usable: a new profile
    };

    struct LoadResult
    {
            MetaProfile profile;
            LoadSource source = LoadSource::FRESH;
            std::string error; // why the main file was rejected (empty when it loaded, or when there was none)
    };

    /**
     * Loads <path>; if it is missing, unreadable, fails its checksum, has an unknown newer schema or fails a
     * migration, falls back to <path>.bak, then to a fresh profile (a warning is logged when a file was bad).
     */
    LoadResult loadProfile(const std::filesystem::path& path,
                           const std::vector<Migration>& migrations = shippedMigrations());
} // namespace ns_2f2d
