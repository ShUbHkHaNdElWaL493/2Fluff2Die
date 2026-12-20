#include <gtest/gtest.h>

#include "../sim/run/run_test_support.hpp"
#include "meta/ledger.hpp"

using namespace ns_2f2d;
using f2d_test::RunRig;

namespace
{
    // A run state whose ledger clears the given nodes; node n gets the given room types
    struct LedgerFixture
    {
            RunRig rig;
            DistrictDef district;
            RunState state;

            LedgerFixture()
            {
                rig.types.getMutable(rig.mini)->neckbands = 1;
                rig.types.getMutable(rig.duel)->neckbands = 3;
                district.clear_bonus = 2;
                state.graph.nodes[static_cast<std::size_t>(nodeIndex(0, 0))].type = rig.standard;
                state.graph.nodes[static_cast<std::size_t>(nodeIndex(1, 0))].type = rig.mini;
                state.graph.nodes[static_cast<std::size_t>(nodeIndex(2, 0))].type = rig.duel;
            }

            void clear(int layer, LedgerKind kind = LedgerKind::ROOM_CLEARED)
            {
                state.ledger[state.ledger_count++] = LedgerEntry{kind, nodeIndex(layer, 0)};
                if (kind == LedgerKind::ROOM_CLEARED) ++state.rooms_cleared;
            }

            RunSummary summary() const
            {
                return summarizeLedger(state, rig.types, district);
            }
    };
} // namespace

TEST(LedgerTest, AnEmptyLedgerPaysNothing)
{
    LedgerFixture f;
    const RunSummary summary = f.summary();
    EXPECT_EQ(summary.neckbands, 0);
    EXPECT_EQ(summary.rooms_cleared, 0);
    EXPECT_FALSE(summary.victory);
}

TEST(LedgerTest, EachClearedRoomPaysItsRoomTypesNeckbands)
{
    LedgerFixture f;
    f.clear(0); // standard: 0
    f.clear(1); // mini-boss: 1
    const RunSummary summary = f.summary();
    EXPECT_EQ(summary.neckbands, 1);
    EXPECT_EQ(summary.rooms_cleared, 2);
    EXPECT_FALSE(summary.victory);
}

TEST(LedgerTest, ADefeatedRunStillPaysWhatItCleared)
{
    LedgerFixture f;
    f.clear(1);
    f.clear(1);
    EXPECT_EQ(f.summary().neckbands, 2);
}

TEST(LedgerTest, ClearingTheDistrictAddsTheDuelAndTheClearBonus)
{
    LedgerFixture f;
    f.clear(0);
    f.clear(1);
    f.clear(2);                               // the duel: 3
    f.clear(2, LedgerKind::DISTRICT_CLEARED); // the bonus: 2
    const RunSummary summary = f.summary();
    EXPECT_EQ(summary.neckbands, 1 + 3 + 2);
    EXPECT_TRUE(summary.victory);
}

TEST(LedgerTest, AnEntryPointingOutsideTheGraphPaysNothing)
{
    LedgerFixture f;
    f.state.ledger[f.state.ledger_count++] = LedgerEntry{LedgerKind::ROOM_CLEARED, -1};
    f.state.ledger[f.state.ledger_count++] = LedgerEntry{LedgerKind::ROOM_CLEARED, MAX_GRAPH_NODES};
    EXPECT_EQ(f.summary().neckbands, 0);
}

TEST(LedgerTest, TheMultiplierRoundsDownAndNeverGoesNegative)
{
    EXPECT_EQ(applyMultiplier(10, 1.0), 10);
    EXPECT_EQ(applyMultiplier(10, 1.5), 15);
    EXPECT_EQ(applyMultiplier(3, 1.5), 4); // 4.5 rounds down
    EXPECT_EQ(applyMultiplier(10, 0.0), 0);
    EXPECT_EQ(applyMultiplier(10, -2.0), 0);
    EXPECT_EQ(applyMultiplier(-5, 2.0), 0);
}
