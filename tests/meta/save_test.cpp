#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../data/test_support.hpp"
#include "meta/commit.hpp"
#include "meta/save.hpp"

using namespace ns_2f2d;
namespace fs = std::filesystem;

namespace
{
    MetaProfile sampleProfile()
    {
        MetaProfile profile;
        profile.neckbands = 12;
        profile.next_run_id = 5;
        profile.last_committed_run_id = 4;
        profile.stats = {5, 2, 2, 17, 6, 30};
        profile.nine_lives_unlocked = true;
        profile.best_heat = 3;
        return profile;
    }

    std::string slurp(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        std::ostringstream out;
        out << file.rdbuf();
        return out.str();
    }

    void spit(const fs::path& path, const std::string& text)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << text;
    }

    fs::path withSuffix(const fs::path& path, const char* suffix)
    {
        fs::path out = path;
        out += suffix;
        return out;
    }

    // Writes a file in the save layout with the given schema and profile object (checksum computed)
    void writeRaw(const fs::path& path, int schema, const nlohmann::json& payload)
    {
        nlohmann::json root;
        root["schema"] = schema;
        root["checksum"] = checksumOf(payload);
        root["profile"] = payload;
        spit(path, root.dump());
    }
} // namespace

TEST(SaveTest, TheChecksumHasAKnownValue)
{
    EXPECT_EQ(fnv1a64(""), 14695981039346656037ULL);
    EXPECT_EQ(fnv1a64("a"), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(fnv1a64("foobar"), 0x85944171f73967e8ULL);
    EXPECT_EQ(checksumOf(nlohmann::json::object()), "08f44b07b5901a25" /* fnv1a64("{}") */);
}

TEST(SaveTest, AProfileRoundTripsThroughJson)
{
    const MetaProfile profile = sampleProfile();
    MetaProfile back;
    std::string error;
    ASSERT_TRUE(profileFromJson(profileToJson(profile), back, error)) << error;
    EXPECT_EQ(back, profile);
}

TEST(SaveTest, MissingKeysKeepTheirDefaultsAndBadValuesAreRejected)
{
    MetaProfile out;
    std::string error;
    ASSERT_TRUE(profileFromJson(nlohmann::json{{"neckbands", 9}}, out, error)) << error;
    EXPECT_EQ(out.neckbands, 9);
    EXPECT_EQ(out.next_run_id, 1);

    EXPECT_FALSE(profileFromJson(nlohmann::json{{"neckbands", "lots"}}, out, error));
    EXPECT_FALSE(profileFromJson(nlohmann::json{{"neckbands", -1}}, out, error));
    EXPECT_FALSE(profileFromJson(nlohmann::json{{"nine_lives_unlocked", 1}}, out, error));
    EXPECT_FALSE(profileFromJson(nlohmann::json{{"stats", 3}}, out, error));
    EXPECT_FALSE(profileFromJson(nlohmann::json{{"stats", {{"runs_won", -2}}}}, out, error));
    EXPECT_FALSE(profileFromJson(nlohmann::json{{"next_run_id", 2}, {"last_committed_run_id", 5}}, out, error));
    EXPECT_FALSE(profileFromJson(nlohmann::json::array(), out, error));
}

TEST(SaveTest, SavingThenLoadingGivesTheSameProfile)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    ASSERT_TRUE(saveProfile(path, sampleProfile()));
    EXPECT_FALSE(fs::exists(withSuffix(path, ".tmp")));
    const LoadResult loaded = loadProfile(path);
    EXPECT_EQ(loaded.source, LoadSource::MAIN);
    EXPECT_EQ(loaded.profile, sampleProfile());
}

