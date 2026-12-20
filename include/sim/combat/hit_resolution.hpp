#pragma once

#include "data/id_table.hpp"
#include "sim/combat/combat_settings.hpp"
#include "sim/combat/move_table.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    /**
     * Step e of the tick (ARCHITECTURE 1.5 and 3.4), after physics:
     *  1. collect every live hitbox (an attacker in ATTACK on a frame inside the box's range,
     *     x offset mirrored by facing);
     *  2. test them against hurtboxes, in slot order, filtering by team (an attacker never
     *     hits its own team or NEUTRAL), the move's already-hit list, the defender's
     *     invulnerability, the defender's height band and the ground-plane overlap;
     *  3. apply all the hits found, so two fighters that hit each other on the same tick
     *     both land (a trade).
     *
     * Applying a hit: armor (separate from invulnerability) absorbs it for reduced damage,
     * with no hitstun or knockback; otherwise full damage, hitstun (which ends the defender's
     * own move), knockback along the attacker's facing, and the defender turns to face the
     * attacker. Both sides get hit-stop and the defender flashes. Pushes HitConfirmed,
     * DamageTaken, ArmorAbsorbed and Defeated. A 0 hp actor cannot be hit.
     */
    void resolveCombat(World& world, const IdTable<MoveTag>& moves, const CombatSettings& settings);
} // namespace ns_2f2d
