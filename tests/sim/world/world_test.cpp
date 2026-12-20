#include <gtest/gtest.h>

#include <vector>

#include "sim/world/world.hpp"

using ns_2f2d::Actor;
using ns_2f2d::ActorHandle;
using ns_2f2d::MAX_ACTORS;
using ns_2f2d::Team;
using ns_2f2d::Vec2;
using ns_2f2d::World;

namespace
{
    Actor makeActor(float x, float z, Team team = Team::ENEMY)
    {
        Actor actor;
        actor.ground = {x, z};
        actor.team = team;
        return actor;
    }
} // namespace

TEST(WorldTest, StartsEmpty)
{
    World world;
    EXPECT_EQ(world.actorCount(), 0U);
    EXPECT_EQ(world.tick, 0U);
    EXPECT_FALSE(world.player.valid());
    EXPECT_TRUE(world.events.spawned.empty());
}

TEST(WorldTest, SpawnReturnsALiveHandleAndPushesAnEvent)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(10.0F, 20.0F, Team::PLAYER));
    ASSERT_TRUE(handle.valid());
    ASSERT_NE(world.get(handle), nullptr);
    EXPECT_EQ(world.get(handle)->ground, Vec2(10.0F, 20.0F));
    EXPECT_EQ(world.actorCount(), 1U);
    ASSERT_EQ(world.events.spawned.size(), 1U);
    EXPECT_EQ(world.events.spawned[0].actor, handle);
    EXPECT_EQ(world.events.spawned[0].team, Team::PLAYER);
}

TEST(WorldTest, SpawnSetsThePreviousPoseToTheCurrentPose)
{
    World world;
    Actor actor = makeActor(5.0F, 6.0F);
    actor.height = 3.0F;
    actor.previous_ground = {99.0F, 99.0F};
    const ActorHandle handle = world.spawn(actor);
    EXPECT_EQ(world.get(handle)->previous_ground, Vec2(5.0F, 6.0F));
    EXPECT_FLOAT_EQ(world.get(handle)->previous_height, 3.0F);
}

TEST(WorldTest, DespawnMakesTheHandleStaleAndPushesAnEvent)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(0.0F, 0.0F, Team::ENEMY));
    world.events.clear();
    EXPECT_TRUE(world.despawn(handle));
    EXPECT_EQ(world.get(handle), nullptr);
    EXPECT_EQ(world.actorCount(), 0U);
    ASSERT_EQ(world.events.despawned.size(), 1U);
    EXPECT_EQ(world.events.despawned[0].actor, handle);
    EXPECT_EQ(world.events.despawned[0].team, Team::ENEMY);
}

TEST(WorldTest, DespawningTwiceOrAnInvalidHandleIsANoOp)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(0.0F, 0.0F));
    EXPECT_TRUE(world.despawn(handle));
    world.events.clear();
    EXPECT_FALSE(world.despawn(handle));
    EXPECT_FALSE(world.despawn(ActorHandle{}));
    EXPECT_TRUE(world.events.despawned.empty());
}

TEST(WorldTest, DespawningThePlayerClearsThePlayerHandle)
{
    World world;
    world.player = world.spawn(makeActor(0.0F, 0.0F, Team::PLAYER));
    world.despawn(world.player);
    EXPECT_FALSE(world.player.valid());
}

TEST(WorldTest, SpawnWhenFullReturnsAnInvalidHandleAndChangesNothing)
{
    World world;
    for (std::uint32_t i = 0; i < MAX_ACTORS; ++i)
    {
        ASSERT_TRUE(world.spawn(makeActor(static_cast<float>(i), 0.0F)).valid());
    }
    world.events.clear();
    EXPECT_FALSE(world.spawn(makeActor(500.0F, 0.0F)).valid());
    EXPECT_EQ(world.actorCount(), MAX_ACTORS);
    EXPECT_TRUE(world.events.spawned.empty());
}

TEST(WorldTest, AReusedSlotGetsANewGeneration)
{
    World world;
    const ActorHandle first = world.spawn(makeActor(1.0F, 0.0F));
    world.despawn(first);
    const ActorHandle second = world.spawn(makeActor(2.0F, 0.0F));
    EXPECT_EQ(second.index, first.index);
    EXPECT_NE(second.generation, first.generation);
    EXPECT_EQ(world.get(first), nullptr);
    ASSERT_NE(world.get(second), nullptr);
    EXPECT_FLOAT_EQ(world.get(second)->ground.x, 2.0F);
}

