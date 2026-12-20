#include <gtest/gtest.h>

#include <cmath>

#include "combat_test_support.hpp"

using namespace f2d_test;

TEST(CombatStepTest, AJabLandsOnTheExpectedTickAndHitStopStretchesTheRecovery)
{
    Rig rig;
    const ActorHandle attacker = rig.spawnFighter(Team::PLAYER, 0.0F);
    const ActorHandle defender = rig.spawnFighter(Team::ENEMY, 40.0F, 0.0F, Facing::LEFT);
    int hit_tick = 0;
    int hits_total = 0;
    int end_tick = 0;
    for (int tick = 1; tick <= 14; ++tick)
    {
        rig.at(attacker).intent.light_attack = tick == 1;
        rig.step();
        if (rig.world.events.hits.size() > 0 && hit_tick == 0) hit_tick = tick;
        hits_total += static_cast<int>(rig.world.events.hits.size());
        if (end_tick == 0 && tick > 1 && rig.at(attacker).combat.state == FighterState::LOCOMOTION) end_tick = tick;
        if (tick == 6)
        {
            EXPECT_EQ(rig.at(attacker).combat.move_frame, 2) << "attacker frozen";
        }
        if (tick == 7)
        {
            EXPECT_EQ(rig.at(attacker).combat.move_frame, 3);
        }
    }
    EXPECT_EQ(hit_tick, 3);   // frame 0 on tick 1, first active frame (2) on tick 3
    EXPECT_EQ(hits_total, 1); // the second active frame cannot hit again
    EXPECT_EQ(end_tick, 11);  // 7 frames + 3 ticks of hit-stop + the tick the move ends on
    EXPECT_EQ(rig.at(defender).combat.hp, 90);
}

TEST(CombatStepTest, KnockbackMovesTheDefenderOnlyAfterItsFreeze)
{
    Rig rig;
    const ActorHandle attacker = rig.spawnFighter(Team::PLAYER, 0.0F);
    const ActorHandle defender = rig.spawnFighter(Team::ENEMY, 40.0F, 0.0F, Facing::LEFT);
    for (int tick = 1; tick <= 8; ++tick)
    {
        rig.at(attacker).intent.light_attack = tick == 1;
        rig.step();
        if (tick >= 3 && tick <= 7)
        {
            EXPECT_FLOAT_EQ(rig.at(defender).ground.x, 40.0F) << "tick " << tick; // hit on 3, frozen 4..7
        }
    }
    EXPECT_GT(rig.at(defender).ground.x, 40.0F); // tick 8: moving
    EXPECT_FALSE(rig.at(defender).frozen);
}

TEST(CombatStepTest, AHitAttackerLosesItsRootedMoveButKeepsTheWorldConsistent)
{
    Rig rig;
    const ActorHandle a = rig.spawnFighter(Team::PLAYER, 0.0F);
    const ActorHandle b = rig.spawnFighter(Team::ENEMY, 40.0F, 0.0F, Facing::LEFT);
    for (int tick = 1; tick <= 3; ++tick)
    {
        rig.at(a).intent.light_attack = tick == 1;
        rig.at(b).intent.light_attack = tick == 1;
        rig.step();
    }
    EXPECT_EQ(rig.at(a).combat.hp, 90); // both jabbed on tick 1: a trade on tick 3
    EXPECT_EQ(rig.at(b).combat.hp, 90);
    EXPECT_EQ(rig.at(a).combat.state, FighterState::HITSTUN);
}

namespace
{
    struct Snapshot
    {
            std::vector<float> values;
            bool operator==(const Snapshot& o) const
            {
                return values == o.values;
            }
    };

    // Scripted brawl: three fighters, intents derived from the tick number only
    Snapshot runBrawl(int ticks)
    {
        Rig rig;
        rig.world.bounds = {{-300.0F, -100.0F}, {300.0F, 100.0F}};
        const ActorHandle p = rig.spawnFighter(Team::PLAYER, -50.0F);
        const ActorHandle e1 = rig.spawnFighter(Team::ENEMY, 60.0F, 10.0F, Facing::LEFT);
        const ActorHandle e2 = rig.spawnFighter(Team::ENEMY, 120.0F, -20.0F, Facing::LEFT);
        for (int tick = 0; tick < ticks; ++tick)
        {
            Intent& player = rig.at(p).intent;
            player.move = {std::sin(static_cast<float>(tick) * 0.05F), std::cos(static_cast<float>(tick) * 0.03F)};
            player.light_attack = tick % 23 == 0;
            player.heavy_attack = tick % 71 == 0;
            player.jump = tick % 97 == 0;
            rig.at(e1).intent.move = {-0.5F, 0.0F};
            rig.at(e1).intent.light_attack = tick % 31 == 0;
            rig.at(e2).intent.move = {-1.0F, std::sin(static_cast<float>(tick) * 0.07F)};
            rig.at(e2).intent.heavy_attack = tick % 53 == 0;
            rig.step();
            for (const ActorHandle h : {p, e1, e2})
            {
                const Actor& a = rig.at(h);
                EXPECT_GE(a.combat.hp, 0);
                EXPECT_LE(a.combat.hp, a.combat.max_hp);
            }
        }
        Snapshot out;
        for (const ActorHandle h : {p, e1, e2})
        {
            const Actor& a = rig.at(h);
            out.values.insert(out.values.end(),
                              {a.ground.x, a.ground.y, a.height, static_cast<float>(a.combat.hp),
                               static_cast<float>(a.combat.state), static_cast<float>(a.combat.move_frame)});
        }
        return out;
    }
} // namespace

TEST(CombatStepTest, AScriptedBrawlIsDeterministicAndFighting)
{
    const Snapshot first = runBrawl(600);
    const Snapshot second = runBrawl(600);
    EXPECT_TRUE(first == second);
    // Someone actually got hurt, so the run exercised combat and not just movement
    float total_hp = 0.0F;
    for (std::size_t i = 3; i < first.values.size(); i += 6)
        total_hp += first.values[i];
    EXPECT_LT(total_hp, 300.0F);
}