TEST(SaveTest, QuitAndRelaunchKeepsTheNeckbands)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    {
        LoadResult first = loadProfile(path);
        EXPECT_EQ(first.source, LoadSource::FRESH);
        const std::uint64_t id = beginRun(first.profile);
        ASSERT_TRUE(saveProfile(path, first.profile));
        RunSummary summary;
        summary.neckbands = 7;
        summary.rooms_cleared = 3;
        ASSERT_EQ(commitRun(first.profile, id, summary), CommitResult::APPLIED);
        ASSERT_TRUE(saveProfile(path, first.profile));
    }
    const LoadResult second = loadProfile(path);
    EXPECT_EQ(second.source, LoadSource::MAIN);
    EXPECT_EQ(second.profile.neckbands, 7);
    EXPECT_EQ(second.profile.last_committed_run_id, 1);
}

TEST(SaveTest, ACrashAfterBeginRunNeverReusesTheId)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    LoadResult first = loadProfile(path);
    const std::uint64_t id = beginRun(first.profile);
    ASSERT_TRUE(saveProfile(path, first.profile));
    // the game dies before the run is committed; the next launch starts a new run
    LoadResult second = loadProfile(path);
    EXPECT_GT(beginRun(second.profile), id);
}

TEST(SaveTest, SavingAgainKeepsThePreviousSaveAsTheBackup)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    MetaProfile v1 = sampleProfile();
    ASSERT_TRUE(saveProfile(path, v1));
    EXPECT_FALSE(fs::exists(withSuffix(path, ".bak"))); // nothing to back up yet
    MetaProfile v2 = v1;
    v2.neckbands = 99;
    ASSERT_TRUE(saveProfile(path, v2));
    ASSERT_TRUE(fs::exists(withSuffix(path, ".bak")));
    EXPECT_EQ(loadProfile(path).profile, v2);

    fs::remove(path);
    const LoadResult from_backup = loadProfile(path); // the main file is gone: the backup answers
    EXPECT_EQ(from_backup.source, LoadSource::BACKUP);
    EXPECT_EQ(from_backup.profile, v1);
}

TEST(SaveTest, ACorruptMainFileFallsBackToTheBackup)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    MetaProfile v1 = sampleProfile();
    MetaProfile v2 = v1;
    v2.neckbands = 50;
    ASSERT_TRUE(saveProfile(path, v1));
    ASSERT_TRUE(saveProfile(path, v2));
    const std::string good = slurp(path);

    // not JSON at all
    spit(path, "this is not json");
    LoadResult result = loadProfile(path);
    EXPECT_EQ(result.source, LoadSource::BACKUP);
    EXPECT_EQ(result.profile, v1);
    EXPECT_FALSE(result.error.empty());

    // truncated in the middle
    spit(path, good.substr(0, good.size() / 2));
    EXPECT_EQ(loadProfile(path).source, LoadSource::BACKUP);

    // one payload digit flipped: valid JSON, wrong checksum
    std::string flipped = good;
    const std::size_t at = flipped.find("50");
    ASSERT_NE(at, std::string::npos);
    flipped[at] = '9';
    spit(path, flipped);
    result = loadProfile(path);
    EXPECT_EQ(result.source, LoadSource::BACKUP);
    EXPECT_EQ(result.error, "checksum mismatch");
}

TEST(SaveTest, ACorruptMainFileNeverReplacesAGoodBackup)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    MetaProfile v1 = sampleProfile();
    ASSERT_TRUE(saveProfile(path, v1));
    MetaProfile v2 = v1;
    v2.neckbands = 20;
    ASSERT_TRUE(saveProfile(path, v2)); // main = v2, backup = v1
    spit(path, "garbage");
    MetaProfile v3 = v1;
    v3.neckbands = 30;
    ASSERT_TRUE(saveProfile(path, v3));
    spit(path, "garbage again");
    EXPECT_EQ(loadProfile(path).profile, v1); // the corrupt main file was not copied over the good backup
}

TEST(SaveTest, WithNothingUsableTheResultIsAFreshProfile)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    LoadResult none = loadProfile(path);
    EXPECT_EQ(none.source, LoadSource::FRESH);
    EXPECT_EQ(none.profile, MetaProfile{});
    EXPECT_TRUE(none.error.empty());

    spit(path, "junk");
    spit(withSuffix(path, ".bak"), "more junk");
    const LoadResult both_bad = loadProfile(path);
    EXPECT_EQ(both_bad.source, LoadSource::FRESH);
    EXPECT_EQ(both_bad.profile, MetaProfile{});
    EXPECT_FALSE(both_bad.error.empty());
}

