#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "../../data/test_support.hpp"
#include "sim/run/district_table.hpp"

using namespace ns_2f2d;

namespace
{
    template <typename Def, typename Parse> struct Parsed
    {
            Def def;
            DataErrors errors;
    };

    Parsed<RoomTypeDef, void> parseType(const nlohmann::json& json)
    {
        Parsed<RoomTypeDef, void> result;
        RecordReader reader(json, "types.json", "/0", result.errors);
        result.def = parseRoomType(reader).value_or(RoomTypeDef{});
        return result;
    }

    Parsed<DistrictDef, void> parseDistrictJson(const nlohmann::json& json)
    {
        Parsed<DistrictDef, void> result;
        RecordReader reader(json, "districts.json", "/0", result.errors);
        result.def = parseDistrict(reader).value_or(DistrictDef{});
        return result;
    }

    bool hasErrorAt(const DataErrors& errors, const std::string& field)
    {
        for (const DataError& error : errors.items())
        {
            if (error.field == field) return true;
        }
        return false;
    }

    nlohmann::json validDistrict()
    {
        return nlohmann::json::parse(R"({"layers": {"min": 4, "max": 5}, "width": {"min": 1, "max": 3},
                                         "arenas": ["alley", "yard"]})");
    }
} // namespace

TEST(RoomTypeTableTest, ParsesEveryMode)
{
    const std::pair<const char*, RoomMode> modes[] = {{"standard_arena", RoomMode::STANDARD_ARENA},
                                                      {"mini_boss", RoomMode::MINI_BOSS},
                                                      {"duel", RoomMode::DUEL},
                                                      {"market", RoomMode::MARKET},
                                                      {"roost", RoomMode::ROOST}};
    for (const auto& [name, mode] : modes)
    {
        const auto parsed = parseType({{"mode", name}, {"weight", 4}, {"max_per_layer", 2}, {"reward", "heal"}});
        ASSERT_TRUE(parsed.errors.empty()) << name;
        EXPECT_EQ(parsed.def.mode, mode);
        EXPECT_EQ(parsed.def.weight, 4);
        EXPECT_EQ(parsed.def.max_per_layer, 2);
        EXPECT_EQ(parsed.def.reward, "heal");
    }
}

TEST(RoomTypeTableTest, OptionalFieldsHaveDefaultsAndBadValuesAreErrors)
{
    const auto parsed = parseType({{"mode", "roost"}, {"weight", 0}});
    ASSERT_TRUE(parsed.errors.empty());
    EXPECT_EQ(parsed.def.max_per_layer, 3);
    EXPECT_TRUE(parsed.def.reward.empty());
    EXPECT_EQ(parsed.def.neckbands, 0);

    EXPECT_TRUE(hasErrorAt(parseType({{"mode", "casino"}, {"weight", 1}}).errors, "/0/mode"));
    EXPECT_TRUE(hasErrorAt(parseType({{"mode", "roost"}, {"weight", -1}}).errors, "/0/weight"));
    EXPECT_TRUE(
        hasErrorAt(parseType({{"mode", "roost"}, {"weight", 1}, {"max_per_layer", 0}}).errors, "/0/max_per_layer"));
    EXPECT_FALSE(parseType({{"mode", "roost"}, {"weight", 1}, {"colour", "red"}}).errors.empty());
}

TEST(RoomTypeTableTest, NeckbandsAreParsedAndMustNotBeNegative)
{
    const auto parsed = parseType({{"mode", "duel"}, {"weight", 0}, {"neckbands", 3}});
    ASSERT_TRUE(parsed.errors.empty());
    EXPECT_EQ(parsed.def.neckbands, 3);
    EXPECT_TRUE(hasErrorAt(parseType({{"mode", "duel"}, {"weight", 0}, {"neckbands", -1}}).errors, "/0/neckbands"));
}

TEST(DistrictTableTest, ClearBonusDefaultsToZeroAndMustNotBeNegative)
{
    EXPECT_EQ(parseDistrictJson(validDistrict()).def.clear_bonus, 0);
    nlohmann::json json = validDistrict();
    json["clear_bonus"] = 2;
    EXPECT_EQ(parseDistrictJson(json).def.clear_bonus, 2);
    json["clear_bonus"] = -1;
    EXPECT_TRUE(hasErrorAt(parseDistrictJson(json).errors, "/0/clear_bonus"));
}

TEST(DistrictTableTest, ParsesAValidDistrict)
{
    const auto parsed = parseDistrictJson(validDistrict());
    ASSERT_TRUE(parsed.errors.empty());
    EXPECT_EQ(parsed.def.layers_min, 4);
    EXPECT_EQ(parsed.def.layers_max, 5);
    EXPECT_EQ(parsed.def.width_min, 1);
    EXPECT_EQ(parsed.def.width_max, 3);
    ASSERT_EQ(parsed.def.arenas.size(), 2U);
    EXPECT_EQ(parsed.def.arenas[1].name, "yard");
}

