#include <gtest/gtest.h>

#include <vector>

#include "sim/physics/altitude.hpp"
#include "sim/world/world.hpp"

using ns_2f2d::Actor;
using ns_2f2d::ActorHandle;
using ns_2f2d::bandForHeight;
using ns_2f2d::HeightBand;
using ns_2f2d::PhysicsSettings;
using ns_2f2d::updateAltitude;
using ns_2f2d::Vec2;
using ns_2f2d::World;

namespace
{
    constexpr float DT = 1.0F / 60.0F; // a 0.6 s jump is 36 ticks

    ActorHandle spawnJumper(World& world, float apex = 64.0F, float duration = 0.6F)
    {
        Actor actor;
        actor.jump_apex = apex;
        actor.jump_duration = duration;
        return world.spawn(actor);
    }

    // One tick of altitude; jump is the edge for this tick only
    void tick(World& world, ActorHandle handle, bool jump, const PhysicsSettings& settings = PhysicsSettings{})
    {
        world.get(handle)->intent.jump = jump;
        updateAltitude(world, settings, DT);
        world.get(handle)->intent.jump = false;
    }
} // namespace

TEST(AltitudeTest, BandBoundaries)
{
    const PhysicsSettings settings;
    EXPECT_EQ(bandForHeight(0.0F, settings), HeightBand::GROUND);
    EXPECT_EQ(bandForHeight(11.99F, settings), HeightBand::GROUND);
    EXPECT_EQ(bandForHeight(12.0F, settings), HeightBand::LOW_AIR);
    EXPECT_EQ(bandForHeight(79.99F, settings), HeightBand::LOW_AIR);
    EXPECT_EQ(bandForHeight(80.0F, settings), HeightBand::HIGH_AIR);
    EXPECT_EQ(bandForHeight(500.0F, settings), HeightBand::HIGH_AIR);
}

TEST(AltitudeTest, NoJumpWithoutAnIntent)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    for (int i = 0; i < 20; ++i)
    {
        tick(world, handle, false);
    }
    EXPECT_FLOAT_EQ(world.get(handle)->height, 0.0F);
    EXPECT_EQ(world.get(handle)->band, HeightBand::GROUND);
    EXPECT_TRUE(world.events.landed.empty());
}

TEST(AltitudeTest, TheJumpFollowsAParabolaWithItsPeakAtTheApex)
{
    World world;
    const ActorHandle handle = spawnJumper(world, 64.0F, 0.6F);
    std::vector<float> heights;
    for (int i = 0; i < 36; ++i)
    {
        tick(world, handle, i == 0);
        heights.push_back(world.get(handle)->height);
    }
    // heights[i] is the height after tick i + 1: peak at tick 18, back on the ground at tick 36
    EXPECT_FLOAT_EQ(heights[17], 64.0F);
    for (int i = 0; i < 17; ++i)
    {
        EXPECT_GT(heights[i], 0.0F);
        EXPECT_LT(heights[i], heights[i + 1]); // rising
    }
    for (int i = 17; i < 34; ++i)
    {
        EXPECT_GT(heights[i], heights[i + 1]); // falling
    }
    EXPECT_FLOAT_EQ(heights[35], 0.0F);
}

TEST(AltitudeTest, LandingPushesOneEventOnTheLastTickAndResetsTheState)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    for (int i = 0; i < 35; ++i)
    {
        tick(world, handle, i == 0);
        EXPECT_TRUE(world.events.landed.empty()) << "tick " << i + 1;
    }
    EXPECT_GT(world.get(handle)->height, 0.0F);
    tick(world, handle, false);
    ASSERT_EQ(world.events.landed.size(), 1U);
    EXPECT_EQ(world.events.landed[0].actor, handle);
    EXPECT_FLOAT_EQ(world.get(handle)->height, 0.0F);
    EXPECT_EQ(world.get(handle)->band, HeightBand::GROUND);
    EXPECT_EQ(world.get(handle)->jump_total, 0);
    tick(world, handle, false);
    EXPECT_EQ(world.events.landed.size(), 1U); // nothing more
}

