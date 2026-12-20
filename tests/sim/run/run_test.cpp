#include <gtest/gtest.h>

#include <set>

#include "run_test_support.hpp"

using namespace f2d_test;

TEST(RunTest, StartRunSetsUpTheFirstRoom)
{
    RunRig rig;
    rig.start(5);
    EXPECT_EQ(rig.run.phase, RoomPhase::INTRO);
    EXPECT_EQ(rig.run.result, RunResult::NONE);
    EXPECT_EQ(rig.run.room_serial, 1U);
    EXPECT_EQ(rig.run.state.current_node, nodeIndex(0, 0));
    EXPECT_EQ(rig.run.state.scraps, 0);
    EXPECT_EQ(rig.run.state.hp, 100);
    EXPECT_EQ(rig.run.state.max_hp, 100);
    EXPECT_EQ(rig.run.state.seed, 5U);
    EXPECT_NE(rig.run.state.run_id, 0U);
    EXPECT_EQ(rig.run.room_mode, RoomMode::STANDARD_ARENA);
    EXPECT_TRUE(validateDistrict(rig.run.state.graph, rig.types).empty());
    ASSERT_NE(rig.world.get(rig.world.player), nullptr);
    EXPECT_FLOAT_EQ(rig.hero().ground.x, -900.0F);
    EXPECT_EQ(rig.hero().combat.hp, 100);
    ASSERT_EQ(rig.world.events.rooms_entered.size(), 1U);
    EXPECT_EQ(rig.world.events.rooms_entered[0].node, static_cast<std::uint32_t>(nodeIndex(0, 0)));
    EXPECT_FLOAT_EQ(rig.world.bounds.max.x, 1000.0F);
}

TEST(RunTest, AnUnknownDistrictEndsTheRunAtOnce)
{
    RunRig rig;
    startRun(rig.world, rig.run, rig.tables(), DistrictId{}, 1, 1, rig.proto, rig.settings);
    EXPECT_EQ(rig.run.phase, RoomPhase::ENDED);
    EXPECT_EQ(rig.run.result, RunResult::DEFEAT);
}

TEST(RunTest, TheIntroLastsExactlyItsTicksThenTheRoomIsActive)
{
    RunRig rig;
    rig.start(5);
    for (int tick = 1; tick < rig.settings.intro_ticks; ++tick)
    {
        rig.step();
        EXPECT_EQ(rig.run.phase, RoomPhase::INTRO) << "tick " << tick;
    }
    rig.step();
    EXPECT_EQ(rig.run.phase, RoomPhase::ACTIVE);
}

TEST(RunTest, AStandardRoomIsClearedThroughTheDirectorAndOpensTheExit)
{
    RunRig rig;
    rig.start(5);
    rig.clearRoom();
    ASSERT_EQ(rig.run.phase, RoomPhase::EXIT_SELECT);
    EXPECT_EQ(rig.run.state.rooms_cleared, 1);
    ASSERT_EQ(rig.run.state.ledger_count, 1U);
    EXPECT_EQ(rig.run.state.ledger[0].kind, LedgerKind::ROOM_CLEARED);
    EXPECT_EQ(rig.world.events.rooms_cleared.size(), 1U);

    // One successor (width 1): a marker at the right edge of the arena, leading to node (1, 0)
    ASSERT_EQ(rig.run.marker_count, 1U);
    EXPECT_EQ(rig.run.markers[0].node, nodeIndex(1, 0));
    EXPECT_EQ(rig.run.markers[0].type, rig.run.state.graph.at(1, 0).type);
    EXPECT_LE(rig.run.markers[0].ground.x, 1000.0F);
    EXPECT_GE(rig.run.markers[0].ground.x, 800.0F);
    EXPECT_GE(rig.run.markers[0].ground.y, -200.0F);
    EXPECT_LE(rig.run.markers[0].ground.y, 200.0F);
}

