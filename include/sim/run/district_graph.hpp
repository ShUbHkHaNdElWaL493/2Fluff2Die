#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "data/id_table.hpp"
#include "sim/director/arena_table.hpp"
#include "sim/run/district_table.hpp"
#include "sim/run/room_type_table.hpp"

namespace ns_2f2d
{
    inline constexpr int MAX_GRAPH_NODES = MAX_LAYERS * MAX_WIDTH;
    inline constexpr int MAX_GENERATION_ATTEMPTS = 32;

    // Node index of (layer, slot): sparse, so edges and room seeds are stable
    constexpr int nodeIndex(int layer, int slot)
    {
        return layer * MAX_WIDTH + slot;
    }

    struct GraphNode
    {
            RoomTypeId type;
            ArenaId arena;          // the template the room is built on (any mode)
            std::uint8_t edges = 0; // bit s: an edge to slot s of the next layer
    };

    /**
     * One district's rooms (ARCHITECTURE 4.1): layers of 1-3 nodes, edges only to the next
     * layer. Layer 0 is the single entry room; the last layer is the single Duel. Plain data.
     */
    struct DistrictGraph
    {
            int layer_count = 0;
            std::array<int, MAX_LAYERS> widths{};
            std::array<GraphNode, MAX_GRAPH_NODES> nodes{};

            const GraphNode& at(int layer, int slot) const
            {
                return nodes[static_cast<std::size_t>(nodeIndex(layer, slot))];
            }
    };

    // The hard rules of ARCHITECTURE 4.1 (the generator never patches a graph: it rerolls)
    enum class Rule : std::uint8_t
    {
        BAD_SHAPE,          // layer count or a layer width out of range, or an invalid node
        ENTRY_NOT_STANDARD, // layer 0 must be one Standard Arena
        DUEL_PLACEMENT,     // the last layer is one Duel, and a Duel is nowhere else
        NO_MARKET_BEFORE_DUEL,
        MARKET_AFTER_MARKET,
        LAYER_LIMIT, // more rooms of a type in a layer than its max_per_layer
        UNREACHABLE, // a node (not in layer 0) with no edge in
        DEAD_END     // a node (not in the last layer) with no edge out
    };

    struct Violation
    {
            Rule rule = Rule::BAD_SHAPE;
            int layer = 0;
            int slot = 0;
    };

    std::vector<Violation> validateDistrict(const DistrictGraph& graph, const IdTable<RoomTypeTag>& room_types);

    struct GenerationResult
    {
            DistrictGraph graph;
            int attempts = 0; // 1 = the first attempt passed
            bool valid = false;
    };

    // Builds a graph from `seed`; a failing graph is rerolled from the next sub-seed (attemptSeed), up to
    // MAX_GENERATION_ATTEMPTS, then an error is logged and the last graph is returned with valid = false.
    GenerationResult generateDistrict(std::uint64_t seed, const DistrictDef& district,
                                      const IdTable<RoomTypeTag>& room_types);
} // namespace ns_2f2d
