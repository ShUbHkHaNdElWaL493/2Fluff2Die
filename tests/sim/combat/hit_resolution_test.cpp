#include <gtest/gtest.h>

#include "combat_test_support.hpp"

using namespace f2d_test;

namespace
{
    // An attacker (PLAYER, x = 0, facing right) in the middle of its jab and a defender (ENEMY) 40 units away
    struct HitTest : ::testing::Test
    {
            Rig rig;
            ActorHandle attacker = rig.spawnFighter(Team::PLAYER, 0.0F);
            ActorHandle defender = rig.spawnFighter(Team::ENEMY, 40.0F, 0.0F, Facing::LEFT);

            Actor& att()
            {
                return rig.at(attacker);
            }

            Actor& def()
            {
                return rig.at(defender);
            }

            void jabAt(int frame)
            {
                rig.setAttack(attacker, rig.jab, frame);
            }

            std::size_t hitCount() const
            {
                return rig.world.events.hits.size();
            }
    };
} // namespace

TEST_F(HitTest, HitsOnlyOnActiveFrames)
{
    for (int frame = 0; frame < 7; ++frame)
    {
        rig.world.events.clear();
        def().combat.hp = 100;
        def().combat.state = FighterState::LOCOMOTION;
        jabAt(frame);
        rig.resolve();
        const bool active = frame == 2 || frame == 3;
        EXPECT_EQ(hitCount(), active ? 1U : 0U) << "frame " << frame;
    }
}

TEST_F(HitTest, TheBoxIsMirroredByFacing)
{
    att().facing = Facing::LEFT;
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U); // defender stands on the right

    def().ground.x = -40.0F;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, ZThicknessLimitsTheReachAcrossTheLane)
{
    def().ground.y = 60.0F; // box half 20 + hurt half 14 = 34
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
    def().ground.y = 30.0F;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, HeightBandsFilterTheHit)
{
    jabAt(2); // hits ground and low air
    def().band = HeightBand::HIGH_AIR;
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
    def().band = HeightBand::LOW_AIR;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);

    // An anti-air box does not hit the ground
    rig.world.events.clear();
    def().band = HeightBand::GROUND;
    rig.setAttack(attacker, rig.anti, 2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
    def().band = HeightBand::HIGH_AIR;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, RawHeightNeverMatters)
{
    jabAt(2);
    def().height = 500.0F; // the band says ground, so the ground box connects
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, TeamsAreFiltered)
{
    jabAt(2);
    def().team = Team::PLAYER; // same team
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
    def().team = Team::NEUTRAL;
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
    def().team = Team::ENEMY;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, EnemiesHitThePlayerToo)
{
    att().team = Team::ENEMY;
    def().team = Team::PLAYER;
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, ActorsWithoutACombatBlockAreNeverHit)
{
    def().combat.present = false;
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
}

TEST_F(HitTest, OneHitPerMoveInstanceAndANewInstanceHitsAgain)
{
    jabAt(2);
    rig.resolve();
    rig.resolve();
    rig.setAttack(attacker, rig.jab, 3); // still the same instance
    att().combat.hit_count = 1;          // (setAttack resets it; restore the hit)
    att().combat.hit_list[0] = defender;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);

    jabAt(2); // a fresh instance clears the hit list
    def().combat.hp = 100;
    rig.resolve();
    EXPECT_EQ(hitCount(), 2U);
}

TEST_F(HitTest, InvulnerabilityBlocksTheHit)
{
    jabAt(2);
    rig.setAttack(defender, rig.ghost, 1); // invulnerable on 0..4
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
    EXPECT_EQ(def().combat.hp, 100);

    rig.setAttack(defender, rig.ghost, 5); // out of its invulnerable frames
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
}

