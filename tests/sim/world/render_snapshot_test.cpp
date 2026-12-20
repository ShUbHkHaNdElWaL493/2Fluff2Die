#include <gtest/gtest.h>

#include <memory>

#include "sim/world/render_snapshot.hpp"

using ns_2f2d::Actor;
using ns_2f2d::ActorHandle;
using ns_2f2d::captureSnapshot;
using ns_2f2d::Facing;
using ns_2f2d::interpolateSnapshot;
using ns_2f2d::MAX_ACTORS;
using ns_2f2d::RenderSnapshot;
using ns_2f2d::SnapshotBuffer;
using ns_2f2d::Team;
using ns_2f2d::Vec2;
using ns_2f2d::World;

namespace
{
    Actor makeActor(float x, float z, float height = 0.0F)
    {
        Actor actor;
        actor.ground = {x, z};
        actor.height = height;
        actor.sprite = 3;
        return actor;
    }

    // RenderSnapshot is a few KB; keep test copies off the stack
    std::unique_ptr<RenderSnapshot> makeSnapshot()
    {
        return std::make_unique<RenderSnapshot>();
    }
} // namespace

TEST(RenderSnapshotTest, CaptureCopiesEveryFieldInSlotOrder)
{
    World world;
    Actor first = makeActor(1.0F, 2.0F, 5.0F);
    first.sprite = 11;
    first.facing = Facing::LEFT;
    first.tint = {0.5F, 0.4F, 0.3F, 0.2F};
    first.flash_ticks = 2;
    const ActorHandle a = world.spawn(first);
    const ActorHandle b = world.spawn(makeActor(3.0F, 4.0F));
    world.endTick();
    world.endTick();

    auto snapshot = makeSnapshot();
    captureSnapshot(world, *snapshot);
    ASSERT_EQ(snapshot->count, 2U);
    EXPECT_EQ(snapshot->tick, 2U);
    EXPECT_EQ(snapshot->actors[0].handle, a);
    EXPECT_EQ(snapshot->actors[0].sprite, 11U);
    EXPECT_EQ(snapshot->actors[0].ground, Vec2(1.0F, 2.0F));
    EXPECT_FLOAT_EQ(snapshot->actors[0].height, 5.0F);
    EXPECT_EQ(snapshot->actors[0].facing, Facing::LEFT);
    EXPECT_FLOAT_EQ(snapshot->actors[0].tint.g, 0.4F);
    EXPECT_TRUE(snapshot->actors[0].flash);
    EXPECT_EQ(snapshot->actors[1].handle, b);
    EXPECT_FALSE(snapshot->actors[1].flash);
}

TEST(RenderSnapshotTest, CaptureOverwritesAnEarlierSnapshot)
{
    World world;
    world.spawn(makeActor(1.0F, 1.0F));
    world.spawn(makeActor(2.0F, 2.0F));
    auto snapshot = makeSnapshot();
    captureSnapshot(world, *snapshot);
    EXPECT_EQ(snapshot->count, 2U);
    world.reset(0);
    captureSnapshot(world, *snapshot);
    EXPECT_EQ(snapshot->count, 0U);
}

TEST(RenderSnapshotTest, TheCameraTargetFollowsThePlayer)
{
    World world;
    auto snapshot = makeSnapshot();
    captureSnapshot(world, *snapshot);
    EXPECT_EQ(snapshot->camera_target, Vec2(0.0F, 0.0F)); // no player yet

    Actor bucky = makeActor(120.0F, 40.0F);
    bucky.team = Team::PLAYER;
    world.player = world.spawn(bucky);
    captureSnapshot(world, *snapshot);
    EXPECT_EQ(snapshot->camera_target, Vec2(120.0F, 40.0F));
}

TEST(RenderSnapshotTest, InterpolationBlendsGroundAndHeight)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(0.0F, 0.0F, 0.0F));
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.get(handle)->ground = {10.0F, 20.0F};
    world.get(handle)->height = 8.0F;
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, 0.0F, *out);
    EXPECT_EQ(out->actors[0].ground, Vec2(0.0F, 0.0F));
    interpolateSnapshot(*previous, *current, 0.5F, *out);
    EXPECT_EQ(out->actors[0].ground, Vec2(5.0F, 10.0F));
    EXPECT_FLOAT_EQ(out->actors[0].height, 4.0F);
    interpolateSnapshot(*previous, *current, 1.0F, *out);
    EXPECT_EQ(out->actors[0].ground, Vec2(10.0F, 20.0F));
    EXPECT_FLOAT_EQ(out->actors[0].height, 8.0F);
}

TEST(RenderSnapshotTest, AlphaIsClamped)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(0.0F, 0.0F));
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.get(handle)->ground = {10.0F, 0.0F};
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, -3.0F, *out);
    EXPECT_FLOAT_EQ(out->actors[0].ground.x, 0.0F);
    interpolateSnapshot(*previous, *current, 7.0F, *out);
    EXPECT_FLOAT_EQ(out->actors[0].ground.x, 10.0F);
}

