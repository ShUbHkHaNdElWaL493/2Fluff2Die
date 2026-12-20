#include <gtest/gtest.h>

#include <cmath>

#include "director_test_support.hpp"

using namespace f2d_test;

namespace
{
    struct DirectorTest : ::testing::Test
    {
            DirRig rig;

            void SetUp() override
            {
                rig.setup(rig.defaultArena());
                rig.hero().ground = {-600.0F, 0.0F};
            }

            // Walks the player into the first encounter's trigger and runs that tick
            void startFirstEncounter()
            {
                rig.hero().ground.x = 0.0F;
                rig.step();
            }
    };
} // namespace

// ---- Triggers ----------------------------------------------------------------------------

TEST_F(DirectorTest, StartArenaSetsTheBoundsAndWaits)
{
    EXPECT_FLOAT_EQ(rig.world.bounds.min.x, -1000.0F);
    EXPECT_FLOAT_EQ(rig.world.bounds.max.y, 200.0F);
    EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING);
    EXPECT_FALSE(rig.director.gates_closed);
}

TEST_F(DirectorTest, AnXTriggerFiresWhenThePlayerReachesIt)
{
    rig.hero().ground.x = -1.0F;
    rig.step();
    EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING);
    EXPECT_EQ(rig.world.events.encounters_started.size(), 0U);

    rig.hero().ground.x = 0.0F;
    rig.step();
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
    ASSERT_EQ(rig.world.events.encounters_started.size(), 1U);
    EXPECT_EQ(rig.world.events.encounters_started[0].encounter, 0U);
    ASSERT_EQ(rig.world.events.waves_started.size(), 1U);
    EXPECT_EQ(rig.world.events.waves_started[0].wave, 0U);
}

TEST_F(DirectorTest, NoPlayerMeansNoXTrigger)
{
    rig.world.despawn(rig.player);
    for (int i = 0; i < 10; ++i)
        rig.step();
    EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING);
}

TEST_F(DirectorTest, ATimerTriggerFiresAfterExactlyThatManyTicks)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].trigger = {TriggerType::TIMER, 5};
    rig.setup(def);
    for (int tick = 1; tick <= 4; ++tick)
    {
        rig.step();
        EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING) << "tick " << tick;
    }
    rig.step();
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
}

TEST_F(DirectorTest, AnEnemiesLeftTriggerWaitsForTheCountToDrop)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].trigger = {TriggerType::ENEMIES_LEFT, 1};
    rig.setup(def);
    for (int i = 0; i < 3; ++i)
    {
        rig.world.spawn(makeEnemy(*rig.archetypes.get(rig.grunt), {900.0F, 0.0F}));
    }
    rig.step();
    EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING); // 3 alive, wants at most 1
    rig.stepWith(
        [&]
        {
            int killed = 0;
            rig.world.forEachActor(
                [&](ActorHandle handle, Actor& actor)
                {
                    if (actor.team == Team::ENEMY && killed < 2)
                    {
                        actor.combat.hp = 0;
                        rig.world.events.defeated.push(Defeated{handle, ActorHandle{}});
                        ++killed;
                    }
                });
        });
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
}

TEST_F(DirectorTest, AnEventTriggerFiresOnItsIdOnly)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].trigger = {TriggerType::EVENT, 7};
    rig.setup(def);
    rig.stepWith([&] { rig.world.events.triggers.push(TriggerFired{3}); });
    EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING);
    rig.stepWith([&] { rig.world.events.triggers.push(TriggerFired{7}); });
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
}

TEST_F(DirectorTest, ALaterEncounterCannotSkipAheadOfTheCursor)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[1].trigger = {TriggerType::EVENT, 9};
    rig.setup(def);
    rig.hero().ground.x = 900.0F; // far past both x thresholds
    rig.stepWith([&] { rig.world.events.triggers.push(TriggerFired{9}); });
    ASSERT_EQ(rig.world.events.encounters_started.size(), 1U);
    EXPECT_EQ(rig.world.events.encounters_started[0].encounter, 0U); // the first one, not the second
    EXPECT_EQ(rig.director.cursor, 0U);
}

// ---- Composition -------------------------------------------------------------------------

TEST(ComposeWaveTest, NeverSpendsMoreThanTheBudgetAndHonoursCaps)
{
    DirRig rig;
    WaveDef wave = makeWave(7, {rig.grunt, rig.brute}, {0});
    wave.entries[1].max = 1;
    for (std::uint64_t seed = 0; seed < 50; ++seed)
    {
        Pcg32 rng(seed);
        std::array<SpawnTicket, MAX_TICKETS> tickets{};
        const std::size_t count = composeWave(wave, rig.archetypes, rng, tickets);
        int spent = 0;
        int brutes = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const ArchetypeDef* def = rig.archetypes.get(tickets[i].archetype);
            ASSERT_NE(def, nullptr);
            spent += def->cost;
            if (tickets[i].archetype == rig.brute) ++brutes;
        }
        EXPECT_LE(spent, 7);
        EXPECT_LE(brutes, 1);
        EXPECT_GT(count, 0U);
    }
}

