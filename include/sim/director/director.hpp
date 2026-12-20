#pragma once

#include <array>
#include <cstddef>

#include "core/random.hpp"
#include "data/id_table.hpp"
#include "sim/director/archetype_table.hpp"
#include "sim/director/arena_table.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    // The knobs modifiers will turn later (ARCHITECTURE 4.4: wave director budgets, caps, cadence)
    struct DirectorSettings
    {
            int live_cap = 12;          // most live enemies at once; spawns wait above it
            int spawn_cap_per_tick = 2; // most spawns in one tick
    };

    struct DirectorTables
    {
            const IdTable<ArenaTag>& arenas;
            const IdTable<ArchetypeTag>& archetypes;
    };

    enum class DirectorPhase : std::uint8_t
    {
        WAITING,  // the next encounter's trigger is being watched
        FIGHTING, // a wave is running
        BREATHER, // between two waves
        DONE      // every encounter is cleared
    };

    // An enemy waiting to spawn
    struct SpawnTicket
    {
            ArchetypeId archetype;
            int spawn_point = 0; // index into ArenaDef::spawn_points
            int delay = 0;       // ticks until it may spawn
    };

    inline constexpr std::size_t MAX_TICKETS = 64;

    // Where the camera and the player are held while an encounter runs (the game draws gates there)
    struct CameraLock
    {
            bool active = false;
            float min_x = 0.0F;
            float max_x = 0.0F;
    };

    /**
     * Wave director state (ARCHITECTURE 2.3): one cursor through the arena's x-sorted
     * encounters. Plain data, no pointers, so a world and its Director can be copied.
     */
    struct Director
    {
            ArenaId arena;
            std::size_t cursor = 0; // the next (or running) encounter
            std::size_t wave = 0;   // the running wave of that encounter
            DirectorPhase phase = DirectorPhase::DONE;
            int phase_ticks = 0; // WAITING: ticks since the encounter became next; BREATHER: ticks left

            std::array<SpawnTicket, MAX_TICKETS> tickets{};
            std::size_t ticket_count = 0;

            bool gates_closed = false;
            CameraLock camera_lock;
    };

    // Tickets for one wave: spends at most wave.budget, honours per-type caps; returns the count (at most `out`'s size)
    std::size_t composeWave(const WaveDef& wave, const IdTable<ArchetypeTag>& archetypes, Pcg32& rng,
                            std::array<SpawnTicket, MAX_TICKETS>& out);

    // Resets the Director for `arena` and sets world.bounds to its bounds. An unknown id leaves it DONE.
    void startArena(World& world, Director& director, const DirectorTables& tables, ArenaId arena);

    /**
     * Step f of the tick (ARCHITECTURE 1.5), after combat:
     *  1. despawn defeated enemies;
     *  2. WAITING: watch the next encounter's trigger (x, timer, enemies left, event); when it
     *     fires, lock the window (narrowing world.bounds), close the gates and start wave 0;
     *     FIGHTING: when no ticket is left and no enemy lives, the wave is cleared, then a
     *     breather, then the next wave, or the encounter ends (unlock, advance the cursor);
     *  3. drain the spawn queue under the live cap and the per-tick cap.
     * Pushes EncounterStarted, WaveStarted, EncounterCleared and ArenaCleared once each.
     */
    void updateDirector(World& world, Director& director, const DirectorTables& tables,
                        const DirectorSettings& settings);
} // namespace ns_2f2d
