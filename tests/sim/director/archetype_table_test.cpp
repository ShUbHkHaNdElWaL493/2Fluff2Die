#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "sim/director/archetype_table.hpp"

using namespace ns_2f2d;

namespace
{
    struct Parsed
    {
            ArchetypeDef def;
            DataErrors errors;
    };

    Parsed parseJson(const nlohmann::json& json)
    {
        Parsed result;
        RecordReader reader(json, "enemies.json", "/0", result.errors);
        result.def = parseArchetype(reader).value_or(ArchetypeDef{});
        return result;
    }

    nlohmann::json valid()
    {
        return nlohmann::json::parse(R"({
            "hp": 40, "radius": 18, "mass": 2, "move_speed": 120,
            "hurt": {"x": 12, "z": 16}, "cost": 3, "sprite": 4, "light_move": "jab"
        })");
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

TEST(ArchetypeTableTest, ParsesAValidRecord)
{
    const Parsed parsed = parseJson(valid());
    ASSERT_TRUE(parsed.errors.empty());
    const ArchetypeDef& def = parsed.def;
    EXPECT_EQ(def.hp, 40);
    EXPECT_FLOAT_EQ(def.radius, 18.0F);
    EXPECT_FLOAT_EQ(def.mass, 2.0F);
    EXPECT_FLOAT_EQ(def.move_speed, 120.0F);
    EXPECT_FLOAT_EQ(def.hurt_half.x, 12.0F);
    EXPECT_FLOAT_EQ(def.hurt_half.y, 16.0F);
    EXPECT_EQ(def.cost, 3);
    EXPECT_EQ(def.sprite, 4U);
    EXPECT_EQ(def.light_move.name, "jab");
    EXPECT_TRUE(def.heavy_move.name.empty());
}

TEST(ArchetypeTableTest, OptionalFieldsHaveDefaults)
{
    nlohmann::json json = valid();
    json.erase("hurt");
    json.erase("mass");
    json.erase("move_speed");
    json.erase("light_move");
    const Parsed parsed = parseJson(json);
    ASSERT_TRUE(parsed.errors.empty());
    EXPECT_FLOAT_EQ(parsed.def.mass, 1.0F);
    EXPECT_FLOAT_EQ(parsed.def.move_speed, 0.0F);
    EXPECT_TRUE(parsed.def.light_move.name.empty());
}

TEST(ArchetypeTableTest, RangesAreChecked)
{
    nlohmann::json json = valid();
    json["hp"] = 0;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/hp"));
    json = valid();
    json["cost"] = 0;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/cost"));
    json = valid();
    json["radius"] = -1;
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/radius"));
    json = valid();
    json.erase("sprite");
    EXPECT_TRUE(hasErrorAt(parseJson(json).errors, "/0/sprite"));
}

TEST(ArchetypeTableTest, UnknownKeysAreErrors)
{
    nlohmann::json json = valid();
    json["speeed"] = 1;
    EXPECT_FALSE(parseJson(json).errors.empty());
}

TEST(ArchetypeTableTest, MakeEnemyBuildsAFreshFighter)
{
    ArchetypeDef def = parseJson(valid()).def;
    def.light_move.id = MoveId{3};
    const Actor enemy = makeEnemy(def, {50.0F, -20.0F});
    EXPECT_EQ(enemy.team, Team::ENEMY);
    EXPECT_EQ(enemy.sprite, 4U);
    EXPECT_FLOAT_EQ(enemy.ground.x, 50.0F);
    EXPECT_FLOAT_EQ(enemy.ground.y, -20.0F);
    EXPECT_FLOAT_EQ(enemy.radius, 18.0F);
    EXPECT_FLOAT_EQ(enemy.mass, 2.0F);
    EXPECT_FLOAT_EQ(enemy.move_speed, 120.0F);
    EXPECT_TRUE(enemy.combat.present);
    EXPECT_EQ(enemy.combat.hp, 40);
    EXPECT_EQ(enemy.combat.max_hp, 40);
    EXPECT_FLOAT_EQ(enemy.combat.hurt_half.x, 12.0F);
    EXPECT_EQ(enemy.combat.light_move, MoveId{3});
    EXPECT_FALSE(enemy.combat.heavy_move.valid());
    EXPECT_EQ(enemy.combat.state, FighterState::LOCOMOTION);
}
