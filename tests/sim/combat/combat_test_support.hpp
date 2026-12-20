#pragma once

#include "data/id_table.hpp"
#include "sim/combat/combat.hpp"
#include "sim/physics/physics.hpp"
#include "sim/world/world.hpp"

namespace f2d_test
{
    using namespace ns_2f2d;

    constexpr float DT = 1.0F / 60.0F;

    inline Hitbox makeBox(int first, int last, BandMask bands)
    {
        Hitbox box;
        box.frames = {first, last};
        box.offset = {30.0F, 0.0F};
        box.half = {20.0F, 20.0F};
        box.bands = bands;
        return box;
    }

    inline constexpr BandMask LOW_BANDS = static_cast<BandMask>((1U << 0U) | (1U << 1U)); // ground + low air

    // Small moves built in code, so the combat tests do not depend on data files.
    // jab:   7 frames (2 startup, 2 active at 2..3), 10 damage, hitstun 8, hit-stop 3 / 4, knockback 300
    // heavy: 9 frames (3 + 2 at 3..4 + 4), 20 damage, hitstun 12, hit-stop 6 / 8, armor on frames 0..6 (1 hit)
    // ghost: 5 frames (2 + 1 at 2 + 2), invulnerable on frames 0..4, no armor
    // anti:  jab-like, but its hitbox only reaches low and high air
    struct Rig
    {
            IdTable<MoveTag> moves;
            MoveId jab;
            MoveId heavy;
            MoveId ghost;
            MoveId anti;
            World world;
            CombatSettings settings;
            PhysicsSettings physics;

            Rig()
            {
                MoveDef jab_def;
                jab_def.startup = 2;
                jab_def.active = 2;
                jab_def.recovery = 3;
                jab_def.damage = 10;
                jab_def.hitstun = 8;
                jab_def.hitstop_attacker = 3;
                jab_def.hitstop_defender = 4;
                jab_def.knockback = {300.0F, 0.0F};
                jab_def.hitboxes = {makeBox(2, 3, LOW_BANDS)};
                jab = moves.add("jab", jab_def, {"test", "/jab"});

                MoveDef heavy_def;
                heavy_def.startup = 3;
                heavy_def.active = 2;
                heavy_def.recovery = 4;
                heavy_def.damage = 20;
                heavy_def.hitstun = 12;
                heavy_def.hitstop_attacker = 6;
                heavy_def.hitstop_defender = 8;
                heavy_def.knockback = {600.0F, 0.0F};
                heavy_def.hitboxes = {makeBox(3, 4, bandBit(HeightBand::GROUND))};
                heavy_def.has_armor = true;
                heavy_def.armor_frames = {0, 6};
                heavy_def.armor_hits = 1;
                heavy = moves.add("heavy", heavy_def, {"test", "/heavy"});

                MoveDef ghost_def;
                ghost_def.startup = 2;
                ghost_def.active = 1;
                ghost_def.recovery = 2;
                ghost_def.damage = 1;
                ghost_def.hitboxes = {makeBox(2, 2, bandBit(HeightBand::GROUND))};
                ghost_def.has_invuln = true;
                ghost_def.invuln_frames = {0, 4};
                ghost = moves.add("ghost", ghost_def, {"test", "/ghost"});

                MoveDef anti_def = *moves.get(jab);
                anti_def.hitboxes = {
                    makeBox(2, 3, static_cast<BandMask>(bandBit(HeightBand::LOW_AIR) | bandBit(HeightBand::HIGH_AIR)))};
                anti = moves.add("anti", anti_def, {"test", "/anti"});
            }

            // A fighter with the jab and heavy as its light and heavy moves
            ActorHandle spawnFighter(Team team, float x, float z = 0.0F, Facing facing = Facing::RIGHT)
            {
                Actor actor;
                actor.team = team;
                actor.ground = {x, z};
                actor.facing = facing;
                actor.combat.present = true;
                actor.combat.light_move = jab;
                actor.combat.heavy_move = heavy;
                return world.spawn(actor);
            }

            Actor& at(ActorHandle handle)
            {
                return *world.get(handle);
            }

            // Puts a fighter in the middle of a move
            void setAttack(ActorHandle handle, MoveId move, int frame)
            {
                CombatBlock& combat = at(handle).combat;
                combat.state = FighterState::ATTACK;
                combat.move = move;
                combat.move_frame = frame;
                combat.hit_count = 0;
                const MoveDef* def = moves.get(move);
                combat.armor_hits_left = def != nullptr && def->has_armor ? def->armor_hits : 0;
            }

            void resolve()
            {
                resolveCombat(world, moves, settings);
            }

            // One whole tick in the contract order; events stay readable until the next step
            void step()
            {
                world.events.clear();
                world.beginTick();
                updateFighters(world, moves);
                stepPhysics(world, physics, DT);
                resolveCombat(world, moves, settings);
                ++world.tick;
            }
    };
} // namespace f2d_test