TEST(ComposeWaveTest, UsesTheWholeBudgetWhenTheEntriesAllowIt)
{
    DirRig rig;
    Pcg32 rng(1);
    std::array<SpawnTicket, MAX_TICKETS> tickets{};
    EXPECT_EQ(composeWave(makeWave(5, {rig.grunt}, {0}), rig.archetypes, rng, tickets), 5U);
}

TEST(ComposeWaveTest, AnUnaffordableEntryIsNeverPicked)
{
    DirRig rig;
    Pcg32 rng(1);
    std::array<SpawnTicket, MAX_TICKETS> tickets{};
    EXPECT_EQ(composeWave(makeWave(2, {rig.brute}, {0}), rig.archetypes, rng, tickets), 0U);
    const std::size_t count = composeWave(makeWave(2, {rig.grunt, rig.brute}, {0}), rig.archetypes, rng, tickets);
    ASSERT_EQ(count, 2U);
    EXPECT_EQ(tickets[0].archetype, rig.grunt);
    EXPECT_EQ(tickets[1].archetype, rig.grunt);
}

TEST(ComposeWaveTest, OnlyListedArchetypesAndSpawnPointsAppear)
{
    DirRig rig;
    Pcg32 rng(4);
    std::array<SpawnTicket, MAX_TICKETS> tickets{};
    const std::size_t count = composeWave(makeWave(20, {rig.grunt}, {1}), rig.archetypes, rng, tickets);
    for (std::size_t i = 0; i < count; ++i)
    {
        EXPECT_EQ(tickets[i].archetype, rig.grunt);
        EXPECT_EQ(tickets[i].spawn_point, 1);
    }
}

TEST(ComposeWaveTest, TheSameSeedGivesTheSameTickets)
{
    DirRig rig;
    WaveDef wave = makeWave(12, {rig.grunt, rig.brute}, {0, 1});
    wave.delay_min = 0;
    wave.delay_max = 30;
    std::array<SpawnTicket, MAX_TICKETS> a{};
    std::array<SpawnTicket, MAX_TICKETS> b{};
    Pcg32 rng_a(99);
    Pcg32 rng_b(99);
    const std::size_t count = composeWave(wave, rig.archetypes, rng_a, a);
    ASSERT_EQ(composeWave(wave, rig.archetypes, rng_b, b), count);
    for (std::size_t i = 0; i < count; ++i)
    {
        EXPECT_EQ(a[i].archetype, b[i].archetype);
        EXPECT_EQ(a[i].spawn_point, b[i].spawn_point);
        EXPECT_EQ(a[i].delay, b[i].delay);
        EXPECT_GE(a[i].delay, 0);
        EXPECT_LE(a[i].delay, 30);
    }
}

TEST(ComposeWaveTest, StopsAtTheTicketLimit)
{
    DirRig rig;
    Pcg32 rng(1);
    std::array<SpawnTicket, MAX_TICKETS> tickets{};
    EXPECT_EQ(composeWave(makeWave(1000, {rig.grunt}, {0}), rig.archetypes, rng, tickets), MAX_TICKETS);
}

// ---- Spawn queue -------------------------------------------------------------------------

TEST_F(DirectorTest, TheWaveSpawnsItsTicketsAtTheWavesSpawnPoints)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].waves[0].spawn_points = {1};
    rig.setup(def);
    rig.hero().ground.x = 0.0F;
    rig.step();
    EXPECT_EQ(rig.enemies(), 3);
    rig.world.forEachActor(
        [](ActorHandle, const Actor& actor)
        {
            if (actor.team != Team::ENEMY) return;
            EXPECT_FLOAT_EQ(actor.ground.x, 100.0F);
            EXPECT_TRUE(actor.combat.present);
            EXPECT_EQ(actor.combat.hp, 10);
        });
}

TEST_F(DirectorTest, ThePerTickCapLimitsSpawnsAndTheRestWait)
{
    rig.settings.spawn_cap_per_tick = 2;
    startFirstEncounter();
    EXPECT_EQ(rig.enemies(), 2);
    EXPECT_EQ(rig.director.ticket_count, 1U);
    rig.step();
    EXPECT_EQ(rig.enemies(), 3);
    EXPECT_EQ(rig.director.ticket_count, 0U);
}

