#include <gtest/gtest.h>

#include "combat_test_support.hpp"

using namespace f2d_test;

namespace
{
    struct FsmTest : ::testing::Test
    {
            Rig rig;
            ActorHandle handle = rig.spawnFighter(Team::PLAYER, 0.0F);

            Actor& actor()
            {
                return rig.at(handle);
            }

            void update()
            {
                updateFighters(rig.world, rig.moves);
            }
    };
} // namespace

TEST_F(FsmTest, AttackEdgeStartsTheMoveAndRootsTheActor)
{
    actor().intent.light_attack = true;
    actor().intent.move = {1.0F, 0.5F};
    actor().intent.jump = true;
    update();
    EXPECT_EQ(actor().combat.state, FighterState::ATTACK);
    EXPECT_EQ(actor().combat.move, rig.jab);
    EXPECT_EQ(actor().combat.move_frame, 0);
    EXPECT_FLOAT_EQ(actor().intent.move.x, 0.0F);
    EXPECT_FLOAT_EQ(actor().intent.move.y, 0.0F);
    EXPECT_FALSE(actor().intent.jump);
}

TEST_F(FsmTest, HeavyEdgeStartsTheHeavyAndWinsOverLight)
{
    actor().intent.light_attack = true;
    actor().intent.heavy_attack = true;
    update();
    EXPECT_EQ(actor().combat.move, rig.heavy);
    EXPECT_EQ(actor().combat.armor_hits_left, 1);
}

TEST_F(FsmTest, TheMoveLastsExactlyItsTotalFrames)
{
    actor().intent.light_attack = true;
    update(); // tick 1: frame 0
    actor().intent.light_attack = false;
    for (int frame = 1; frame <= 6; ++frame)
    {
        update();
        EXPECT_EQ(actor().combat.state, FighterState::ATTACK) << "frame " << frame;
        EXPECT_EQ(actor().combat.move_frame, frame);
    }
    update(); // the 7th frame after the start: the move (7 frames) is over
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);
}

TEST_F(FsmTest, AnEdgeDuringAMoveIsIgnored)
{
    actor().intent.light_attack = true;
    update();
    update();
    update();
    EXPECT_EQ(actor().combat.move_frame, 2); // not restarted
}

TEST_F(FsmTest, AttackCanStartOnTheTickTheLastMoveEnds)
{
    rig.setAttack(handle, rig.jab, 6);
    actor().intent.light_attack = true;
    update();
    EXPECT_EQ(actor().combat.state, FighterState::ATTACK);
    EXPECT_EQ(actor().combat.move_frame, 0);
}

TEST_F(FsmTest, NoAttackWhileAirborne)
{
    actor().band = HeightBand::LOW_AIR;
    actor().intent.light_attack = true;
    update();
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);

    actor().band = HeightBand::GROUND;
    actor().jump_total = 36; // mid jump, even if the band is still ground
    update();
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);
}

TEST_F(FsmTest, NoAttackInHitstunOrAtZeroHp)
{
    actor().combat.state = FighterState::HITSTUN;
    actor().combat.hitstun_ticks = 5;
    actor().intent.light_attack = true;
    update();
    EXPECT_EQ(actor().combat.state, FighterState::HITSTUN);

    actor().combat.state = FighterState::LOCOMOTION;
    actor().combat.hp = 0;
    update();
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);
}

TEST_F(FsmTest, FacingFollowsTheMoveIntentButNotDuringAnAttack)
{
    actor().intent.move = {-1.0F, 0.0F};
    update();
    EXPECT_EQ(actor().facing, Facing::LEFT);
    actor().intent.move = {0.05F, 0.0F}; // inside the dead zone
    update();
    EXPECT_EQ(actor().facing, Facing::LEFT);
    actor().intent.move = {1.0F, 0.0F};
    update();
    EXPECT_EQ(actor().facing, Facing::RIGHT);

    actor().intent.light_attack = true;
    actor().intent.move = {1.0F, 0.0F};
    update();
    actor().intent.light_attack = false;
    actor().intent.move = {-1.0F, 0.0F};
    update();
    EXPECT_EQ(actor().facing, Facing::RIGHT); // rooted: no turning mid-move
}

TEST_F(FsmTest, HitStopFreezesTheMoveForExactlyThatManyTicks)
{
    rig.setAttack(handle, rig.jab, 2);
    actor().combat.hitstop_ticks = 3;
    for (int i = 0; i < 3; ++i)
    {
        update();
        EXPECT_TRUE(actor().frozen);
        EXPECT_EQ(actor().combat.move_frame, 2);
    }
    update();
    EXPECT_FALSE(actor().frozen);
    EXPECT_EQ(actor().combat.move_frame, 3);
}

TEST_F(FsmTest, HitStopDoesNotConsumeHitstun)
{
    actor().combat.state = FighterState::HITSTUN;
    actor().combat.hitstun_ticks = 4;
    actor().combat.hitstop_ticks = 2;
    update();
    update();
    EXPECT_EQ(actor().combat.hitstun_ticks, 4);
    update();
    EXPECT_EQ(actor().combat.hitstun_ticks, 3);
}

TEST_F(FsmTest, HitstunCountsDownThenReturnsToLocomotion)
{
    actor().combat.state = FighterState::HITSTUN;
    actor().combat.hitstun_ticks = 2;
    actor().intent.move = {1.0F, 0.0F};
    update();
    EXPECT_EQ(actor().combat.state, FighterState::HITSTUN);
    EXPECT_FLOAT_EQ(actor().intent.move.x, 0.0F); // rooted
    update();
    EXPECT_EQ(actor().combat.state, FighterState::HITSTUN);
    update();
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);
}

TEST_F(FsmTest, AnUnknownMoveIdIsHarmless)
{
    actor().combat.state = FighterState::ATTACK;
    actor().combat.move = MoveId{};
    update();
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);

    actor().combat.light_move = MoveId{};
    actor().intent.light_attack = true;
    update();
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);
}

TEST_F(FsmTest, AnActorWithoutACombatBlockIsUntouched)
{
    actor().combat.present = false;
    actor().frozen = true;
    actor().flash_ticks = 5;
    actor().intent.light_attack = true;
    actor().intent.move = {1.0F, 0.0F};
    update();
    EXPECT_TRUE(actor().frozen);
    EXPECT_EQ(actor().flash_ticks, 5);
    EXPECT_EQ(actor().combat.state, FighterState::LOCOMOTION);
    EXPECT_FLOAT_EQ(actor().intent.move.x, 1.0F);
}

TEST_F(FsmTest, FlashCountsDown)
{
    actor().flash_ticks = 2;
    update();
    update();
    update();
    EXPECT_EQ(actor().flash_ticks, 0);
}