TEST(WorldTest, ForEachActorVisitsInSlotOrder)
{
    World world;
    const ActorHandle a = world.spawn(makeActor(1.0F, 0.0F));
    const ActorHandle b = world.spawn(makeActor(2.0F, 0.0F));
    const ActorHandle c = world.spawn(makeActor(3.0F, 0.0F));
    world.despawn(b);
    const ActorHandle d = world.spawn(makeActor(4.0F, 0.0F)); // takes b's slot

    std::vector<ActorHandle> seen;
    world.forEachActor([&seen](ActorHandle handle, Actor&) { seen.push_back(handle); });
    ASSERT_EQ(seen.size(), 3U);
    EXPECT_EQ(seen[0], a);
    EXPECT_EQ(seen[1], d);
    EXPECT_EQ(seen[2], c);
    EXPECT_LT(seen[0].index, seen[1].index);
    EXPECT_LT(seen[1].index, seen[2].index);
}

TEST(WorldTest, DespawningWhileIteratingIsAllowed)
{
    World world;
    for (int i = 0; i < 5; ++i)
    {
        world.spawn(makeActor(static_cast<float>(i), 0.0F));
    }
    world.forEachActor(
        [&world](ActorHandle handle, Actor& actor)
        {
            if (actor.ground.x > 1.5F) world.despawn(handle);
        });
    EXPECT_EQ(world.actorCount(), 2U);
}

TEST(WorldTest, ConstForEachActorWorks)
{
    World world;
    world.spawn(makeActor(1.0F, 0.0F));
    const World& view = world;
    int count = 0;
    view.forEachActor([&count](ActorHandle, const Actor&) { ++count; });
    EXPECT_EQ(count, 1);
}

TEST(WorldTest, BeginTickCopiesPosesIntoThePreviousFields)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(1.0F, 2.0F));
    Actor* actor = world.get(handle);
    actor->ground = {10.0F, 20.0F};
    actor->height = 7.0F;
    EXPECT_EQ(actor->previous_ground, Vec2(1.0F, 2.0F));
    world.beginTick();
    EXPECT_EQ(actor->previous_ground, Vec2(10.0F, 20.0F));
    EXPECT_FLOAT_EQ(actor->previous_height, 7.0F);
}

TEST(WorldTest, EndTickClearsEventsAndAdvancesTheTick)
{
    World world;
    world.spawn(makeActor(0.0F, 0.0F));
    ASSERT_EQ(world.events.spawned.size(), 1U);
    world.endTick();
    EXPECT_TRUE(world.events.spawned.empty());
    EXPECT_EQ(world.tick, 1U);
    world.endTick();
    EXPECT_EQ(world.tick, 2U);
}

TEST(WorldTest, ResetClearsEverythingAndReseeds)
{
    World world(42);
    world.player = world.spawn(makeActor(0.0F, 0.0F, Team::PLAYER));
    const ActorHandle old = world.spawn(makeActor(1.0F, 0.0F));
    world.endTick();
    world.rng.nextU32();

    world.reset(42);
    EXPECT_EQ(world.actorCount(), 0U);
    EXPECT_EQ(world.tick, 0U);
    EXPECT_FALSE(world.player.valid());
    EXPECT_TRUE(world.events.spawned.empty());
    EXPECT_EQ(world.get(old), nullptr); // handles from before the reset stay stale

    World fresh(42);
    for (int i = 0; i < 4; ++i)
    {
        EXPECT_EQ(world.rng.nextU32(), fresh.rng.nextU32());
    }
}

TEST(WorldTest, TheSameSeedGivesTheSameRandomSequence)
{
    World a(7);
    World b(7);
    World c(8);
    EXPECT_EQ(a.rng.nextU32(), b.rng.nextU32());
    EXPECT_NE(World(7).rng.nextU32(), c.rng.nextU32());
}

TEST(WorldTest, EndTickAlsoClearsLandedEvents)
{
    World world;
    world.events.landed.push(ns_2f2d::Landed{ActorHandle{}});
    world.endTick();
    EXPECT_TRUE(world.events.landed.empty());
}

TEST(WorldTest, BoundsDefaultToEffectivelyUnboundedAndResetRestoresThat)
{
    World world;
    EXPECT_LT(world.bounds.min.x, -1.0e5F);
    EXPECT_GT(world.bounds.max.y, 1.0e5F);
    world.bounds = {{-10.0F, -10.0F}, {10.0F, 10.0F}};
    world.reset(1);
    EXPECT_LT(world.bounds.min.x, -1.0e5F);
}

TEST(WorldTest, NewActorsDefaultToNoIntentAndNoJump)
{
    const Actor actor;
    EXPECT_EQ(actor.intent.move, Vec2(0.0F, 0.0F));
    EXPECT_FALSE(actor.intent.jump);
    EXPECT_EQ(actor.jump_total, 0);
    EXPECT_TRUE(actor.solid);
    EXPECT_GT(actor.mass, 0.0F);
}
