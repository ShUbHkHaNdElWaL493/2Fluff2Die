#include "sim/combat/hit_resolution.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr std::size_t MAX_PENDING_HITS = 256;

        struct Fighter
        {
                ActorHandle handle;
                Actor* actor = nullptr;
        };

        struct PendingHit
        {
                ActorHandle attacker;
                ActorHandle defender;
                MoveId move;
                float direction = 1.0F; // +1 when the attacker faced right when the hit was found
        };

        bool alreadyHit(const CombatBlock& attacker, ActorHandle defender)
        {
            for (int i = 0; i < attacker.hit_count; ++i)
            {
                if (attacker.hit_list[static_cast<std::size_t>(i)] == defender) return true;
            }
            return false;
        }

        bool overlaps(const Vec2& center, const Vec2& half, const Actor& defender)
        {
            const Vec2 reach = half + defender.combat.hurt_half;
            return std::abs(defender.ground.x - center.x) <= reach.x &&
                   std::abs(defender.ground.y - center.y) <= reach.y;
        }

        bool isInvulnerable(const Actor& defender, const IdTable<MoveTag>& moves)
        {
            const CombatBlock& combat = defender.combat;
            if (combat.state != FighterState::ATTACK) return false;
            const MoveDef* move = moves.get(combat.move);
            return move != nullptr && move->invulnerableAt(combat.move_frame);
        }

        bool isArmored(const Actor& defender, const IdTable<MoveTag>& moves)
        {
            const CombatBlock& combat = defender.combat;
            if (combat.state != FighterState::ATTACK || combat.armor_hits_left <= 0) return false;
            const MoveDef* move = moves.get(combat.move);
            return move != nullptr && move->armoredAt(combat.move_frame);
        }

        // Finds the first hitbox of `move` that connects with `defender`, if any
        bool connects(const Actor& attacker, const MoveDef& move, const Actor& defender)
        {
            const float direction = attacker.facing == Facing::RIGHT ? 1.0F : -1.0F;
            for (const Hitbox& box : move.hitboxes)
            {
                if (!box.frames.contains(attacker.combat.move_frame)) continue;
                if ((box.bands & bandBit(defender.band)) == 0) continue;
                const Vec2 center{attacker.ground.x + box.offset.x * direction, attacker.ground.y + box.offset.y};
                if (overlaps(center, box.half, defender)) return true;
            }
            return false;
        }

        void applyHit(World& world, const PendingHit& hit, const IdTable<MoveTag>& moves,
                      const CombatSettings& settings)
        {
            Actor* attacker = world.get(hit.attacker);
            Actor* defender = world.get(hit.defender);
            const MoveDef* move = moves.get(hit.move);
            if (attacker == nullptr || defender == nullptr || move == nullptr) return;
            CombatBlock& attack_block = attacker->combat;
            CombatBlock& defend_block = defender->combat;
            // Skip a hit on someone already defeated this tick, or one the hit list has no room for
            if (defend_block.hp <= 0 || attack_block.hit_count >= MAX_HIT_LIST) return;
            attack_block.hit_list[static_cast<std::size_t>(attack_block.hit_count++)] = hit.defender;

            const bool absorbed = isArmored(*defender, moves);
            int damage = move->damage;
            if (absorbed)
            {
                damage =
                    std::max(1, static_cast<int>(std::floor(static_cast<float>(damage) * settings.armor_damage_scale)));
                --defend_block.armor_hits_left;
            }
            damage = std::min(damage, defend_block.hp);
            defend_block.hp -= damage;

            if (!absorbed)
            {
                defend_block.state = FighterState::HITSTUN;
                defend_block.hitstun_ticks = move->hitstun;
                defend_block.move = MoveId{};
                defender->velocity = {move->knockback.x * hit.direction, move->knockback.y};
                defender->facing = attacker->ground.x >= defender->ground.x ? Facing::RIGHT : Facing::LEFT;
            }
            defend_block.hitstop_ticks = std::max(defend_block.hitstop_ticks, move->hitstop_defender);
            attack_block.hitstop_ticks = std::max(attack_block.hitstop_ticks, move->hitstop_attacker);
            defender->flash_ticks = std::max(defender->flash_ticks, std::max(move->hitstop_defender, 1) + 4);

            world.events.hits.push(HitConfirmed{hit.attacker, hit.defender, hit.move, damage, absorbed});
            world.events.damage.push(DamageTaken{hit.defender, hit.attacker, damage});
            if (absorbed)
                world.events.armor_absorbed.push(
                    ArmorAbsorbed{hit.defender, hit.attacker, defend_block.armor_hits_left});
            if (defend_block.hp <= 0) world.events.defeated.push(Defeated{hit.defender, hit.attacker});
        }
    } // namespace

    void resolveCombat(World& world, const IdTable<MoveTag>& moves, const CombatSettings& settings)
    {
        std::array<Fighter, MAX_ACTORS> fighters{};
        std::size_t fighter_count = 0;
        world.forEachActor(
            [&](ActorHandle handle, Actor& actor)
            {
                if (actor.combat.present) fighters[fighter_count++] = Fighter{handle, &actor};
            });

        std::array<PendingHit, MAX_PENDING_HITS> pending{};
        std::size_t pending_count = 0;
        for (std::size_t a = 0; a < fighter_count; ++a)
        {
            const Actor& attacker = *fighters[a].actor;
            const CombatBlock& attack_block = attacker.combat;
            if (attack_block.state != FighterState::ATTACK || attack_block.hp <= 0) continue;
            const MoveDef* move = moves.get(attack_block.move);
            if (move == nullptr) continue;

            for (std::size_t d = 0; d < fighter_count; ++d)
            {
                const Actor& defender = *fighters[d].actor;
                if (d == a || defender.combat.hp <= 0) continue;
                if (attacker.team == defender.team || defender.team == Team::NEUTRAL) continue;
                if (alreadyHit(attack_block, fighters[d].handle)) continue;
                if (isInvulnerable(defender, moves)) continue;
                if (!connects(attacker, *move, defender)) continue;

                if (pending_count == MAX_PENDING_HITS)
                {
                    LOG_WARN("Combat: too many hits in one tick, dropping the rest");
                    break;
                }
                pending[pending_count++] = PendingHit{fighters[a].handle, fighters[d].handle, attack_block.move,
                                                      attacker.facing == Facing::RIGHT ? 1.0F : -1.0F};
            }
        }

        for (std::size_t i = 0; i < pending_count; ++i)
        {
            applyHit(world, pending[i], moves, settings);
        }
    }
} // namespace ns_2f2d