TEST_F(DirectorTest, TheLiveCapHoldsSpawnsBackUntilSomeoneDies)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].waves[0] = makeWave(5, {rig.grunt}, {0});
    rig.setup(def);
    rig.settings.live_cap = 3;
    rig.hero().ground.x = 0.0F;
    rig.step();
    EXPECT_EQ(rig.enemies(), 3);
    EXPECT_EQ(rig.director.ticket_count, 2U);
    rig.step();
    EXPECT_EQ(rig.enemies(), 3); // still capped

    rig.stepWith(
        [&]
        {
            bool done = false;
            rig.world.forEachActor(
                [&](ActorHandle handle, Actor& actor)
                {
                    if (actor.team == Team::ENEMY && !done)
                    {
                        actor.combat.hp = 0;
                        rig.world.events.defeated.push(Defeated{handle, ActorHandle{}});
                        done = true;
                    }
                });
        });
    EXPECT_EQ(rig.enemies(), 3); // one despawned, one spawned from the queue
    EXPECT_EQ(rig.director.ticket_count, 1U);
}

TEST_F(DirectorTest, TicketDelaysAreHonoured)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].waves[0].delay_min = 3;
    def.encounters[0].waves[0].delay_max = 3;
    rig.setup(def);
    rig.hero().ground.x = 0.0F;
    rig.step(); // wave starts: tickets wait 3 ticks
    EXPECT_EQ(rig.enemies(), 0);
    rig.step();
    rig.step();
    EXPECT_EQ(rig.enemies(), 0);
    rig.step();
    EXPECT_EQ(rig.enemies(), 3);
}

TEST_F(DirectorTest, AFullActorPoolLeavesTicketsQueuedWithoutCrashing)
{
    for (std::size_t i = rig.world.actorCount(); i < MAX_ACTORS; ++i)
        rig.world.spawn(Actor{});
    ASSERT_EQ(rig.world.actorCount(), MAX_ACTORS);
    startFirstEncounter();
    rig.step();
    EXPECT_EQ(rig.enemies(), 0);
    EXPECT_EQ(rig.director.ticket_count, 3U);
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
}

// ---- Flow --------------------------------------------------------------------------------

TEST_F(DirectorTest, ALockNarrowsTheBoundsAndTheClearRestoresThem)
{
    startFirstEncounter();
    EXPECT_TRUE(rig.director.gates_closed);
    EXPECT_TRUE(rig.director.camera_lock.active);
    EXPECT_FLOAT_EQ(rig.director.camera_lock.min_x, -300.0F);
    EXPECT_FLOAT_EQ(rig.director.camera_lock.max_x, 300.0F);
    EXPECT_FLOAT_EQ(rig.world.bounds.min.x, -300.0F);
    EXPECT_FLOAT_EQ(rig.world.bounds.max.x, 300.0F);
    EXPECT_FLOAT_EQ(rig.world.bounds.max.y, 200.0F); // z is untouched
}

TEST_F(DirectorTest, AClearedWaveWaitsExactlyItsBreatherThenStartsTheNext)
{
    startFirstEncounter();
    rig.stepKillingAll(); // wave 0 cleared: breather of 5
    EXPECT_EQ(rig.director.phase, DirectorPhase::BREATHER);
    EXPECT_EQ(rig.enemies(), 0);
    for (int tick = 1; tick <= 4; ++tick)
    {
        rig.step();
        EXPECT_EQ(rig.director.phase, DirectorPhase::BREATHER) << "tick " << tick;
        EXPECT_EQ(rig.world.events.waves_started.size(), 0U);
    }
    rig.step();
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
    ASSERT_EQ(rig.world.events.waves_started.size(), 1U);
    EXPECT_EQ(rig.world.events.waves_started[0].wave, 1U);
    EXPECT_EQ(rig.enemies(), 3);
}

TEST_F(DirectorTest, AZeroBreatherStartsTheNextWaveOnTheSameTick)
{
    ArenaDef def = rig.defaultArena();
    def.encounters[0].waves[0].breather = 0;
    rig.setup(def);
    startFirstEncounter();
    rig.stepKillingAll();
    EXPECT_EQ(rig.director.phase, DirectorPhase::FIGHTING);
    EXPECT_EQ(rig.director.wave, 1U);
}

TEST_F(DirectorTest, ClearingTheLastWaveReleasesTheLockAndAdvancesTheCursor)
{
    startFirstEncounter();
    rig.stepKillingAll();
    for (int i = 0; i < 5; ++i)
        rig.step();
    ASSERT_EQ(rig.director.wave, 1U);
    rig.stepKillingAll();
    ASSERT_EQ(rig.world.events.encounters_cleared.size(), 1U);
    EXPECT_EQ(rig.world.events.encounters_cleared[0].encounter, 0U);
    EXPECT_EQ(rig.director.cursor, 1U);
    EXPECT_EQ(rig.director.phase, DirectorPhase::WAITING);
    EXPECT_FALSE(rig.director.gates_closed);
    EXPECT_FALSE(rig.director.camera_lock.active);
    EXPECT_FLOAT_EQ(rig.world.bounds.min.x, -1000.0F);
    EXPECT_FLOAT_EQ(rig.world.bounds.max.x, 1000.0F);
    EXPECT_EQ(rig.world.events.arenas_cleared.size(), 0U);
}

