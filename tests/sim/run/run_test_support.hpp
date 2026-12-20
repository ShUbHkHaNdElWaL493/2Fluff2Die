#pragma once

#include "../director/director_test_support.hpp"
#include "sim/run/run.hpp"

namespace f2d_test
{
    using namespace ns_2f2d;

    // A run on one arena, with room types built in code. Weights pick what the random slots become.
    struct RunRig
    {
            IdTable<RoomTypeTag> types;
            IdTable<DistrictTag> districts;
            IdTable<ArenaTag> arenas;
            IdTable<ArchetypeTag> archetypes;
            RoomTypeId standard;
            RoomTypeId mini;
            RoomTypeId roost;
            RoomTypeId market;
            RoomTypeId duel;
            ArenaId arena;
            DistrictId district;
            World world{1};
            Run run;
            RunSettings settings;
            DirectorSettings director_settings;
            Actor proto;

            RunRig(int standard_weight = 10, int mini_weight = 0, int roost_weight = 0, int width_max = 1,
                   int layers_min = 4, int layers_max = 4)
            {
                standard = addType(RoomMode::STANDARD_ARENA, standard_weight, 3, "scraps");
                mini = addType(RoomMode::MINI_BOSS, mini_weight, 1, "neckbands");
                roost = addType(RoomMode::ROOST, roost_weight, 1, "heal");
                market = addType(RoomMode::MARKET, 2, 3, "boons");
                duel = addType(RoomMode::DUEL, 0, 1, "neckbands");

                ArchetypeDef grunt;
                grunt.hp = 10;
                grunt.cost = 1;
                const ArchetypeId grunt_id = archetypes.add("grunt", grunt, {"test", "/g"});

                ArenaDef def;
                def.bounds_min = {-1000.0F, -200.0F};
                def.bounds_max = {1000.0F, 200.0F};
                def.player_start = {-900.0F, 0.0F};
                def.spawn_points = {{-100.0F, 0.0F}};
                EncounterDef encounter;
                encounter.x = -500.0F;
                encounter.lock_min_x = -800.0F;
                encounter.lock_max_x = 600.0F;
                encounter.waves = {makeWave(2, {grunt_id}, {0})};
                def.encounters = {encounter};
                arena = arenas.add("arena", def, {"test", "/a"});

                DistrictDef district_def;
                district_def.layers_min = layers_min;
                district_def.layers_max = layers_max;
                district_def.width_min = 1;
                district_def.width_max = width_max;
                Ref<ArenaTag> ref;
                ref.name = "arena";
                ref.id = arena;
                district_def.arenas = {ref};
                district = districts.add("district", district_def, {"test", "/d"});

                proto.team = Team::PLAYER;
                proto.combat.present = true;
                proto.combat.hp = 100;
                proto.combat.max_hp = 100;
            }

            RoomTypeId addType(RoomMode mode, int weight, int max_per_layer, const char* reward)
            {
                RoomTypeDef def;
                def.mode = mode;
                def.weight = weight;
                def.max_per_layer = max_per_layer;
                def.reward = reward;
                return types.add(reward + std::to_string(types.size()), def, {"test", "/t"});
            }

            RunTables tables() const
            {
                return RunTables{types, districts, arenas, archetypes};
            }

            void start(std::uint64_t seed, std::uint64_t run_id = 1)
            {
                startRun(world, run, tables(), district, seed, run_id, proto, settings);
            }

            Actor& hero()
            {
                return *world.get(world.player);
            }

            template <typename F> void stepWith(F before)
            {
                world.events.clear();
                before();
                updateRun(world, run, tables(), settings, director_settings);
            }

            void step()
            {
                stepWith([] {});
            }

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

            // Plays the current room until its exit opens (or the run ends)
            void clearRoom()
            {
                for (int i = 0; i < 4000 && run.phase != RoomPhase::EXIT_SELECT && run.phase != RoomPhase::ENDED; ++i)
                {
                    if (run.phase == RoomPhase::ACTIVE) hero().ground.x = std::max(hero().ground.x, -400.0F);
                    stepWith(
                        [this]
                        {
                            if (run.phase == RoomPhase::ACTIVE) killEnemies();
                        });
                }
            }

            // Walks into marker `index` and waits out the transition
            void takeMarker(std::size_t index)
            {
                hero().ground = run.markers[index].ground;
                for (int i = 0; i < 200 && (run.phase == RoomPhase::EXIT_SELECT || run.phase == RoomPhase::TRANSITION);
                     ++i)
                {
                    step();
                }
            }
    };
} // namespace f2d_test
