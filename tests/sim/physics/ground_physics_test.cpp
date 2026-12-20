#include <gtest/gtest.h>

#include <cmath>

#include "sim/physics/ground_physics.hpp"
#include "sim/world/world.hpp"

using ns_2f2d::Actor;
using ns_2f2d::ActorHandle;
using ns_2f2d::HeightBand;
using ns_2f2d::PhysicsSettings;
using ns_2f2d::updateGroundPhysics;
using ns_2f2d::Vec2;
using ns_2f2d::World;

namespace
{
    constexpr float DT = 1.0F / 60.0F;

    Actor makeActor(float x, float z)
    {
        Actor actor;
        actor.ground = {x, z};
        return actor;
    }

    void run(World& world, int ticks, const PhysicsSettings& settings = PhysicsSettings{})
    {
        for (int i = 0; i < ticks; ++i)
        {
            updateGroundPhysics(world, settings, DT);
        }
    }
} // namespace

TEST(GroundPhysicsTest, AcceleratesToTopSpeedAndNoFurther)
{
    World world;
    Actor actor = makeActor(0.0F, 0.0F);
    actor.intent.move = {1.0F, 0.0F};
    const ActorHandle handle = world.spawn(actor);

    run(world, 6); // 40 units/s gained per tick: 240 after six
    EXPECT_NEAR(world.get(handle)->velocity.x, 240.0F, 1e-3F);
    run(world, 1);
    EXPECT_NEAR(world.get(handle)->velocity.x, 260.0F, 1e-3F);
    run(world, 10);
    EXPECT_NEAR(world.get(handle)->velocity.x, 260.0F, 1e-3F);
}

TEST(GroundPhysicsTest, ZIsSlowerThanXByTheLaneRatio)
{
    World world;
    Actor actor = makeActor(0.0F, 0.0F);
    actor.intent.move = {0.0F, 1.0F};
    const ActorHandle handle = world.spawn(actor);
    run(world, 30);
    EXPECT_NEAR(world.get(handle)->velocity.y, 260.0F * 0.6F, 1e-3F);
    EXPECT_NEAR(world.get(handle)->velocity.x, 0.0F, 1e-6F);
}

TEST(GroundPhysicsTest, DiagonalsAreNotFaster)
{
    World world;
    Actor actor = makeActor(0.0F, 0.0F);
    actor.intent.move = {1.0F, 1.0F}; // longer than 1: limited
    const ActorHandle handle = world.spawn(actor);
    run(world, 30);
    const float root_half = std::sqrt(0.5F);
    EXPECT_NEAR(world.get(handle)->velocity.x, 260.0F * root_half, 1e-2F);
    EXPECT_NEAR(world.get(handle)->velocity.y, 260.0F * 0.6F * root_half, 1e-2F);
    EXPECT_LT(glm::length(world.get(handle)->velocity), 260.0F);
}

TEST(GroundPhysicsTest, AnOverlongIntentIsLimitedToLengthOne)
{
    World world;
    Actor actor = makeActor(0.0F, 0.0F);
    actor.intent.move = {5.0F, 0.0F};
    const ActorHandle handle = world.spawn(actor);
    run(world, 30);
    EXPECT_NEAR(world.get(handle)->velocity.x, 260.0F, 1e-3F);
}

TEST(GroundPhysicsTest, FrictionStopsWithoutOvershooting)
{
    World world;
    Actor actor = makeActor(0.0F, 0.0F);
    actor.velocity = {100.0F, 0.0F};
    const ActorHandle handle = world.spawn(actor);
    run(world, 1); // friction 3000 / 60 = 50 per tick
    EXPECT_NEAR(world.get(handle)->velocity.x, 50.0F, 1e-3F);
    run(world, 1);
    EXPECT_FLOAT_EQ(world.get(handle)->velocity.x, 0.0F);
    run(world, 5);
    EXPECT_FLOAT_EQ(world.get(handle)->velocity.x, 0.0F);
}

TEST(GroundPhysicsTest, PositionIntegratesVelocityTimesDt)
{
    World world;
    Actor actor = makeActor(10.0F, 20.0F);
    actor.velocity = {260.0F, 0.0F};
    actor.intent.move = {1.0F, 0.0F};
    const ActorHandle handle = world.spawn(actor);
    run(world, 1);
    EXPECT_NEAR(world.get(handle)->ground.x, 10.0F + 260.0F / 60.0F, 1e-3F);
    EXPECT_FLOAT_EQ(world.get(handle)->ground.y, 20.0F);
}

