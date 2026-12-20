#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "../../data/test_support.hpp"
#include "sim/director/arena_table.hpp"

using namespace ns_2f2d;

namespace
{
    const char* const ARENA = R"({
        "bounds": {"min": {"x": -1000, "z": -200}, "max": {"x": 1000, "z": 200}},
        "player_start": {"x": -900, "z": 0},
        "spawn_points": [{"name": "a", "x": -100, "z": 0}, {"name": "b", "x": 100, "z": 50}],
        "encounters": [
            {"x": 0, "trigger": {"type": "x"}, "lock": {"min_x": -300, "max_x": 300},
             "waves": [{"budget": 3, "entries": [{"archetype": "grunt", "max": 2}],
                        "spawn_points": ["a", "b"], "delay": {"min": 2, "max": 9}, "breather": 30}]},
            {"x": 500, "trigger": {"type": "timer", "ticks": 120}, "lock": {"min_x": 200, "max_x": 800},
             "waves": [{"budget": 2, "entries": [{"archetype": "grunt"}], "spawn_points": ["b"]}]}
        ]
    })";

    struct Parsed
    {
            ArenaDef arena;
            DataErrors errors;
    };

    Parsed parseJson(const nlohmann::json& json)
    {
        Parsed result;
        RecordReader reader(json, "alley.json", "/0", result.errors);
        result.arena = parseArena(reader).value_or(ArenaDef{});
        return result;
    }

    nlohmann::json valid()
    {
        return nlohmann::json::parse(ARENA);
    }

    bool hasErrorAt(const DataErrors& errors, const std::string& field)
    {
        for (const DataError& error : errors.items())
        {
            if (error.field == field) return true;
        }
        return false;
    }
} // namespace

TEST(ArenaTableTest, ParsesAValidArena)
{
    const Parsed parsed = parseJson(valid());
    ASSERT_TRUE(parsed.errors.empty());
    const ArenaDef& arena = parsed.arena;
    EXPECT_FLOAT_EQ(arena.bounds_min.x, -1000.0F);
    EXPECT_FLOAT_EQ(arena.bounds_max.y, 200.0F);
    EXPECT_FLOAT_EQ(arena.player_start.x, -900.0F);
    ASSERT_EQ(arena.spawn_points.size(), 2U);
    EXPECT_FLOAT_EQ(arena.spawn_points[1].y, 50.0F);
    ASSERT_EQ(arena.encounters.size(), 2U);

    const EncounterDef& first = arena.encounters[0];
    EXPECT_EQ(first.trigger.type, TriggerType::X);
    EXPECT_FLOAT_EQ(first.lock_min_x, -300.0F);
    ASSERT_EQ(first.waves.size(), 1U);
    const WaveDef& wave = first.waves[0];
    EXPECT_EQ(wave.budget, 3);
    EXPECT_EQ(wave.entries[0].archetype.name, "grunt");
    EXPECT_EQ(wave.entries[0].max, 2);
    EXPECT_EQ(wave.spawn_points, (std::vector<int>{0, 1}));
    EXPECT_EQ(wave.delay_min, 2);
    EXPECT_EQ(wave.delay_max, 9);
    EXPECT_EQ(wave.breather, 30);

    EXPECT_EQ(arena.encounters[1].trigger.type, TriggerType::TIMER);
    EXPECT_EQ(arena.encounters[1].trigger.value, 120);
    EXPECT_EQ(arena.encounters[1].waves[0].entries[0].max, 64); // default cap
    EXPECT_EQ(arena.encounters[1].waves[0].breather, 0);
}

TEST(ArenaTableTest, ParsesEveryTriggerType)
{
    nlohmann::json json = valid();
    json["encounters"][0]["trigger"] = {{"type", "enemies_left"}, {"count", 2}};
    json["encounters"][1]["trigger"] = {{"type", "event"}, {"id", 9}};
    const Parsed parsed = parseJson(json);
    ASSERT_TRUE(parsed.errors.empty());
    EXPECT_EQ(parsed.arena.encounters[0].trigger.type, TriggerType::ENEMIES_LEFT);
    EXPECT_EQ(parsed.arena.encounters[0].trigger.value, 2);
    EXPECT_EQ(parsed.arena.encounters[1].trigger.type, TriggerType::EVENT);
    EXPECT_EQ(parsed.arena.encounters[1].trigger.value, 9);
}

TEST(ArenaTableTest, BoundsPlayerStartAndSpawnPointsMustBeInside)
{
    nlohmann::json json = valid();
    json["bounds"]["min"]["x"] = 5000;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/bounds"));
    json = valid();
    json["player_start"]["x"] = -5000;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/player_start"));
    json = valid();
    json["spawn_points"][0]["x"] = 5000;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/spawn_points/0/x"));
}

