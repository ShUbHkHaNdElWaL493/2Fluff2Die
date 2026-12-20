#include <gtest/gtest.h>

#include <vector>

#include "sim/physics/physics.hpp"
#include "sim/world/render_snapshot.hpp"
#include "sim/world/world.hpp"

using ns_2f2d::Actor;
using ns_2f2d::ActorHandle;
using ns_2f2d::HeightBand;
using ns_2f2d::PhysicsSettings;
using ns_2f2d::RenderSnapshot;
using ns_2f2d::SnapshotBuffer;
using ns_2f2d::stepPhysics;
using ns_2f2d::World;

namespace
{
    constexpr float DT = 1.0F / 60.0F;

    // A scripted run: a crowd in a walled arena, random intents and jumps from the world's own RNG
    void runScript(World& world, int ticks)
    {
        world.bounds = {{-300.0F, -150.0F}, {300.0F, 150.0F}};
        for (int i = 0; i < 20; ++i)
        {
            Actor actor;
            actor.ground = {world.rng.rangeF(-250.0F, 250.0F), world.rng.rangeF(-120.0F, 120.0F)};
            actor.mass = i % 7 == 0 ? 0.0F : 1.0F + static_cast<float>(i % 3);
            world.spawn(actor);
        }
        const PhysicsSettings settings;
        for (int t = 0; t < ticks; ++t)
        {
            world.beginTick();
            world.forEachActor(
                [&world](ActorHandle, Actor& actor)
                {
                    actor.intent.move = {world.rng.rangeF(-1.0F, 1.0F), world.rng.rangeF(-1.0F, 1.0F)};
                    actor.intent.jump = world.rng.chance(0.02F);
                });
            stepPhysics(world, settings, DT);
            world.endTick();
        }
    }

    std::vector<float> fingerprint(const World& world)
    {
        std::vector<float> values;
        world.forEachActor(
            [&values](ActorHandle, const Actor& actor)
            {
                values.insert(values.end(),
                              {actor.ground.x, actor.ground.y, actor.velocity.x, actor.velocity.y, actor.height,
                               static_cast<float>(actor.band), static_cast<float>(actor.jump_elapsed)});
            });
        return values;
    }
} // namespace

TEST(PhysicsStepTest, RunsGroundAndAltitudeInOneCall)
{
    World world;
    Actor actor;
    actor.intent.move = {1.0F, 0.0F};
    actor.intent.jump = true;
    const ActorHandle handle = world.spawn(actor);
    stepPhysics(world, PhysicsSettings{}, DT);
    EXPECT_GT(world.get(handle)->ground.x, 0.0F);
    EXPECT_GT(world.get(handle)->height, 0.0F);
}

TEST(PhysicsStepTest, ASixHundredTickScriptIsDeterministic)
{
    World first(1234);
    World second(1234);
    runScript(first, 600);
    runScript(second, 600);
    EXPECT_EQ(fingerprint(first), fingerprint(second));

    World other(999);
    runScript(other, 600);
    EXPECT_NE(fingerprint(first), fingerprint(other));
}

TEST(PhysicsStepTest, EveryActorEndsInsideTheArena)
{
    World world(5);
    runScript(world, 600);
    world.forEachActor(
        [](ActorHandle, const Actor& actor)
        {
            EXPECT_GE(actor.ground.x, -300.0F + actor.radius - 1e-3F);
            EXPECT_LE(actor.ground.x, 300.0F - actor.radius + 1e-3F);
            EXPECT_GE(actor.ground.y, -150.0F + actor.radius - 1e-3F);
            EXPECT_LE(actor.ground.y, 150.0F - actor.radius + 1e-3F);
        });
}

TEST(PhysicsStepTest, LandedEventsLiveForOneTickOnly)
{
    World world;
    Actor actor;
    actor.jump_duration = 0.0F; // lands on the same tick
    actor.intent.jump = true;
    world.spawn(actor);
    world.beginTick();
    stepPhysics(world, PhysicsSettings{}, DT);
    EXPECT_EQ(world.events.landed.size(), 1U);
    world.endTick();
    EXPECT_TRUE(world.events.landed.empty());
}

TEST(PhysicsStepTest, InterpolatedMovementAndJumpAreSmooth)
{
    World world;
    Actor actor;
    actor.intent.move = {1.0F, 0.0F};
    const ActorHandle handle = world.spawn(actor);
    SnapshotBuffer buffer;
    for (int t = 0; t < 20; ++t)
    {
        world.beginTick();
        world.get(handle)->intent.jump = t == 10;
        stepPhysics(world, PhysicsSettings{}, DT);
        buffer.capture(world);
        world.endTick();
    }

    // Tick 20 is mid-rise (10 ticks into the jump): sweeping alpha never goes backwards
    auto out = std::make_unique<RenderSnapshot>();
    float last_x = -1.0F;
    float last_height = -1.0F;
    for (int step = 0; step <= 10; ++step)
    {
        buffer.interpolated(static_cast<float>(step) / 10.0F, *out);
        EXPECT_GE(out->actors[0].ground.x, last_x);
        EXPECT_GE(out->actors[0].height, last_height);
        last_x = out->actors[0].ground.x;
        last_height = out->actors[0].height;
    }
    EXPECT_NEAR(last_x, world.get(handle)->ground.x, 1e-4F);
    EXPECT_NEAR(last_height, world.get(handle)->height, 1e-4F);
}