TEST(RenderSnapshotTest, OtherFieldsComeFromTheCurrentSnapshot)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(0.0F, 0.0F));
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.get(handle)->facing = Facing::LEFT;
    world.get(handle)->sprite = 9;
    world.get(handle)->flash_ticks = 1;
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, 0.5F, *out);
    EXPECT_EQ(out->actors[0].facing, Facing::LEFT);
    EXPECT_EQ(out->actors[0].sprite, 9U);
    EXPECT_TRUE(out->actors[0].flash);
}

TEST(RenderSnapshotTest, ANewActorIsDrawnAtItsCurrentPose)
{
    World world;
    world.spawn(makeActor(0.0F, 0.0F));
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.spawn(makeActor(50.0F, 60.0F));
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, 0.25F, *out);
    ASSERT_EQ(out->count, 2U);
    EXPECT_EQ(out->actors[1].ground, Vec2(50.0F, 60.0F));
}

TEST(RenderSnapshotTest, ADespawnedActorDisappears)
{
    World world;
    const ActorHandle gone = world.spawn(makeActor(1.0F, 0.0F));
    const ActorHandle stays = world.spawn(makeActor(2.0F, 0.0F));
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.despawn(gone);
    world.get(stays)->ground = {4.0F, 0.0F};
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, 0.5F, *out);
    ASSERT_EQ(out->count, 1U);
    EXPECT_EQ(out->actors[0].handle, stays);
    EXPECT_FLOAT_EQ(out->actors[0].ground.x, 3.0F); // matched past the vanished slot
}

TEST(RenderSnapshotTest, AReusedSlotDoesNotSlideInFromTheOldActor)
{
    World world;
    const ActorHandle old = world.spawn(makeActor(0.0F, 0.0F));
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.despawn(old);
    const ActorHandle fresh = world.spawn(makeActor(100.0F, 100.0F)); // same slot, new generation
    ASSERT_EQ(fresh.index, old.index);
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, 0.5F, *out);
    ASSERT_EQ(out->count, 1U);
    EXPECT_EQ(out->actors[0].ground, Vec2(100.0F, 100.0F));
}

TEST(RenderSnapshotTest, TheCameraTargetIsBlended)
{
    World world;
    Actor bucky = makeActor(0.0F, 0.0F);
    bucky.team = Team::PLAYER;
    world.player = world.spawn(bucky);
    auto previous = makeSnapshot();
    auto current = makeSnapshot();
    captureSnapshot(world, *previous);
    world.get(world.player)->ground = {40.0F, 20.0F};
    captureSnapshot(world, *current);

    auto out = makeSnapshot();
    interpolateSnapshot(*previous, *current, 0.5F, *out);
    EXPECT_EQ(out->camera_target, Vec2(20.0F, 10.0F));
}

TEST(SnapshotBufferTest, TheFirstCaptureFillsBothSnapshots)
{
    World world;
    Actor bucky = makeActor(30.0F, 0.0F);
    bucky.team = Team::PLAYER;
    world.player = world.spawn(bucky);
    SnapshotBuffer buffer;
    buffer.capture(world);
    EXPECT_EQ(buffer.previous().count, 1U);
    EXPECT_EQ(buffer.current().count, 1U);

    auto out = makeSnapshot();
    buffer.interpolated(0.5F, *out);
    EXPECT_EQ(out->actors[0].ground, Vec2(30.0F, 0.0F)); // nothing to blend from: no slide from the origin
    EXPECT_EQ(out->camera_target, Vec2(30.0F, 0.0F));
}

TEST(SnapshotBufferTest, CaptureRotatesPreviousAndCurrent)
{
    World world;
    const ActorHandle handle = world.spawn(makeActor(0.0F, 0.0F));
    SnapshotBuffer buffer;
    buffer.capture(world);
    world.get(handle)->ground = {10.0F, 0.0F};
    world.endTick();
    buffer.capture(world);
    EXPECT_FLOAT_EQ(buffer.previous().actors[0].ground.x, 0.0F);
    EXPECT_FLOAT_EQ(buffer.current().actors[0].ground.x, 10.0F);
    EXPECT_EQ(buffer.current().tick, 1U);

    world.get(handle)->ground = {30.0F, 0.0F};
    world.endTick();
    buffer.capture(world);
    EXPECT_FLOAT_EQ(buffer.previous().actors[0].ground.x, 10.0F);
    EXPECT_FLOAT_EQ(buffer.current().actors[0].ground.x, 30.0F);

    auto out = makeSnapshot();
    buffer.interpolated(0.5F, *out);
    EXPECT_FLOAT_EQ(out->actors[0].ground.x, 20.0F);
}

TEST(SnapshotBufferTest, AFullWorldFits)
{
    World world;
    for (std::uint32_t i = 0; i < MAX_ACTORS; ++i)
    {
        ASSERT_TRUE(world.spawn(makeActor(static_cast<float>(i), 0.0F)).valid());
    }
    SnapshotBuffer buffer;
    buffer.capture(world);
    buffer.capture(world);
    auto out = makeSnapshot();
    buffer.interpolated(0.5F, *out);
    ASSERT_EQ(out->count, MAX_ACTORS);
    EXPECT_FLOAT_EQ(out->actors[MAX_ACTORS - 1].ground.x, static_cast<float>(MAX_ACTORS - 1));
}