TEST_F(HitTest, ArmorAbsorbsForReducedDamageWithoutStunOrKnockback)
{
    jabAt(2);
    rig.setAttack(defender, rig.heavy, 2); // armored on 0..6, one hit
    rig.resolve();
    ASSERT_EQ(hitCount(), 1U);
    EXPECT_TRUE(rig.world.events.hits[0].absorbed);
    EXPECT_EQ(rig.world.events.hits[0].damage, 5); // 10 * 0.5
    EXPECT_EQ(def().combat.hp, 95);
    EXPECT_EQ(def().combat.state, FighterState::ATTACK); // not interrupted
    EXPECT_FLOAT_EQ(def().velocity.x, 0.0F);
    EXPECT_EQ(def().combat.armor_hits_left, 0);
    ASSERT_EQ(rig.world.events.armor_absorbed.size(), 1U);
    EXPECT_EQ(rig.world.events.armor_absorbed[0].hits_left, 0);
}

TEST_F(HitTest, ArmorBreaksAfterItsBudgetAndOnlyCoversItsFrames)
{
    rig.setAttack(defender, rig.heavy, 2);
    jabAt(2);
    rig.resolve(); // absorbed, budget spent

    rig.world.events.clear();
    jabAt(2); // a new instance
    rig.resolve();
    ASSERT_EQ(hitCount(), 1U);
    EXPECT_FALSE(rig.world.events.hits[0].absorbed);
    EXPECT_EQ(def().combat.state, FighterState::HITSTUN);

    // Outside the armor frames (heavy has 9: armor on 0..6) a fresh armor budget does not help
    rig.world.events.clear();
    rig.setAttack(defender, rig.heavy, 8);
    def().combat.hp = 100;
    jabAt(2);
    rig.resolve();
    ASSERT_EQ(hitCount(), 1U);
    EXPECT_FALSE(rig.world.events.hits[0].absorbed);
}

TEST_F(HitTest, ArmorAndInvulnerabilityAreSeparate)
{
    const MoveDef& heavy = *rig.moves.get(rig.heavy);
    const MoveDef& ghost = *rig.moves.get(rig.ghost);
    EXPECT_TRUE(heavy.armoredAt(2));
    EXPECT_FALSE(heavy.invulnerableAt(2));
    EXPECT_TRUE(ghost.invulnerableAt(1));
    EXPECT_FALSE(ghost.armoredAt(1));

    jabAt(2);
    rig.setAttack(defender, rig.heavy, 2); // armored but not invulnerable: the hit lands, absorbed
    rig.resolve();
    ASSERT_EQ(hitCount(), 1U);
    EXPECT_TRUE(rig.world.events.hits[0].absorbed);
    EXPECT_LT(def().combat.hp, 100);
}

TEST_F(HitTest, ATradeLandsBothHits)
{
    jabAt(2);
    rig.setAttack(defender, rig.jab, 2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 2U);
    EXPECT_EQ(att().combat.hp, 90);
    EXPECT_EQ(def().combat.hp, 90);
    EXPECT_EQ(att().combat.state, FighterState::HITSTUN);
    EXPECT_EQ(def().combat.state, FighterState::HITSTUN);
}

TEST_F(HitTest, HitStopGoesToBothSidesWithTheirOwnValuesAndNeverShrinks)
{
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(att().combat.hitstop_ticks, 3);
    EXPECT_EQ(def().combat.hitstop_ticks, 4);

    rig.setAttack(attacker, rig.jab, 2);
    att().combat.hitstop_ticks = 5; // already frozen longer: the larger value stays
    def().combat.hp = 100;
    rig.resolve();
    EXPECT_EQ(att().combat.hitstop_ticks, 5);
}

TEST_F(HitTest, KnockbackFollowsTheAttackersFacing)
{
    jabAt(2);
    rig.resolve();
    EXPECT_FLOAT_EQ(def().velocity.x, 300.0F);

    rig.world.events.clear();
    att().facing = Facing::LEFT;
    def().ground.x = -40.0F;
    def().combat.hp = 100;
    jabAt(2);
    rig.resolve();
    EXPECT_FLOAT_EQ(def().velocity.x, -300.0F);
}