TEST(GroundPhysicsTest, ActorsStayInsideTheBoundsAndSlideAlongWalls)
{
    World world;
    world.bounds = {{-100.0F, -50.0F}, {100.0F, 50.0F}};
    Actor actor = makeActor(90.0F, 0.0F);
    actor.intent.move = {1.0F, 0.5F};
    const ActorHandle handle = world.spawn(actor);
    run(world, 10);
    const Actor* a = world.get(handle);
    EXPECT_FLOAT_EQ(a->ground.x, 100.0F - 16.0F); // the wall minus the radius
    EXPECT_FLOAT_EQ(a->velocity.x, 0.0F);         // the wall-normal velocity is lost
    EXPECT_GT(a->ground.y, 0.0F);                 // the rest slides along the wall
    EXPECT_GT(a->velocity.y, 0.0F);

    run(world, 300);
    EXPECT_FLOAT_EQ(world.get(handle)->ground.y, 50.0F - 16.0F); // and stops at the corner
    EXPECT_FLOAT_EQ(world.get(handle)->ground.x, 100.0F - 16.0F);
}

TEST(GroundPhysicsTest, LowerBoundsClampToo)
{
    World world;
    world.bounds = {{-100.0F, -50.0F}, {100.0F, 50.0F}};
    Actor actor = makeActor(-90.0F, -40.0F);
    actor.intent.move = {-1.0F, -1.0F};
    const ActorHandle handle = world.spawn(actor);
    run(world, 120);
    EXPECT_FLOAT_EQ(world.get(handle)->ground.x, -100.0F + 16.0F);
    EXPECT_FLOAT_EQ(world.get(handle)->ground.y, -50.0F + 16.0F);
}

TEST(GroundPhysicsTest, AnArenaSmallerThanTheActorCentersIt)
{
    World world;
    world.bounds = {{-10.0F, -10.0F}, {10.0F, 10.0F}}; // diameter 32 does not fit in 20
    const ActorHandle handle = world.spawn(makeActor(5.0F, 5.0F));
    run(world, 1);
    EXPECT_FLOAT_EQ(world.get(handle)->ground.x, 0.0F);
    EXPECT_FLOAT_EQ(world.get(handle)->ground.y, 0.0F);
}

TEST(GroundPhysicsTest, EqualMassesShareTheOverlap)
{
    World world;
    const ActorHandle a = world.spawn(makeActor(0.0F, 0.0F));
    const ActorHandle b = world.spawn(makeActor(20.0F, 0.0F)); // radii 16 + 16: overlap 12
    run(world, 1);
    EXPECT_NEAR(world.get(a)->ground.x, -6.0F, 1e-4F);
    EXPECT_NEAR(world.get(b)->ground.x, 26.0F, 1e-4F);
}

TEST(GroundPhysicsTest, AHeavierActorMovesLess)
{
    World world;
    Actor heavy = makeActor(0.0F, 0.0F);
    heavy.mass = 3.0F;
    const ActorHandle a = world.spawn(heavy);
    const ActorHandle b = world.spawn(makeActor(20.0F, 0.0F));
    run(world, 1);
    EXPECT_NEAR(world.get(a)->ground.x, -3.0F, 1e-4F);
    EXPECT_NEAR(world.get(b)->ground.x, 29.0F, 1e-4F);
}

TEST(GroundPhysicsTest, AnImmovableActorNeverMoves)
{
    World world;
    Actor pillar = makeActor(0.0F, 0.0F);
    pillar.mass = 0.0F;
    const ActorHandle a = world.spawn(pillar);
    const ActorHandle b = world.spawn(makeActor(20.0F, 0.0F));
    run(world, 1);
    EXPECT_FLOAT_EQ(world.get(a)->ground.x, 0.0F);
    EXPECT_NEAR(world.get(b)->ground.x, 32.0F, 1e-4F);
}

TEST(GroundPhysicsTest, TwoImmovableActorsAreLeftAlone)
{
    World world;
    Actor pillar = makeActor(0.0F, 0.0F);
    pillar.mass = 0.0F;
    const ActorHandle a = world.spawn(pillar);
    pillar.ground = {10.0F, 0.0F};
    const ActorHandle b = world.spawn(pillar);
    run(world, 3);
    EXPECT_FLOAT_EQ(world.get(a)->ground.x, 0.0F);
    EXPECT_FLOAT_EQ(world.get(b)->ground.x, 10.0F);
}

TEST(GroundPhysicsTest, CoincidentActorsSeparateTheSameWayEveryTime)
{
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        World world;
        const ActorHandle a = world.spawn(makeActor(5.0F, 5.0F));
        const ActorHandle b = world.spawn(makeActor(5.0F, 5.0F));
        run(world, 1);
        EXPECT_NEAR(world.get(a)->ground.x, -11.0F, 1e-4F); // the earlier slot goes left
        EXPECT_NEAR(world.get(b)->ground.x, 21.0F, 1e-4F);
        EXPECT_FLOAT_EQ(world.get(a)->ground.y, 5.0F);
    }
}