TEST_F(DirectorTest, TheWholeArenaCompletesAndReportsOnce)
{
    startFirstEncounter();
    rig.stepKillingAll();
    for (int i = 0; i < 5; ++i)
        rig.step();
    rig.stepKillingAll();
    rig.hero().ground.x = 500.0F;
    rig.step();
    ASSERT_EQ(rig.world.events.encounters_started.size(), 1U);
    EXPECT_EQ(rig.world.events.encounters_started[0].encounter, 1U);
    EXPECT_FLOAT_EQ(rig.world.bounds.min.x, 200.0F);
    EXPECT_EQ(rig.enemies(), 2);
    rig.stepKillingAll();
    EXPECT_EQ(rig.world.events.arenas_cleared.size(), 1U);
    EXPECT_EQ(rig.director.phase, DirectorPhase::DONE);
    for (int i = 0; i < 5; ++i)
    {
        rig.step();
        EXPECT_EQ(rig.world.events.arenas_cleared.size(), 0U); // reported exactly once
    }
}

TEST_F(DirectorTest, DefeatedEnemiesAreDespawnedButAPlayerIsNot)
{
    startFirstEncounter();
    ASSERT_EQ(rig.enemies(), 3);
    rig.stepWith(
        [&]
        {
            rig.hero().combat.hp = 0;
            rig.world.events.defeated.push(Defeated{rig.player, ActorHandle{}});
        });
    EXPECT_NE(rig.world.get(rig.player), nullptr);
    EXPECT_EQ(rig.enemies(), 3);
    rig.stepKillingAll();
    EXPECT_EQ(rig.enemies(), 0);
}

TEST_F(DirectorTest, AnUnknownArenaDoesNothing)
{
    startArena(rig.world, rig.director, rig.tables(), ArenaId{});
    EXPECT_EQ(rig.director.phase, DirectorPhase::DONE);
    rig.step();
    EXPECT_EQ(rig.enemies(), 0);
}

TEST_F(DirectorTest, DirectorEventsAreClearedByEndTick)
{
    startFirstEncounter();
    ASSERT_GT(rig.world.events.encounters_started.size(), 0U);
    rig.world.endTick();
    EXPECT_EQ(rig.world.events.encounters_started.size(), 0U);
    EXPECT_EQ(rig.world.events.waves_started.size(), 0U);
    EXPECT_EQ(rig.world.events.encounters_cleared.size(), 0U);
    EXPECT_EQ(rig.world.events.arenas_cleared.size(), 0U);
    EXPECT_EQ(rig.world.events.triggers.size(), 0U);
}

// ---- Determinism -------------------------------------------------------------------------

namespace
{
    std::vector<float> runScript()
    {
        DirRig rig;
        ArenaDef def = rig.defaultArena();
        def.encounters[0].waves[0] = makeWave(9, {rig.grunt, rig.brute}, {0, 1}, 4);
        def.encounters[0].waves[0].delay_max = 20;
        rig.setup(def);
        rig.settings.spawn_cap_per_tick = 2;
        rig.settings.live_cap = 4;
        rig.hero().ground = {-600.0F, 0.0F};
        for (int tick = 0; tick < 600; ++tick)
        {
            rig.hero().ground.x = std::min(600.0F, -600.0F + static_cast<float>(tick) * 3.0F);
            rig.stepWith(
                [&]
                {
                    if (tick % 17 == 0) rig.killEnemies();
                });
        }
        std::vector<float> out;
        out.push_back(static_cast<float>(rig.director.cursor));
        out.push_back(static_cast<float>(rig.director.wave));
        out.push_back(static_cast<float>(rig.director.phase));
        out.push_back(static_cast<float>(rig.director.ticket_count));
        rig.world.forEachActor(
            [&out](ActorHandle, const Actor& actor)
            {
                out.push_back(actor.ground.x);
                out.push_back(actor.ground.y);
                out.push_back(static_cast<float>(actor.combat.hp));
            });
        return out;
    }
} // namespace

TEST(DirectorDeterminismTest, TheSameScriptGivesTheSameWorld)
{
    const std::vector<float> first = runScript();
    const std::vector<float> second = runScript();
    EXPECT_EQ(first, second);
    EXPECT_GT(first.size(), 4U);
}