TEST_F(HitTest, TheDefenderTurnsToTheAttackerAndFlashes)
{
    def().facing = Facing::RIGHT;
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(def().facing, Facing::LEFT); // the attacker is on its left
    EXPECT_GT(def().flash_ticks, 0);
    EXPECT_EQ(def().combat.hitstun_ticks, 8);
}

TEST_F(HitTest, HpStopsAtZeroAndDefeatedIsPushedOnce)
{
    def().combat.hp = 4;
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(def().combat.hp, 0);
    ASSERT_EQ(rig.world.events.hits.size(), 1U);
    EXPECT_EQ(rig.world.events.hits[0].damage, 4); // only what was left
    ASSERT_EQ(rig.world.events.defeated.size(), 1U);
    EXPECT_EQ(rig.world.events.defeated[0].actor, defender);
    EXPECT_EQ(rig.world.events.defeated[0].by, attacker);

    jabAt(2); // a new instance cannot hit an actor with 0 hp
    rig.resolve();
    EXPECT_EQ(rig.world.events.hits.size(), 1U);
    EXPECT_EQ(rig.world.events.defeated.size(), 1U);
}

TEST_F(HitTest, ADefeatedActorCannotAttack)
{
    att().combat.hp = 0;
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
}

TEST_F(HitTest, TwoAttackersCannotBothFinishTheSameTarget)
{
    const ActorHandle second = rig.spawnFighter(Team::PLAYER, 0.0F, 5.0F);
    jabAt(2);
    rig.setAttack(second, rig.jab, 2);
    def().combat.hp = 5;
    rig.resolve();
    EXPECT_EQ(hitCount(), 1U);
    EXPECT_EQ(rig.world.events.defeated.size(), 1U);
}

TEST_F(HitTest, AFullHitListStopsFurtherHits)
{
    jabAt(2);
    att().combat.hit_count = MAX_HIT_LIST;
    for (auto& entry : att().combat.hit_list)
        entry = ActorHandle{9, 9}; // unrelated actors
    rig.resolve();
    EXPECT_EQ(hitCount(), 0U);
}

TEST_F(HitTest, OneMoveCanHitSeveralDefenders)
{
    const ActorHandle other = rig.spawnFighter(Team::ENEMY, 30.0F, 10.0F);
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(hitCount(), 2U);
    EXPECT_EQ(rig.world.events.hits[0].defender, defender);
    EXPECT_EQ(rig.world.events.hits[1].defender, other);
}

TEST_F(HitTest, EventsCarryTheRightDetails)
{
    jabAt(2);
    rig.resolve();
    ASSERT_EQ(rig.world.events.hits.size(), 1U);
    const HitConfirmed& hit = rig.world.events.hits[0];
    EXPECT_EQ(hit.attacker, attacker);
    EXPECT_EQ(hit.defender, defender);
    EXPECT_EQ(hit.move, rig.jab);
    EXPECT_EQ(hit.damage, 10);
    EXPECT_FALSE(hit.absorbed);
    ASSERT_EQ(rig.world.events.damage.size(), 1U);
    EXPECT_EQ(rig.world.events.damage[0].defender, defender);
    EXPECT_EQ(rig.world.events.damage[0].attacker, attacker);
    EXPECT_EQ(rig.world.events.damage[0].damage, 10);
    EXPECT_EQ(rig.world.events.armor_absorbed.size(), 0U);
    EXPECT_EQ(rig.world.events.defeated.size(), 0U);
}

TEST_F(HitTest, GettingHitEndsTheDefendersOwnMove)
{
    rig.setAttack(defender, rig.jab, 0); // startup: no armor
    jabAt(2);
    rig.resolve();
    EXPECT_EQ(def().combat.state, FighterState::HITSTUN);
    EXPECT_FALSE(def().combat.move.valid());
}