TEST(RunTest, MarkersMatchTheSuccessorsAndSpreadAcrossTheLanes)
{
    RunRig rig(10, 3, 2, 3, 5, 5);
    bool saw_branch = false;
    for (std::uint64_t seed = 0; seed < 40 && !saw_branch; ++seed)
    {
        rig.start(seed);
        rig.clearRoom();
        ASSERT_EQ(rig.run.phase, RoomPhase::EXIT_SELECT);
        const std::uint8_t edges = rig.run.state.graph.at(0, 0).edges;
        std::size_t expected = 0;
        for (int s = 0; s < MAX_WIDTH; ++s)
        {
            if ((edges & (1U << static_cast<unsigned>(s))) != 0) ++expected;
        }
        EXPECT_EQ(rig.run.marker_count, expected);
        std::set<float> lanes;
        for (std::size_t i = 0; i < rig.run.marker_count; ++i)
        {
            lanes.insert(rig.run.markers[i].ground.y);
        }
        EXPECT_EQ(lanes.size(), rig.run.marker_count); // no two markers on top of each other
        if (rig.run.marker_count > 1) saw_branch = true;
    }
    EXPECT_TRUE(saw_branch);
}

TEST(RunTest, WalkingIntoAMarkerStartsTheTransitionThatEntersTheNextRoom)
{
    RunRig rig;
    rig.start(5);
    rig.clearRoom();
    rig.hero().combat.hp = 70; // hurt in the fight: carried over
    rig.step();
    EXPECT_EQ(rig.run.state.hp, 70);

    rig.hero().ground = rig.run.markers[0].ground;
    rig.step();
    ASSERT_EQ(rig.run.phase, RoomPhase::TRANSITION);
    for (int tick = 1; tick < rig.settings.transition_ticks; ++tick)
    {
        rig.step();
        EXPECT_EQ(rig.run.phase, RoomPhase::TRANSITION) << "tick " << tick;
    }
    EXPECT_EQ(rig.run.room_serial, 1U);
    rig.step();
    EXPECT_EQ(rig.run.phase, RoomPhase::INTRO);
    EXPECT_EQ(rig.run.room_serial, 2U);
    EXPECT_EQ(rig.run.state.current_node, nodeIndex(1, 0));
    EXPECT_EQ(rig.run.state.hp, 70);
    EXPECT_EQ(rig.hero().combat.hp, 70);
    EXPECT_FLOAT_EQ(rig.hero().ground.x, -900.0F); // back at the start of the new room
    EXPECT_EQ(rig.world.actorCount(), 1U);         // the old room's actors are gone
    EXPECT_EQ(rig.run.director.phase, DirectorPhase::WAITING);
    EXPECT_EQ(rig.world.events.rooms_entered.size(), 1U);
}

TEST(RunTest, ScrapsCountEachKilledEnemyOnceAndCarryOver)
{
    RunRig rig;
    rig.start(5);
    for (int i = 0; i < 2; ++i)
    {
        rig.world.spawn(makeEnemy(*rig.archetypes.get(ArchetypeId{0}), {0.0F, 0.0F}));
    }
    rig.stepWith([&] { rig.killEnemies(); });
    EXPECT_EQ(rig.run.state.scraps, 2 * rig.settings.scraps_per_kill);
    rig.step();
    EXPECT_EQ(rig.run.state.scraps, 2 * rig.settings.scraps_per_kill); // events are one tick only

    rig.clearRoom();
    const int before = rig.run.state.scraps;
    EXPECT_GT(before, 2 * rig.settings.scraps_per_kill); // the room's own wave paid too
    rig.takeMarker(0);
    EXPECT_EQ(rig.run.state.scraps, before);
}

TEST(RunTest, ARoostHealsAFractionAndNeverAboveMaxHp)
{
    RunRig rig(0, 0, 1); // the only random type is the Roost
    rig.start(5);
    rig.clearRoom();
    rig.hero().combat.hp = 20;
    rig.step();
    rig.takeMarker(0);
    ASSERT_EQ(rig.run.room_mode, RoomMode::ROOST);
    EXPECT_EQ(rig.run.state.hp, 70); // +50% of 100
    EXPECT_EQ(rig.hero().combat.hp, 70);

    RunRig full(0, 0, 1);
    full.start(5);
    full.clearRoom();
    full.hero().combat.hp = 80;
    full.step();
    full.takeMarker(0);
    EXPECT_EQ(full.hero().combat.hp, 100); // capped
}

TEST(RunTest, PlaceholderRoomsOpenTheExitRightAfterTheIntro)
{
    RunRig rig(0, 0, 1);
    rig.start(5);
    rig.clearRoom();
    rig.takeMarker(0);
    ASSERT_EQ(rig.run.room_mode, RoomMode::ROOST);
    for (int tick = 1; tick < rig.settings.intro_ticks; ++tick)
        rig.step();
    EXPECT_EQ(rig.run.phase, RoomPhase::INTRO);
    rig.step();
    EXPECT_EQ(rig.run.phase, RoomPhase::EXIT_SELECT);
    EXPECT_EQ(rig.run.marker_count, 1U);
    EXPECT_EQ(rig.run.state.rooms_cleared, 2);
}

