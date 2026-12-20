#include <gtest/gtest.h>

#include "data/catalog.hpp"
#include "sim/combat/move_table.hpp"
#include "sim/director/arena_table.hpp"
#include "sim/run/district_graph.hpp"

using namespace ns_2f2d;

// The shipped data files go through the same validator the game uses (ARCHITECTURE 1.4):
// a malformed move record fails here, not in a playtest.
TEST(ValidateDataTest, ShippedDataLoadsWithoutErrors)
{
    Catalog catalog;
    registerCombatTables(catalog);
    registerDirectorTables(catalog);
    registerRunTables(catalog);
    DataErrors errors;
    EXPECT_TRUE(catalog.load(F2D_DATA_DIR, errors));
    for (const DataError& error : errors.items())
    {
        ADD_FAILURE() << DataErrors::format(error);
    }
}

TEST(ValidateDataTest, BuckysMovesExistAndAreSane)
{
    Catalog catalog;
    registerCombatTables(catalog);
    DataErrors errors;
    ASSERT_TRUE(catalog.load(F2D_DATA_DIR, errors));
    const IdTable<MoveTag>& moves = catalog.table<MoveTag>();
    const MoveDef* light = moves.get(moves.find("bucky_light"));
    const MoveDef* heavy = moves.get(moves.find("bucky_heavy"));
    ASSERT_NE(light, nullptr);
    ASSERT_NE(heavy, nullptr);
    EXPECT_LT(light->totalFrames(), heavy->totalFrames());
    EXPECT_LT(light->damage, heavy->damage);
    EXPECT_TRUE(heavy->has_armor);
}

TEST(ValidateDataTest, TheAlleyArenaIsSortedAndItsEnemiesExist)
{
    Catalog catalog;
    registerCombatTables(catalog);
    registerDirectorTables(catalog);
    registerRunTables(catalog);
    DataErrors errors;
    ASSERT_TRUE(catalog.load(F2D_DATA_DIR, errors));
    const IdTable<ArenaTag>& arenas = catalog.table<ArenaTag>();
    const ArenaDef* alley = arenas.get(arenas.find("alley"));
    ASSERT_NE(alley, nullptr);
    ASSERT_GE(alley->encounters.size(), 2U);
    for (std::size_t i = 1; i < alley->encounters.size(); ++i)
    {
        EXPECT_LE(alley->encounters[i - 1].x, alley->encounters[i].x);
    }
    const IdTable<ArchetypeTag>& archetypes = catalog.table<ArchetypeTag>();
    EXPECT_NE(archetypes.get(archetypes.find("grunt")), nullptr);
    EXPECT_NE(archetypes.get(archetypes.find("brute")), nullptr);
}

TEST(ValidateDataTest, TheShippedDistrictGeneratesValidGraphs)
{
    Catalog catalog;
    registerCombatTables(catalog);
    registerDirectorTables(catalog);
    registerRunTables(catalog);
    DataErrors errors;
    ASSERT_TRUE(catalog.load(F2D_DATA_DIR, errors));
    const IdTable<DistrictTag>& districts = catalog.table<DistrictTag>();
    const IdTable<RoomTypeTag>& types = catalog.table<RoomTypeTag>();
    const DistrictDef* district = districts.get(districts.find("back_alleys"));
    ASSERT_NE(district, nullptr);
    for (std::uint64_t seed = 0; seed < 200; ++seed)
    {
        const GenerationResult result = generateDistrict(seed, *district, types);
        EXPECT_TRUE(result.valid) << "seed " << seed;
        EXPECT_TRUE(validateDistrict(result.graph, types).empty());
    }
}