TEST(ArenaTableTest, SpawnPointNamesAreUniqueAndResolved)
{
    nlohmann::json json = valid();
    json["spawn_points"][1]["name"] = "a";
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/spawn_points/1/name"));
    json = valid();
    json["encounters"][0]["waves"][0]["spawn_points"] = {"nowhere"};
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/waves/0/spawn_points"));
    json = valid();
    json["encounters"][0]["waves"][0]["spawn_points"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/waves/0/spawn_points"));
}

TEST(ArenaTableTest, EncountersMustBeSortedByX)
{
    nlohmann::json json = valid();
    json["encounters"][1]["x"] = -50;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/1/x"));
    json = valid();
    json["encounters"][1]["x"] = 0; // equal is fine
    EXPECT_TRUE(parseJson(json).errors.empty());
}

TEST(ArenaTableTest, TriggersAreChecked)
{
    nlohmann::json json = valid();
    json["encounters"][0]["trigger"]["type"] = "psychic";
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/trigger/type"));
    json = valid();
    json["encounters"][1]["trigger"].erase("ticks");
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/1/trigger/ticks"));
    json = valid();
    json["encounters"][0]["trigger"]["extra"] = 1;
    EXPECT_FALSE(parseJson(json).errors.empty());
}

TEST(ArenaTableTest, LockWindowMustBeOrderedAndInsideTheBounds)
{
    nlohmann::json json = valid();
    json["encounters"][0]["lock"]["max_x"] = -400;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/lock/max_x"));
    json = valid();
    json["encounters"][0]["lock"]["min_x"] = -2000;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/lock/min_x"));
    json = valid();
    json["encounters"][0]["lock"]["max_x"] = 2000;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/lock/max_x"));
}

TEST(ArenaTableTest, WavesNeedEntriesAndAConsistentDelay)
{
    nlohmann::json json = valid();
    json["encounters"][0]["waves"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/waves"));
    json = valid();
    json["encounters"][0]["waves"][0]["entries"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/waves/0/entries"));
    json = valid();
    json["encounters"][0]["waves"][0]["delay"] = {{"min", 9}, {"max", 2}};
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/waves/0/delay/max"));
    json = valid();
    json["encounters"][0]["waves"][0]["budget"] = 0;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters/0/waves/0/budget"));
}

TEST(ArenaTableTest, NeedsEncountersAndSpawnPoints)
{
    nlohmann::json json = valid();
    json["encounters"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/encounters"));
    json = valid();
    json["spawn_points"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/spawn_points"));
}

TEST(ArenaTableTest, UnknownKeysAreErrors)
{
    nlohmann::json json = valid();
    json["fog"] = true;
    EXPECT_FALSE(parseJson(json).errors.empty());
}

namespace
{
    const char* const MOVES = R"([{"id": "jab", "startup": 1, "active": 1, "recovery": 1, "damage": 1, "hitstun": 1,
        "hitboxes": [{"first": 1, "last": 1, "offset": {"x": 1, "z": 0}, "half": {"x": 1, "z": 1}, "bands": ["ground"]}]}])";
    const char* const ARCHETYPES =
        R"([{"id": "grunt", "hp": 5, "radius": 10, "cost": 2, "sprite": 3, "light_move": "jab"},
            {"id": "brute", "hp": 9, "radius": 10, "cost": 5, "sprite": 4}])";

    struct LoadResult
    {
            bool ok = false;
            DataErrors errors;
    };

    LoadResult load(const std::string& arena_json, const std::string& archetypes_json = ARCHETYPES)
    {
        f2d_test::TempDir dir;
        dir.write("moves/m.json", MOVES);
        dir.write("archetypes/a.json", archetypes_json);
        dir.write("arenas/alley.json", "[{\"id\": \"alley\", " + arena_json.substr(1) + "]");
        Catalog catalog;
        registerCombatTables(catalog);
        registerDirectorTables(catalog);
        LoadResult result;
        result.ok = catalog.load(dir.path(), result.errors);
        return result;
    }
} // namespace

TEST(ArenaLinkTest, ALinkedArenaLoadsThroughTheCatalog)
{
    const LoadResult result = load(ARENA);
    for (const DataError& error : result.errors.items())
        ADD_FAILURE() << DataErrors::format(error);
    EXPECT_TRUE(result.ok);
}

TEST(ArenaLinkTest, UnknownArchetypeIsAnErrorAtTheEntry)
{
    nlohmann::json json = valid();
    json["encounters"][0]["waves"][0]["entries"][0]["archetype"] = "dragon";
    const LoadResult result = load(json.dump());
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(hasErrorAt(result.errors, "/0/encounters/0/waves/0/entries/0/archetype"));
}

TEST(ArenaLinkTest, ABudgetThatCannotAffordAnyEntryIsAnError)
{
    nlohmann::json json = valid();
    json["encounters"][0]["waves"][0]["budget"] = 1; // grunt costs 2
    const LoadResult result = load(json.dump());
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(hasErrorAt(result.errors, "/0/encounters/0/waves/0/budget"));

    json["encounters"][0]["waves"][0]["budget"] = 2;
    EXPECT_TRUE(load(json.dump()).ok);
}

TEST(ArenaLinkTest, ArchetypesResolveTheirMoves)
{
    const LoadResult bad = load(ARENA, R"([{"id": "grunt", "hp": 5, "radius": 10, "cost": 2, "sprite": 3,
                                          "light_move": "missing"}])");
    EXPECT_FALSE(bad.ok);
    EXPECT_TRUE(hasErrorAt(bad.errors, "/0/light_move"));
}
