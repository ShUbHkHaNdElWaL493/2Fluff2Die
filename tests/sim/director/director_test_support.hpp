#pragma once

#include <vector>

#include "sim/director/director.hpp"

namespace f2d_test
{
    using namespace ns_2f2d;

    inline WaveDef makeWave(int budget, const std::vector<ArchetypeId>& kinds, const std::vector<int>& points,
                            int breather = 0)
    {
        WaveDef wave;
        wave.budget = budget;
        for (const ArchetypeId id : kinds)
        {
            WaveEntry entry;
            entry.archetype.id = id;
            wave.entries.push_back(entry);
        }
        wave.spawn_points = points;
        wave.breather = breather;
        return wave;
    }

    // Two archetypes (grunt cost 1, brute cost 3) and one arena, built in code
    struct DirRig
    {
            IdTable<ArchetypeTag> archetypes;
            IdTable<ArenaTag> arenas;
            ArchetypeId grunt;
            ArchetypeId brute;
            ArenaId arena;
            World world{7};
            Director director;
            DirectorSettings settings;
            ActorHandle player;

            DirRig()
            {
                ArchetypeDef grunt_def;
                grunt_def.hp = 10;
                grunt_def.cost = 1;
                grunt_def.sprite = 3;
                grunt = archetypes.add("grunt", grunt_def, {"test", "/0"});
                ArchetypeDef brute_def;
                brute_def.hp = 30;
                brute_def.cost = 3;
                brute_def.sprite = 4;
                brute = archetypes.add("brute", brute_def, {"test", "/1"});

                Actor hero;
                hero.team = Team::PLAYER;
                hero.combat.present = true;
                player = world.spawn(hero);
                world.player = player;
                settings.spawn_cap_per_tick = 8;
                settings.live_cap = 8;
            }

            // encounter 0: x trigger at 0, lock -300..300, two waves of 3 grunts (breather 5 between);
            // encounter 1: x trigger at 500, lock 200..800, one wave of 2 grunts
            ArenaDef defaultArena() const
            {
                ArenaDef def;
                def.bounds_min = {-1000.0F, -200.0F};
                def.bounds_max = {1000.0F, 200.0F};
                def.spawn_points = {{-100.0F, 0.0F}, {100.0F, 0.0F}};
                EncounterDef first;
                first.x = 0.0F;
                first.lock_min_x = -300.0F;
                first.lock_max_x = 300.0F;
                first.waves = {makeWave(3, {grunt}, {0, 1}, 5), makeWave(3, {grunt}, {0, 1}, 0)};
                EncounterDef second;
                second.x = 500.0F;
                second.lock_min_x = 200.0F;
                second.lock_max_x = 800.0F;
                second.waves = {makeWave(2, {grunt}, {0, 1}, 0)};
                def.encounters = {first, second};
                return def;
            }

            void setup(const ArenaDef& def)
            {
                arenas = IdTable<ArenaTag>{};
                arena = arenas.add("test_arena", def, {"test", "/arena"});
                startArena(world, director, tables(), arena);
            }

            DirectorTables tables() const
            {
                return DirectorTables{arenas, archetypes};
            }

            Actor& hero()
            {
                return *world.get(player);
            }

            void step()
            {
                world.events.clear();
                updateDirector(world, director, tables(), settings);
            }

            // Runs `before` (which may push events or edit actors) in the tick, ahead of the Director
            template <typename F> void stepWith(F before)
            {
                world.events.clear();
                before();
                updateDirector(world, director, tables(), settings);
            }

            int enemies() const
            {
                int count = 0;
                world.forEachActor(
                    [&count](ActorHandle, const Actor& actor)
                    {
                        if (actor.team == Team::ENEMY) ++count;
                    });
                return count;
            }

            // Defeats every living enemy the way combat does: hp 0 and a Defeated event
            void killEnemies()
            {
                world.forEachActor(
                    [this](ActorHandle handle, Actor& actor)
                    {
                        if (actor.team == Team::ENEMY && actor.combat.hp > 0)
                        {
                            actor.combat.hp = 0;
                            world.events.defeated.push(Defeated{handle, ActorHandle{}});
                        }
                    });
            }

            void stepKillingAll()
            {
                stepWith([this] { killEnemies(); });
            }
    };
} // namespace f2d_test
