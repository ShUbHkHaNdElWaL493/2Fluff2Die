#include "sim/combat/fighter_fsm.hpp"

#include <algorithm>

namespace ns_2f2d
{
    namespace
    {
        constexpr float FACING_DEADZONE = 0.1F;

        void root(Actor& actor)
        {
            actor.intent.move = {0.0F, 0.0F};
            actor.intent.jump = false;
        }

        void startMove(CombatBlock& combat, MoveId id, const MoveDef& move)
        {
            combat.state = FighterState::ATTACK;
            combat.move = id;
            combat.move_frame = 0;
            combat.hit_count = 0;
            combat.armor_hits_left = move.has_armor ? move.armor_hits : 0;
        }

        void updateLocomotion(Actor& actor, const IdTable<MoveTag>& moves)
        {
            CombatBlock& combat = actor.combat;
            if (actor.intent.move.x > FACING_DEADZONE)
                actor.facing = Facing::RIGHT;
            else if (actor.intent.move.x < -FACING_DEADZONE)
                actor.facing = Facing::LEFT;

            const bool grounded = actor.band == HeightBand::GROUND && actor.jump_total == 0;
            if (!grounded || combat.hp <= 0) return;

            // Heavy wins if both edges land on the same tick
            const MoveId wanted = actor.intent.heavy_attack   ? combat.heavy_move
                                  : actor.intent.light_attack ? combat.light_move
                                                              : MoveId{};
            if (const MoveDef* move = moves.get(wanted))
            {
                startMove(combat, wanted, *move);
                root(actor);
            }
        }

        void updateFighter(Actor& actor, const IdTable<MoveTag>& moves)
        {
            CombatBlock& combat = actor.combat;
            actor.flash_ticks = std::max(actor.flash_ticks - 1, 0);

            actor.frozen = combat.hitstop_ticks > 0;
            if (actor.frozen)
            {
                --combat.hitstop_ticks;
                return;
            }

            if (combat.state == FighterState::HITSTUN)
            {
                if (combat.hitstun_ticks > 0)
                {
                    --combat.hitstun_ticks;
                    root(actor);
                    return;
                }
                combat.state = FighterState::LOCOMOTION;
            }

            if (combat.state == FighterState::ATTACK)
            {
                const MoveDef* move = moves.get(combat.move);
                if (move != nullptr && ++combat.move_frame < move->totalFrames())
                {
                    root(actor);
                    return;
                }
                combat.state = FighterState::LOCOMOTION;
            }

            updateLocomotion(actor, moves);
        }
    } // namespace

    void updateFighters(World& world, const IdTable<MoveTag>& moves)
    {
        world.forEachActor(
            [&moves](ActorHandle, Actor& actor)
            {
                if (actor.combat.present) updateFighter(actor, moves);
            });
    }
} // namespace ns_2f2d