TEST(DistrictTableTest, RangesAreChecked)
{
    nlohmann::json json = validDistrict();
    json["layers"]["min"] = 2; // at least 3: entry, market, duel
    EXPECT_TRUE(hasErrorAt(parseDistrictJson(json).errors, "/0/layers/min"));
    json = validDistrict();
    json["layers"]["max"] = 9;
    EXPECT_TRUE(hasErrorAt(parseDistrictJson(json).errors, "/0/layers/max"));
    json = validDistrict();
    json["layers"] = {{"min", 6}, {"max", 4}};
    EXPECT_TRUE(hasErrorAt(parseDistrictJson(json).errors, "/0/layers/max"));
    json = validDistrict();
    json["width"]["max"] = 4;
    EXPECT_TRUE(hasErrorAt(parseDistrictJson(json).errors, "/0/width/max"));
    json = validDistrict();
    json["arenas"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseDistrictJson(json).errors, "/0/arenas"));
    json = validDistrict();
    json["fog"] = 1;
    EXPECT_FALSE(parseDistrictJson(json).errors.empty());
}

namespace
{
    const char* const MOVES = R"([{"id": "jab", "startup": 1, "active": 1, "recovery": 1, "damage": 1, "hitstun": 1,
        "hitboxes": [{"first": 1, "last": 1, "offset": {"x": 1, "z": 0}, "half": {"x": 1, "z": 1}, "bands": ["ground"]}]}])";
    const char* const ARCHETYPES = R"([{"id": "grunt", "hp": 5, "radius": 10, "cost": 1, "sprite": 3}])";
    const char* const ARENAS = R"([{"id": "alley",
        "bounds": {"min": {"x": -500, "z": -100}, "max": {"x": 500, "z": 100}},
        "player_start": {"x": -400, "z": 0},
        "spawn_points": [{"name": "a", "x": 0, "z": 0}],
        "encounters": [{"x": 0, "trigger": {"type": "x"}, "lock": {"min_x": -300, "max_x": 300},
            "waves": [{"budget": 1, "entries": [{"archetype": "grunt"}], "spawn_points": ["a"]}]}]}])";
    const char* const TYPES = R"([
        {"id": "std", "mode": "standard_arena", "weight": 10},
        {"id": "mkt", "mode": "market", "weight": 2},
        {"id": "duel", "mode": "duel", "weight": 0}])";
    const char* const DISTRICTS =
        R"([{"id": "d", "layers": {"min": 4, "max": 5}, "width": {"min": 1, "max": 3}, "arenas": ["alley"]}])";

    struct LoadResult
    {
            bool ok = false;
            DataErrors errors;
    };

    LoadResult load(const std::string& types = TYPES, const std::string& districts = DISTRICTS)
    {
        f2d_test::TempDir dir;
        dir.write("moves/m.json", MOVES);
        dir.write("archetypes/a.json", ARCHETYPES);
        dir.write("arenas/a.json", ARENAS);
        dir.write("room_types/t.json", types);
        dir.write("districts/d.json", districts);
        Catalog catalog;
        registerCombatTables(catalog);
        registerDirectorTables(catalog);
        registerRunTables(catalog);
        LoadResult result;
        result.ok = catalog.load(dir.path(), result.errors);
        return result;
    }
} // namespace

TEST(RunLinkTest, ALinkedSetLoads)
{
    const LoadResult result = load();
    for (const DataError& error : result.errors.items())
        ADD_FAILURE() << DataErrors::format(error);
    EXPECT_TRUE(result.ok);
}

TEST(RunLinkTest, AnUnknownArenaIsAnErrorAtTheEntry)
{
    const LoadResult result = load(TYPES, R"([{"id": "d", "layers": {"min": 4, "max": 5}, "width": {"min": 1, "max": 3},
                         "arenas": ["alley", "nowhere"]}])");
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(hasErrorAt(result.errors, "/0/arenas/1"));
}

TEST(RunLinkTest, TheGeneratorNeedsAStandardAMarketAndADuel)
{
    EXPECT_FALSE(load(R"([{"id": "mkt", "mode": "market", "weight": 2},
                          {"id": "duel", "mode": "duel", "weight": 0}])")
                     .ok);
    EXPECT_FALSE(load(R"([{"id": "std", "mode": "standard_arena", "weight": 10},
                          {"id": "duel", "mode": "duel", "weight": 0}])")
                     .ok);
    EXPECT_FALSE(load(R"([{"id": "std", "mode": "standard_arena", "weight": 10},
                          {"id": "mkt", "mode": "market", "weight": 2}])")
                     .ok);
}

TEST(RunLinkTest, TheStandardWeightMustBeAboveZero)
{
    const LoadResult result = load(R"([{"id": "std", "mode": "standard_arena", "weight": 0},
                                       {"id": "mkt", "mode": "market", "weight": 2},
                                       {"id": "duel", "mode": "duel", "weight": 0}])");
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(hasErrorAt(result.errors, "/0/weight"));
}