TEST(AltitudeTest, TheBandFollowsTheHeight)
{
    World world;
    PhysicsSettings settings;
    const ActorHandle handle = spawnJumper(world, 100.0F, 0.6F); // apex above high_air_height
    bool saw_ground = false;
    bool saw_low = false;
    bool saw_high = false;
    for (int i = 0; i < 35; ++i)
    {
        tick(world, handle, i == 0, settings);
        const Actor* actor = world.get(handle);
        EXPECT_EQ(actor->band, bandForHeight(actor->height, settings));
        saw_ground |= actor->band == HeightBand::GROUND;
        saw_low |= actor->band == HeightBand::LOW_AIR;
        saw_high |= actor->band == HeightBand::HIGH_AIR;
    }
    EXPECT_TRUE(saw_ground && saw_low && saw_high);
    tick(world, handle, false, settings);
    EXPECT_EQ(world.get(handle)->band, HeightBand::GROUND);
}

TEST(AltitudeTest, ADefaultJumpStaysBelowHighAir)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    for (int i = 0; i < 36; ++i)
    {
        tick(world, handle, i == 0);
        EXPECT_NE(world.get(handle)->band, HeightBand::HIGH_AIR);
    }
}

TEST(AltitudeTest, AHeldJumpDoesNotDoubleJumpInTheAir)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    world.get(handle)->intent.jump = true;
    for (int i = 0; i < 36; ++i)
    {
        updateAltitude(world, PhysicsSettings{}, DT); // jump stays true the whole time
    }
    EXPECT_EQ(world.events.landed.size(), 1U); // one jump, not a restart every tick
}

TEST(AltitudeTest, ANewEdgeAfterLandingJumpsAgain)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    for (int i = 0; i < 36; ++i)
    {
        tick(world, handle, i == 0);
    }
    world.events.clear();
    tick(world, handle, false); // no edge: stays down
    EXPECT_FLOAT_EQ(world.get(handle)->height, 0.0F);
    tick(world, handle, true);
    EXPECT_GT(world.get(handle)->height, 0.0F);
}

TEST(AltitudeTest, AnEdgeInTheAirIsIgnored)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    tick(world, handle, true);
    for (int i = 0; i < 10; ++i)
    {
        tick(world, handle, true); // extra presses mid-air
    }
    EXPECT_EQ(world.get(handle)->jump_elapsed, 11); // the one timeline just kept running
}

TEST(AltitudeTest, GroundPositionAndVelocityAreUntouched)
{
    World world;
    Actor actor;
    actor.ground = {1.0F, 2.0F};
    actor.velocity = {5.0F, 6.0F};
    const ActorHandle handle = world.spawn(actor);
    for (int i = 0; i < 40; ++i)
    {
        tick(world, handle, i == 0);
    }
    EXPECT_EQ(world.get(handle)->ground, Vec2(1.0F, 2.0F));
    EXPECT_EQ(world.get(handle)->velocity, Vec2(5.0F, 6.0F));
}

TEST(AltitudeTest, ZeroOrNegativeDurationLandsAtOnce)
{
    for (const float duration : {0.0F, -1.0F})
    {
        World world;
        const ActorHandle handle = spawnJumper(world, 64.0F, duration);
        tick(world, handle, true);
        EXPECT_FLOAT_EQ(world.get(handle)->height, 0.0F);
        EXPECT_EQ(world.events.landed.size(), 1U);
        EXPECT_EQ(world.get(handle)->jump_total, 0);
    }
}

TEST(AltitudeTest, ZeroApexStaysOnTheGroundButStillLands)
{
    World world;
    const ActorHandle handle = spawnJumper(world, 0.0F, 0.6F);
    for (int i = 0; i < 36; ++i)
    {
        tick(world, handle, i == 0);
        EXPECT_FLOAT_EQ(world.get(handle)->height, 0.0F);
    }
    EXPECT_EQ(world.events.landed.size(), 1U);
}

TEST(AltitudeTest, NonPositiveDtDoesNothing)
{
    World world;
    const ActorHandle handle = spawnJumper(world);
    world.get(handle)->intent.jump = true;
    updateAltitude(world, PhysicsSettings{}, 0.0F);
    EXPECT_EQ(world.get(handle)->jump_total, 0);
}
