#include "sim/run/run.hpp"

#include <algorithm>
#include <cmath>

#include "logger/logger.hpp"
#include "sim/run/seed.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr std::uint64_t RUN_ID_SALT = 0x52554E49ULL; // "RUNI"
        constexpr float MARKER_EDGE_INSET = 80.0F;
        constexpr float MARKER_LANE_MARGIN = 80.0F;

        DirectorTables directorTables(const RunTables& tables)
        {
            return DirectorTables{tables.arenas, tables.archetypes};
        }

        void addLedger(RunState& state, LedgerKind kind, int node)
        {
            if (state.ledger_count < state.ledger.size()) state.ledger[state.ledger_count++] = LedgerEntry{kind, node};
        }

        void endRun(World& world, Run& run, bool victory)
        {
            run.phase = RoomPhase::ENDED;
            run.result = victory ? RunResult::VICTORY : RunResult::DEFEAT;
            run.marker_count = 0;
            if (victory) addLedger(run.state, LedgerKind::DISTRICT_CLEARED, run.state.current_node);
            world.events.run_ended.push(RunEnded{victory});
        }

        // Loads the room of `node`: a fresh world seeded for it, the player carried in from RunState
        void enterRoom(World& world, Run& run, const RunTables& tables, const RunSettings& settings, int node)
        {
            RunState& state = run.state;
            state.current_node = node;
            const GraphNode& graph_node = state.graph.nodes[static_cast<std::size_t>(node)];
            const RoomTypeDef* type = tables.room_types.get(graph_node.type);
            const ArenaDef* arena = tables.arenas.get(graph_node.arena);
            if (type == nullptr || arena == nullptr)
            {
                LOG_ERROR("Run: room " << node << " has no valid room type or arena; ending the run");
                endRun(world, run, false);
                return;
            }
            run.room_mode = type->mode;
            run.room_arena = graph_node.arena;

            if (type->mode == RoomMode::ROOST)
            {
                const int heal =
                    static_cast<int>(std::lround(static_cast<float>(state.max_hp) * settings.roost_heal_fraction));
                state.hp = std::min(state.max_hp, state.hp + heal);
            }

            world.reset(roomSeed(state.district_seed, static_cast<std::uint64_t>(node)));
            run.director = Director{};
            if (type->mode == RoomMode::STANDARD_ARENA)
                startArena(world, run.director, directorTables(tables), graph_node.arena);
            else
                world.bounds = {arena->bounds_min, arena->bounds_max};

            Actor player = run.player_proto;
            player.ground = arena->player_start;
            player.combat.present = true;
            player.combat.hp = state.hp;
            player.combat.max_hp = state.max_hp;
            world.player = world.spawn(player);

            run.phase = RoomPhase::INTRO;
            run.phase_ticks = settings.intro_ticks;
            run.marker_count = 0;
            ++run.room_serial;
            world.events.rooms_entered.push(RoomEntered{static_cast<std::uint32_t>(node)});
        }

        // Standing at the right edge, spread across the lanes
        void placeMarkers(Run& run, const RunTables& tables)
        {
            const RunState& state = run.state;
            const int layer = state.current_node / MAX_WIDTH;
            const int slot = state.current_node % MAX_WIDTH;
            const ArenaDef* arena = tables.arenas.get(run.room_arena);
            run.marker_count = 0;
            if (arena == nullptr || layer + 1 >= state.graph.layer_count) return;

            const std::uint8_t edges = state.graph.at(layer, slot).edges;
            std::size_t count = 0;
            for (int s = 0; s < MAX_WIDTH; ++s)
            {
                if ((edges & (1U << static_cast<unsigned>(s))) != 0) ++count;
            }
            const float z_span = std::min(arena->bounds_max.y - MARKER_LANE_MARGIN, 120.0F);
            std::size_t index = 0;
            for (int s = 0; s < MAX_WIDTH; ++s)
            {
                if ((edges & (1U << static_cast<unsigned>(s))) == 0) continue;
                Marker& marker = run.markers[index];
                marker.node = nodeIndex(layer + 1, s);
                marker.type = state.graph.at(layer + 1, s).type;
                const float t = count > 1 ? static_cast<float>(index) / static_cast<float>(count - 1) : 0.5F;
                marker.ground = {arena->bounds_max.x - MARKER_EDGE_INSET, -z_span + 2.0F * z_span * t};
                ++index;
            }
            run.marker_count = count;
        }

        void clearRoom(World& world, Run& run, const RunTables& tables)
        {
            RunState& state = run.state;
            ++state.rooms_cleared;
            addLedger(state, LedgerKind::ROOM_CLEARED, state.current_node);
            world.events.rooms_cleared.push(RoomCleared{static_cast<std::uint32_t>(state.current_node)});
            if (run.room_mode == RoomMode::DUEL)
            {
                endRun(world, run, true);
                return;
            }
            placeMarkers(run, tables);
            run.phase = RoomPhase::EXIT_SELECT;
        }

        void updateExitSelect(World& world, Run& run, const RunSettings& settings)
        {
            const Actor* player = world.get(world.player);
            if (player == nullptr) return;
            for (std::size_t i = 0; i < run.marker_count; ++i)
            {
                if (glm::length(player->ground - run.markers[i].ground) <= settings.marker_radius)
                {
                    run.chosen_marker = i;
                    run.phase = RoomPhase::TRANSITION;
                    run.phase_ticks = settings.transition_ticks;
                    return;
                }
            }
        }
    } // namespace

    void startRun(World& world, Run& run, const RunTables& tables, DistrictId district, std::uint64_t seed,
                  const Actor& player_proto, const RunSettings& settings)
    {
        const std::uint32_t serial = run.room_serial; // keeps counting across runs so the game notices the new room
        run = Run{};
        run.room_serial = serial;
        run.player_proto = player_proto;
        RunState& state = run.state;
        state.seed = seed;
        state.run_id = deriveSeed(seed, RUN_ID_SALT);
        state.district_seed = districtSeed(seed, 0);
        state.hp = player_proto.combat.hp;
        state.max_hp = player_proto.combat.max_hp;
        state.scraps = 0;

        const DistrictDef* def = tables.districts.get(district);
        if (def == nullptr)
        {
            LOG_ERROR("Run: unknown district; the run ends at once");
            endRun(world, run, false);
            return;
        }
        state.graph = generateDistrict(state.district_seed, *def, tables.room_types).graph;
        enterRoom(world, run, tables, settings, nodeIndex(0, 0));
    }

    void updateRun(World& world, Run& run, const RunTables& tables, const RunSettings& settings,
                   const DirectorSettings& director_settings)
    {
        if (run.phase == RoomPhase::ENDED) return;
        RunState& state = run.state;

        for (const Defeated& event : world.events.defeated)
        {
            const Actor* actor = world.get(event.actor);
            if (actor != nullptr && actor->team == Team::ENEMY) state.scraps += settings.scraps_per_kill;
        }

        const Actor* player = world.get(world.player);
        if (player == nullptr || player->combat.hp <= 0)
        {
            state.hp = 0;
            endRun(world, run, false);
            return;
        }
        state.hp = player->combat.hp;

        switch (run.phase)
        {
            case RoomPhase::INTRO:
                if (--run.phase_ticks <= 0)
                {
                    run.phase = RoomPhase::ACTIVE;
                    if (run.room_mode != RoomMode::STANDARD_ARENA) clearRoom(world, run, tables);
                }
                break;
            case RoomPhase::ACTIVE:
                updateDirector(world, run.director, directorTables(tables), director_settings);
                if (run.director.phase == DirectorPhase::DONE) clearRoom(world, run, tables);
                break;
            case RoomPhase::EXIT_SELECT: updateExitSelect(world, run, settings); break;
            case RoomPhase::TRANSITION:
                if (--run.phase_ticks <= 0)
                {
                    enterRoom(world, run, tables, settings, run.markers[run.chosen_marker].node);
                }
                break;
            case RoomPhase::ENDED: break;
        }
    }
} // namespace ns_2f2d
