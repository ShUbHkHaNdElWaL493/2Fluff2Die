#include <gtest/gtest.h>

#include "sim/physics/physics.hpp"

using namespace ns_2f2d;

namespace
{
    constexpr float DT = 1.0F / 60.0F;
}

TEST(FrozenTest, AFrozenActorKeepsItsPositionAndItsVelocity)
{
    World world;
    Actor actor;
    actor.velocity = {300.0F, 100.0F};
    actor.frozen = true;
    const ActorHandle handle = world.spawn(actor);
    const PhysicsSettings settings;
    for (int i = 0; i < 10; ++i)
        stepPhysics(world, settings, DT);
    const Actor& frozen = *world.get(handle);
    EXPECT_FLOAT_EQ(frozen.ground.x, 0.0F);
    EXPECT_FLOAT_EQ(frozen.velocity.x, 300.0F); // not eaten by friction while frozen
    EXPECT_FLOAT_EQ(frozen.velocity.y, 100.0F);

    world.get(handle)->frozen = false;
    stepPhysics(world, settings, DT);
    EXPECT_GT(world.get(handle)->ground.x, 0.0F); // the saved velocity resumes
}

TEST(FrozenTest, AFrozenActorStillBlocksOthers)
{
    World world;
    Actor wall;
    wall.ground = {50.0F, 0.0F};
    wall.mass = 0.0F; // immovable, so only the collision itself is under test
    wall.frozen = true;
    world.spawn(wall);
    Actor walker;
    walker.ground = {0.0F, 0.0F};
    walker.intent.move = {1.0F, 0.0F};
    const ActorHandle handle = world.spawn(walker);
    const PhysicsSettings settings;
    for (int i = 0; i < 120; ++i)
        stepPhysics(world, settings, DT);
    EXPECT_LE(world.get(handle)->ground.x, 50.0F - 2.0F * 16.0F + 0.01F); // stopped at contact, not through
}

TEST(FrozenTest, TheJumpTimelinePausesWhileFrozen)
{
    World world;
    const ActorHandle handle = world.spawn(Actor{});
    const PhysicsSettings settings;
    world.get(handle)->intent.jump = true;
    stepPhysics(world, settings, DT);
    world.get(handle)->intent.jump = false;
    const int elapsed = world.get(handle)->jump_elapsed;
    const float height = world.get(handle)->height;

    world.get(handle)->frozen = true;
    for (int i = 0; i < 20; ++i)
        stepPhysics(world, settings, DT);
    EXPECT_EQ(world.get(handle)->jump_elapsed, elapsed);
    EXPECT_FLOAT_EQ(world.get(handle)->height, height);

    world.get(handle)->frozen = false;
    stepPhysics(world, settings, DT);
    EXPECT_EQ(world.get(handle)->jump_elapsed, elapsed + 1);
}
