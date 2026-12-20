#include <gtest/gtest.h>

#include "combat_test_support.hpp"
#include "sim/world/render_snapshot.hpp"

using namespace f2d_test;

TEST(CombatWorldTest, EndTickClearsTheCombatQueues)
{
    World world;
    const ActorHandle a = world.spawn(Actor{});
    world.events.hits.push(HitConfirmed{a, a, MoveId{}, 1, false});
    world.events.damage.push(DamageTaken{a, a, 1});
    world.events.armor_absorbed.push(ArmorAbsorbed{a, a, 0});
    world.events.defeated.push(Defeated{a, a});
    world.endTick();
    EXPECT_EQ(world.events.hits.size(), 0U);
    EXPECT_EQ(world.events.damage.size(), 0U);
    EXPECT_EQ(world.events.armor_absorbed.size(), 0U);
    EXPECT_EQ(world.events.defeated.size(), 0U);
}

TEST(CombatWorldTest, CombatBlockDefaultsToAbsentAndIdle)
{
    const Actor actor;
    EXPECT_FALSE(actor.combat.present);
    EXPECT_FALSE(actor.frozen);
    EXPECT_EQ(actor.combat.state, FighterState::LOCOMOTION);
    EXPECT_FALSE(actor.combat.light_move.valid());
    EXPECT_FALSE(actor.intent.light_attack);
    EXPECT_FALSE(actor.intent.heavy_attack);
}

TEST(CombatWorldTest, SnapshotHealthIsTheFractionOrMinusOne)
{
    World world;
    Actor prop;
    world.spawn(prop);
    Actor fighter;
    fighter.combat.present = true;
    fighter.combat.max_hp = 80;
    fighter.combat.hp = 20;
    world.spawn(fighter);

    RenderSnapshot snapshot;
    captureSnapshot(world, snapshot);
    ASSERT_EQ(snapshot.count, 2U);
    EXPECT_FLOAT_EQ(snapshot.actors[0].health, -1.0F);
    EXPECT_FLOAT_EQ(snapshot.actors[1].health, 0.25F);
}
