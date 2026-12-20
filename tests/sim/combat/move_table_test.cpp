#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "sim/combat/move_table.hpp"

using namespace ns_2f2d;

namespace
{
    const char* const VALID = R"({
        "startup": 4, "active": 3, "recovery": 9,
        "damage": 6, "hitstun": 14, "hitstop_attacker": 4, "hitstop_defender": 5,
        "knockback": {"x": 420, "z": 10},
        "hitboxes": [
            {"first": 4, "last": 6, "offset": {"x": 36, "z": 0}, "half": {"x": 30, "z": 22},
             "bands": ["ground", "low_air"]}
        ],
        "armor": {"first": 2, "last": 10, "hits": 2},
        "invuln": {"first": 0, "last": 3}
    })";

    struct Parsed
    {
            std::optional<MoveDef> move;
            DataErrors errors;
    };

    Parsed parseJson(const nlohmann::json& json)
    {
        Parsed result;
        RecordReader reader(json, "moves.json", "/0", result.errors);
        result.move = parseMove(reader);
        return result;
    }

    nlohmann::json valid()
    {
        return nlohmann::json::parse(VALID);
    }

    bool hasErrorAt(const DataErrors& errors, const std::string& field)
    {
        for (const DataError& error : errors.items())
        {
            if (error.file == "moves.json" && error.field == field) return true;
        }
        return false;
    }
} // namespace

TEST(MoveTableTest, ParsesAValidMove)
{
    const Parsed parsed = parseJson(valid());
    ASSERT_TRUE(parsed.errors.empty());
    ASSERT_TRUE(parsed.move.has_value());
    const MoveDef& move = *parsed.move;
    EXPECT_EQ(move.startup, 4);
    EXPECT_EQ(move.active, 3);
    EXPECT_EQ(move.recovery, 9);
    EXPECT_EQ(move.totalFrames(), 16);
    EXPECT_EQ(move.damage, 6);
    EXPECT_EQ(move.hitstun, 14);
    EXPECT_EQ(move.hitstop_attacker, 4);
    EXPECT_EQ(move.hitstop_defender, 5);
    EXPECT_FLOAT_EQ(move.knockback.x, 420.0F);
    EXPECT_FLOAT_EQ(move.knockback.y, 10.0F);
    ASSERT_EQ(move.hitboxes.size(), 1U);
    EXPECT_EQ(move.hitboxes[0].frames.first, 4);
    EXPECT_EQ(move.hitboxes[0].frames.last, 6);
    EXPECT_FLOAT_EQ(move.hitboxes[0].offset.x, 36.0F);
    EXPECT_FLOAT_EQ(move.hitboxes[0].half.y, 22.0F);
    EXPECT_EQ(move.hitboxes[0].bands, bandBit(HeightBand::GROUND) | bandBit(HeightBand::LOW_AIR));
    EXPECT_TRUE(move.has_armor);
    EXPECT_EQ(move.armor_hits, 2);
    EXPECT_TRUE(move.has_invuln);
}

TEST(MoveTableTest, ArmorInvulnAndOptionalFieldsDefaultToAbsent)
{
    nlohmann::json json = valid();
    json.erase("armor");
    json.erase("invuln");
    json.erase("knockback");
    json.erase("hitstop_attacker");
    json.erase("hitstop_defender");
    const Parsed parsed = parseJson(json);
    ASSERT_TRUE(parsed.errors.empty());
    EXPECT_FALSE(parsed.move->has_armor);
    EXPECT_FALSE(parsed.move->has_invuln);
    EXPECT_EQ(parsed.move->hitstop_attacker, 0);
    EXPECT_EQ(parsed.move->hitstop_defender, 0);
    EXPECT_FLOAT_EQ(parsed.move->knockback.x, 0.0F);
}

TEST(MoveTableTest, FrameQueriesHoldAtTheEdges)
{
    const MoveDef move = *parseJson(valid()).move;
    EXPECT_EQ(move.activeFrames().first, 4);
    EXPECT_EQ(move.activeFrames().last, 6);
    EXPECT_FALSE(move.armoredAt(1));
    EXPECT_TRUE(move.armoredAt(2));
    EXPECT_TRUE(move.armoredAt(10));
    EXPECT_FALSE(move.armoredAt(11));
    EXPECT_TRUE(move.invulnerableAt(0));
    EXPECT_TRUE(move.invulnerableAt(3));
    EXPECT_FALSE(move.invulnerableAt(4));
    // armor and invulnerability are separate: a move with only one has none of the other
    MoveDef only_armor = move;
    only_armor.has_invuln = false;
    EXPECT_TRUE(only_armor.armoredAt(5));
    EXPECT_FALSE(only_armor.invulnerableAt(1));
}

TEST(MoveTableTest, HitboxOutsideTheActiveWindowIsRejected)
{
    nlohmann::json json = valid();
    json["hitboxes"][0]["last"] = 7; // active is 4..6
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/last"));
    json = valid();
    json["hitboxes"][0]["first"] = 3;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/first"));
}

TEST(MoveTableTest, FirstAfterLastIsRejected)
{
    nlohmann::json json = valid();
    json["hitboxes"][0]["first"] = 6;
    json["hitboxes"][0]["last"] = 5;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/last"));
}

TEST(MoveTableTest, ArmorAndInvulnMustFitInsideTheMove)
{
    nlohmann::json json = valid();
    json["armor"]["last"] = 16; // total is 16: last frame is 15
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/armor/last"));
    json = valid();
    json["invuln"]["last"] = 40;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/invuln/last"));
    json = valid();
    json["armor"]["hits"] = 0;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/armor/hits"));
}

TEST(MoveTableTest, BandsAreChecked)
{
    nlohmann::json json = valid();
    json["hitboxes"][0]["bands"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/bands"));
    json["hitboxes"][0]["bands"] = {"ground", "orbit"};
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/bands"));
    json["hitboxes"][0]["bands"] = {"ground", "ground"};
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/bands"));
}

TEST(MoveTableTest, FrameCountsMustBePositiveIntegers)
{
    nlohmann::json json = valid();
    json["startup"] = 0;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/startup"));
    json = valid();
    json["active"] = 2.5;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/active"));
    json = valid();
    json.erase("recovery");
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/recovery"));
}

TEST(MoveTableTest, ExtentsMustBePositive)
{
    nlohmann::json json = valid();
    json["hitboxes"][0]["half"]["x"] = 0;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/half/x"));
    json = valid();
    json["hitboxes"][0]["half"]["z"] = -3;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes/0/half/z"));
}

TEST(MoveTableTest, NeedsAtLeastOneHitbox)
{
    nlohmann::json json = valid();
    json["hitboxes"] = nlohmann::json::array();
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hitboxes"));
}

TEST(MoveTableTest, UnknownKeysAreErrors)
{
    nlohmann::json json = valid();
    json["dammage"] = 5;
    EXPECT_FALSE(parseJson(json).errors.empty());
    json = valid();
    json["hitboxes"][0]["bandz"] = 1;
    EXPECT_FALSE(parseJson(json).errors.empty());
}

TEST(MoveTableTest, RegistersTheMovesFolderInACatalog)
{
    Catalog catalog;
    registerCombatTables(catalog);
    EXPECT_EQ(catalog.folders(), std::vector<std::string>{"moves"});
}