TEST(RunTest, ThePlayersDeathEndsTheRunAsADefeat)
{
    RunRig rig;
    rig.start(5);
    rig.hero().combat.hp = 0;
    rig.step();
    EXPECT_EQ(rig.run.phase, RoomPhase::ENDED);
    EXPECT_EQ(rig.run.result, RunResult::DEFEAT);
    ASSERT_EQ(rig.world.events.run_ended.size(), 1U);
    EXPECT_FALSE(rig.world.events.run_ended[0].victory);

    const std::uint32_t serial = rig.run.room_serial;
    for (int i = 0; i < 100; ++i)
        rig.step();
    EXPECT_EQ(rig.run.room_serial, serial);
    EXPECT_EQ(rig.run.result, RunResult::DEFEAT);
    EXPECT_EQ(rig.world.events.run_ended.size(), 0U); // reported once
}

TEST(RunTest, ClearingTheDuelEndsTheRunAsAVictory)
{
    RunRig rig; // 4 layers, width 1: standard, standard, market, duel
    rig.start(5);
    std::vector<int> visited;
    for (int guard = 0; guard < 10 && rig.run.phase != RoomPhase::ENDED; ++guard)
    {
        visited.push_back(rig.run.state.current_node);
        rig.clearRoom();
        if (rig.run.phase == RoomPhase::EXIT_SELECT) rig.takeMarker(0);
    }
    EXPECT_EQ(rig.run.phase, RoomPhase::ENDED);
    EXPECT_EQ(rig.run.result, RunResult::VICTORY);
    EXPECT_EQ(visited, (std::vector<int>{nodeIndex(0, 0), nodeIndex(1, 0), nodeIndex(2, 0), nodeIndex(3, 0)}));
    EXPECT_EQ(rig.run.room_mode, RoomMode::DUEL);
    EXPECT_EQ(rig.run.state.rooms_cleared, 4);
    ASSERT_EQ(rig.run.state.ledger_count, 5U);
    EXPECT_EQ(rig.run.state.ledger[4].kind, LedgerKind::DISTRICT_CLEARED);
    EXPECT_EQ(rig.run.marker_count, 0U);
}

namespace
{
    // Plays a whole run, always taking the first marker; returns a trace of what happened
    std::vector<int> playRun(std::uint64_t seed, int width_max)
    {
        RunRig rig(10, 3, 2, width_max, 4, 6);
        rig.start(seed);
        std::vector<int> trace;
        for (int guard = 0; guard < 20 && rig.run.phase != RoomPhase::ENDED; ++guard)
        {
            trace.push_back(rig.run.state.current_node);
            trace.push_back(static_cast<int>(rig.run.room_mode));
            rig.clearRoom();
            if (rig.run.phase == RoomPhase::EXIT_SELECT) rig.takeMarker(0);
        }
        trace.push_back(rig.run.state.scraps);
        trace.push_back(rig.run.state.hp);
        trace.push_back(static_cast<int>(rig.run.result));
        return trace;
    }
} // namespace

TEST(RunTest, AFullRunIsDeterministicAndSeedsTakeDifferentShapes)
{
    EXPECT_EQ(playRun(11, 3), playRun(11, 3));
    std::set<std::vector<int>> traces;
    for (std::uint64_t seed = 0; seed < 12; ++seed)
    {
        const std::vector<int> trace = playRun(seed, 3);
        EXPECT_EQ(trace.back(), static_cast<int>(RunResult::VICTORY)) << "seed " << seed;
        traces.insert(trace);
    }
    EXPECT_GT(traces.size(), 3U);
}

TEST(RunTest, RunEventsAreClearedByEndTick)
{
    RunRig rig;
    rig.start(5);
    ASSERT_GT(rig.world.events.rooms_entered.size(), 0U);
    rig.world.endTick();
    EXPECT_EQ(rig.world.events.rooms_entered.size(), 0U);
    EXPECT_EQ(rig.world.events.rooms_cleared.size(), 0U);
    EXPECT_EQ(rig.world.events.run_ended.size(), 0U);
}
