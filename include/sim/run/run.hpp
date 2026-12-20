#pragma once

#include <array>
#include <cstdint>

#include "data/id_table.hpp"
#include "sim/director/director.hpp"
#include "sim/run/district_graph.hpp"
#include "sim/run/district_table.hpp"
#include "sim/run/room_type_table.hpp"
#include "sim/run/run_state.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    struct RunSettings
    {
            int intro_ticks = 30;
            int transition_ticks = 30; // between picking a marker and entering the next room
            float marker_radius = 36.0F;
            float roost_heal_fraction = 0.5F;
            int scraps_per_kill = 3; // stand-in for drops until they exist
    };

    struct RunTables
    {
            const IdTable<RoomTypeTag>& room_types;
            const IdTable<DistrictTag>& districts;
            const IdTable<ArenaTag>& arenas;
            const IdTable<ArchetypeTag>& archetypes;
    };

    // The room flow of ARCHITECTURE 4.2: [Load room] -> Intro -> Active -> Exit Select -> Transition.
    // Loading is instant in the sim (enterRoom), so it has no phase of its own.
    enum class RoomPhase : std::uint8_t
    {
        INTRO,
        ACTIVE,
        EXIT_SELECT,
        TRANSITION,
        ENDED
    };

    enum class RunResult : std::uint8_t
    {
        NONE,
        VICTORY,
        DEFEAT
    };

    // A routing marker: where it stands in the room, which room it leads to
    struct Marker
    {
            int node = 0; // graph node index of the destination
            Vec2 ground{0.0F, 0.0F};
            RoomTypeId type;
    };

    inline constexpr std::size_t MAX_MARKERS = MAX_WIDTH;

    /**
     * A run in progress: RunState plus the room flow. Plain data. The game layer reads it to
     * draw (markers, gates through `director`) and watches `room_serial` to build a room's decor.
     */
    struct Run
    {
            RunState state;
            RoomPhase phase = RoomPhase::ENDED;
            RunResult result = RunResult::NONE;
            int phase_ticks = 0;
            std::uint32_t room_serial = 0; // goes up on every room entry
            RoomMode room_mode = RoomMode::STANDARD_ARENA;
            ArenaId room_arena;

            std::array<Marker, MAX_MARKERS> markers{};
            std::size_t marker_count = 0;
            std::size_t chosen_marker = 0;

            Director director; // the running room's Director (only STANDARD_ARENA rooms use it)
            Actor player_proto;
    };

    /**
     * Starts a run: `run_id` is the commit token the meta profile handed out (it is not derived from the
     * seed, so replaying a seed is a new run). Generates the district graph from `seed`, zeroes Scraps, takes hp from
     * the prototype's combat block and enters the first room. `player_proto` is copied into each room.
     */
    void startRun(World& world, Run& run, const RunTables& tables, DistrictId district, std::uint64_t seed,
                  std::uint64_t run_id, const Actor& player_proto, const RunSettings& settings);

    /**
     * Step g of the tick (after combat; it also runs the room's Director):
     *  - counts Scraps for defeated enemies (before the Director despawns them);
     *  - ends the run as a DEFEAT when the player's hp reaches 0;
     *  - INTRO counts down, then ACTIVE (a Standard Arena runs its Director; every other mode is
     *    cleared at once, a Roost having healed on entry);
     *  - a cleared room opens EXIT_SELECT with a marker per successor, or ends the run as a
     *    VICTORY after the Duel;
     *  - walking within marker_radius of a marker starts the TRANSITION, which enters the next room.
     * Pushes RoomEntered, RoomCleared and RunEnded.
     */
    void updateRun(World& world, Run& run, const RunTables& tables, const RunSettings& settings,
                   const DirectorSettings& director_settings);
} // namespace ns_2f2d