TEST(GroundPhysicsTest, ANonSolidActorIsPassedThrough)
{
    World world;
    Actor ghost = makeActor(0.0F, 0.0F);
    ghost.solid = false;
    const ActorHandle a = world.spawn(ghost);
    const ActorHandle b = world.spawn(makeActor(5.0F, 0.0F));
    run(world, 3);
    EXPECT_FLOAT_EQ(world.get(a)->ground.x, 0.0F);
    EXPECT_FLOAT_EQ(world.get(b)->ground.x, 5.0F);
}

namespace
{
    // A fast mover aimed at an immovable pillar: 7000 units/s is 116 units per tick, far more
    // than the 20 units of the two radii together
    World makeBulletWorld(float* mover_x, ActorHandle* mover)
    {
        World world;
        Actor pillar = makeActor(0.0F, 0.0F);
        pillar.mass = 0.0F;
        pillar.radius = 10.0F;
        world.spawn(pillar);
        Actor bullet = makeActor(-100.0F, 0.0F);
        bullet.radius = 10.0F;
        bullet.move_speed = 7000.0F;
        bullet.velocity = {7000.0F, 0.0F};
        bullet.intent.move = {1.0F, 0.0F};
        *mover = world.spawn(bullet);
        *mover_x = 0.0F;
        return world;
    }
} // namespace

TEST(GroundPhysicsTest, SubSteppingStopsAFastActorFromTunneling)
{
    float x = 0.0F;
    ActorHandle mover;
    World world = makeBulletWorld(&x, &mover);
    run(world, 1);
    EXPECT_NEAR(world.get(mover)->ground.x, -20.0F, 1e-3F); // stopped on the near side
}

TEST(GroundPhysicsTest, WithoutSubStepsTheSameActorWouldTunnel)
{
    float x = 0.0F;
    ActorHandle mover;
    World world = makeBulletWorld(&x, &mover);
    PhysicsSettings single;
    single.max_substeps = 1;
    run(world, 1, single);
    EXPECT_GT(world.get(mover)->ground.x, 0.0F); // proves the test above exercises sub-stepping
}

TEST(GroundPhysicsTest, HeightAndBandNeverChangeGroundMotionOrCollision)
{
    World grounded;
    World airborne;
    for (World* world : {&grounded, &airborne})
    {
        Actor pillar = makeActor(60.0F, 0.0F);
        pillar.mass = 0.0F;
        world->spawn(pillar);
        Actor mover = makeActor(-40.0F, 0.0F);
        mover.intent.move = {1.0F, 0.0F}; // straight at the pillar
        if (world == &airborne)
        {
            mover.height = 50.0F;
            mover.band = HeightBand::HIGH_AIR;
        }
        world->spawn(mover);
    }
    run(grounded, 60);
    run(airborne, 60);

    Vec2 ground_pos;
    Vec2 air_pos;
    grounded.forEachActor([&ground_pos](ActorHandle, Actor& actor) { ground_pos = actor.ground; });
    airborne.forEachActor([&air_pos](ActorHandle, Actor& actor) { air_pos = actor.ground; });
    EXPECT_EQ(ground_pos, air_pos);
    EXPECT_NEAR(air_pos.x, 60.0F - 32.0F, 1e-3F); // the airborne mover was still blocked by the pillar
}

TEST(GroundPhysicsTest, EmptyWorldAndNonPositiveDtAreHarmless)
{
    World empty;
    updateGroundPhysics(empty, PhysicsSettings{}, DT);

    World world;
    Actor actor = makeActor(1.0F, 2.0F);
    actor.velocity = {5.0F, 6.0F};
    actor.intent.move = {1.0F, 0.0F};
    const ActorHandle handle = world.spawn(actor);
    updateGroundPhysics(world, PhysicsSettings{}, 0.0F);
    updateGroundPhysics(world, PhysicsSettings{}, -1.0F);
    EXPECT_EQ(world.get(handle)->ground, Vec2(1.0F, 2.0F));
    EXPECT_EQ(world.get(handle)->velocity, Vec2(5.0F, 6.0F));
}

TEST(GroundPhysicsTest, DespawnedActorsAreSkipped)
{
    World world;
    const ActorHandle gone = world.spawn(makeActor(0.0F, 0.0F));
    const ActorHandle stays = world.spawn(makeActor(100.0F, 0.0F));
    world.despawn(gone);
    world.get(stays)->intent.move = {1.0F, 0.0F};
    run(world, 5);
    EXPECT_GT(world.get(stays)->ground.x, 100.0F);
    EXPECT_EQ(world.actorCount(), 1U);
}