TEST(SaveTest, ALeftoverTempFileFromACrashedSaveIsIgnored)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    ASSERT_TRUE(saveProfile(path, sampleProfile()));
    spit(withSuffix(path, ".tmp"), "{\"half\": a write that never finish");
    const LoadResult loaded = loadProfile(path);
    EXPECT_EQ(loaded.source, LoadSource::MAIN);
    EXPECT_EQ(loaded.profile, sampleProfile());
    // and the next save simply overwrites it
    MetaProfile next = sampleProfile();
    next.neckbands = 1;
    ASSERT_TRUE(saveProfile(path, next));
    EXPECT_FALSE(fs::exists(withSuffix(path, ".tmp")));
    EXPECT_EQ(loadProfile(path).profile, next);
}

TEST(SaveTest, ANewerSchemaIsRejectedAndTheBackupIsUsed)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    ASSERT_TRUE(saveProfile(path, sampleProfile()));
    ASSERT_TRUE(saveProfile(path, sampleProfile()));
    writeRaw(path, CURRENT_SCHEMA_VERSION + 1, profileToJson(sampleProfile()));
    const LoadResult loaded = loadProfile(path);
    EXPECT_EQ(loaded.source, LoadSource::BACKUP);
    EXPECT_NE(loaded.error.find("newer"), std::string::npos);
}

TEST(SaveTest, MigrationsRunInOrderAndKeepTheData)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    // A schema-0 file stored the balance under "bands"
    writeRaw(path, 0, nlohmann::json{{"bands", 21}, {"next_run_id", 3}});

    std::vector<std::string> order;
    const std::vector<Migration> migrations = {{0, [&](nlohmann::json& profile)
                                                {
                                                    order.emplace_back("0->1");
                                                    profile["neckbands"] = profile["bands"];
                                                    profile.erase("bands");
                                                    return true;
                                                }}};
    const LoadResult loaded = loadProfile(path, migrations);
    EXPECT_EQ(loaded.source, LoadSource::MAIN);
    EXPECT_EQ(loaded.profile.neckbands, 21);
    EXPECT_EQ(loaded.profile.next_run_id, 3);
    ASSERT_EQ(order.size(), 1U);
}

TEST(SaveTest, AGapInTheMigrationChainOrAFailingStepRejectsTheFile)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    writeRaw(path, 0, nlohmann::json{{"neckbands", 5}});

    const LoadResult no_chain = loadProfile(path, {});
    EXPECT_EQ(no_chain.source, LoadSource::FRESH);
    EXPECT_NE(no_chain.error.find("no migration"), std::string::npos);

    const std::vector<Migration> failing = {{0, [](nlohmann::json&) { return false; }}};
    const LoadResult failed = loadProfile(path, failing);
    EXPECT_EQ(failed.source, LoadSource::FRESH);
    EXPECT_NE(failed.error.find("failed"), std::string::npos);
}

TEST(SaveTest, AFailedSaveLeavesTheExistingFilesUntouched)
{
    f2d_test::TempDir dir;
    const fs::path path = dir.path() / "profile.json";
    ASSERT_TRUE(saveProfile(path, sampleProfile()));
    const std::string before = slurp(path);

    // A directory squatting on the temp path makes the write fail
    fs::create_directory(withSuffix(path, ".tmp"));
    MetaProfile changed = sampleProfile();
    changed.neckbands = 777;
    EXPECT_FALSE(saveProfile(path, changed));
    EXPECT_EQ(slurp(path), before);
    EXPECT_EQ(loadProfile(path).profile, sampleProfile());
}

TEST(SaveTest, SavingIntoAMissingFolderFails)
{
    f2d_test::TempDir dir;
    EXPECT_FALSE(saveProfile(dir.path() / "no_such_folder" / "profile.json", sampleProfile()));
}
