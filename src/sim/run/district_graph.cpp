#include "sim/run/district_graph.hpp"

#include <algorithm>

#include "core/random.hpp"
#include "logger/logger.hpp"
#include "sim/run/seed.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr float EXTRA_EDGE_CHANCE = 0.35F;

        bool hasEdgeIn(const DistrictGraph& graph, int layer, int slot)
        {
            if (layer == 0) return true;
            for (int s = 0; s < graph.widths[static_cast<std::size_t>(layer - 1)]; ++s)
            {
                if ((graph.at(layer - 1, s).edges & (1U << static_cast<unsigned>(slot))) != 0) return true;
            }
            return false;
        }

        bool predecessorIsMarket(const DistrictGraph& graph, const IdTable<RoomTypeTag>& types, int layer, int slot)
        {
            if (layer == 0) return false;
            for (int s = 0; s < graph.widths[static_cast<std::size_t>(layer - 1)]; ++s)
            {
                if ((graph.at(layer - 1, s).edges & (1U << static_cast<unsigned>(slot))) == 0) continue;
                const RoomTypeDef* def = types.get(graph.at(layer - 1, s).type);
                if (def != nullptr && def->mode == RoomMode::MARKET) return true;
            }
            return false;
        }

        int countInLayer(const DistrictGraph& graph, int layer, RoomTypeId type)
        {
            int count = 0;
            for (int s = 0; s < graph.widths[static_cast<std::size_t>(layer)]; ++s)
            {
                if (graph.at(layer, s).type == type) ++count;
            }
            return count;
        }

        GraphNode& node(DistrictGraph& graph, int layer, int slot)
        {
            return graph.nodes[static_cast<std::size_t>(nodeIndex(layer, slot))];
        }

        void buildEdges(DistrictGraph& graph, int layer, Pcg32& rng)
        {
            const int from = graph.widths[static_cast<std::size_t>(layer)];
            const int to = graph.widths[static_cast<std::size_t>(layer) + 1];
            for (int i = 0; i < from; ++i)
            {
                const int target = std::min(to - 1, i * to / from);
                node(graph, layer, i).edges = static_cast<std::uint8_t>(1U << static_cast<unsigned>(target));
            }
            for (int j = 0; j < to; ++j) // everything below must be reachable
            {
                if (!hasEdgeIn(graph, layer + 1, j))
                {
                    const int i = static_cast<int>(rng.below(static_cast<std::uint32_t>(from)));
                    node(graph, layer, i).edges |= static_cast<std::uint8_t>(1U << static_cast<unsigned>(j));
                }
            }
            for (int i = 0; i < from; ++i) // a few extra branches
            {
                if (!rng.chance(EXTRA_EDGE_CHANCE)) continue;
                const int j = std::clamp(i * to / from + (rng.chance(0.5F) ? 1 : -1), 0, to - 1);
                node(graph, layer, i).edges |= static_cast<std::uint8_t>(1U << static_cast<unsigned>(j));
            }
        }

        // A weighted random type for a free slot, or invalid if nothing is allowed
        RoomTypeId pickType(const DistrictGraph& graph, const IdTable<RoomTypeTag>& types, int layer, int slot,
                            Pcg32& rng)
        {
            const bool after_market = predecessorIsMarket(graph, types, layer, slot);
            std::array<RoomTypeId, 16> options{};
            std::array<int, 16> weights{};
            std::size_t count = 0;
            int total = 0;
            for (std::size_t i = 0; i < types.size() && count < options.size(); ++i)
            {
                const RoomTypeId id = types.idAt(i);
                const RoomTypeDef* def = types.get(id);
                if (def->weight <= 0 || def->mode == RoomMode::DUEL) continue;
                if (def->mode == RoomMode::MARKET && after_market) continue;
                if (countInLayer(graph, layer, id) >= def->max_per_layer) continue;
                options[count] = id;
                weights[count] = def->weight;
                total += def->weight;
                ++count;
            }
            if (total <= 0) return RoomTypeId{};
            int roll = static_cast<int>(rng.below(static_cast<std::uint32_t>(total)));
            for (std::size_t i = 0; i < count; ++i)
            {
                if (roll < weights[i]) return options[i];
                roll -= weights[i];
            }
            return options[count - 1];
        }

        DistrictGraph buildAttempt(std::uint64_t seed, const DistrictDef& district, const IdTable<RoomTypeTag>& types)
        {
            Pcg32 rng(seed);
            DistrictGraph graph;
            graph.layer_count = rng.range(district.layers_min, district.layers_max);
            const int last = graph.layer_count - 1;
            for (int layer = 0; layer <= last; ++layer)
            {
                graph.widths[static_cast<std::size_t>(layer)] =
                    layer == 0 || layer == last ? 1 : rng.range(district.width_min, district.width_max);
            }
            for (int layer = 0; layer < last; ++layer)
                buildEdges(graph, layer, rng);

            const RoomTypeId standard = findRoomTypeByMode(types, RoomMode::STANDARD_ARENA);
            const RoomTypeId duel = findRoomTypeByMode(types, RoomMode::DUEL);
            const RoomTypeId market = findRoomTypeByMode(types, RoomMode::MARKET);

            for (int layer = 0; layer <= last; ++layer)
            {
                const int width = graph.widths[static_cast<std::size_t>(layer)];
                int forced_slot = -1;
                if (layer == last - 1)
                {
                    // The Market guaranteed before the Duel: start at a random slot and take the first that is allowed
                    const int start = static_cast<int>(rng.below(static_cast<std::uint32_t>(width)));
                    for (int k = 0; k < width && forced_slot < 0; ++k)
                    {
                        const int slot = (start + k) % width;
                        if (!predecessorIsMarket(graph, types, layer, slot)) forced_slot = slot;
                    }
                }
                for (int slot = 0; slot < width; ++slot)
                {
                    GraphNode& n = node(graph, layer, slot);
                    if (layer == 0)
                        n.type = standard;
                    else if (layer == last)
                        n.type = duel;
                    else if (slot == forced_slot)
                        n.type = market;
                    else
                        n.type = pickType(graph, types, layer, slot, rng);
                    if (!district.arenas.empty()) n.arena = district.arenas[rng.index(district.arenas.size())].id;
                }
            }
            return graph;
        }
    } // namespace

    std::vector<Violation> validateDistrict(const DistrictGraph& graph, const IdTable<RoomTypeTag>& types)
    {
        std::vector<Violation> out;
        if (graph.layer_count < 3 || graph.layer_count > MAX_LAYERS)
        {
            out.push_back({Rule::BAD_SHAPE, 0, 0});
            return out;
        }
        const int last = graph.layer_count - 1;
        bool market_before_duel = false;
        for (int layer = 0; layer <= last; ++layer)
        {
            const int width = graph.widths[static_cast<std::size_t>(layer)];
            if (width < 1 || width > MAX_WIDTH || ((layer == 0 || layer == last) && width != 1))
            {
                out.push_back({Rule::BAD_SHAPE, layer, 0});
                continue;
            }
            for (int slot = 0; slot < width; ++slot)
            {
                const GraphNode& n = graph.at(layer, slot);
                const RoomTypeDef* def = types.get(n.type);
                if (def == nullptr)
                {
                    out.push_back({Rule::BAD_SHAPE, layer, slot});
                    continue;
                }
                if (layer == 0 && def->mode != RoomMode::STANDARD_ARENA)
                    out.push_back({Rule::ENTRY_NOT_STANDARD, layer, slot});
                if ((layer == last) != (def->mode == RoomMode::DUEL))
                    out.push_back({Rule::DUEL_PLACEMENT, layer, slot});
                if (layer == last - 1 && def->mode == RoomMode::MARKET) market_before_duel = true;
                if (countInLayer(graph, layer, n.type) > def->max_per_layer)
                    out.push_back({Rule::LAYER_LIMIT, layer, slot});
                if (def->mode == RoomMode::MARKET && layer < last)
                {
                    for (int s = 0; s < graph.widths[static_cast<std::size_t>(layer) + 1]; ++s)
                    {
                        if ((n.edges & (1U << static_cast<unsigned>(s))) == 0) continue;
                        const RoomTypeDef* next = types.get(graph.at(layer + 1, s).type);
                        if (next != nullptr && next->mode == RoomMode::MARKET)
                            out.push_back({Rule::MARKET_AFTER_MARKET, layer, slot});
                    }
                }
                if (layer < last && n.edges == 0) out.push_back({Rule::DEAD_END, layer, slot});
                if (!hasEdgeIn(graph, layer, slot)) out.push_back({Rule::UNREACHABLE, layer, slot});
            }
        }
        if (!market_before_duel) out.push_back({Rule::NO_MARKET_BEFORE_DUEL, last - 1, 0});
        return out;
    }

    GenerationResult generateDistrict(std::uint64_t seed, const DistrictDef& district,
                                      const IdTable<RoomTypeTag>& room_types)
    {
        GenerationResult result;
        for (int attempt = 0; attempt < MAX_GENERATION_ATTEMPTS; ++attempt)
        {
            result.graph = buildAttempt(attemptSeed(seed, static_cast<std::uint64_t>(attempt)), district, room_types);
            result.attempts = attempt + 1;
            if (validateDistrict(result.graph, room_types).empty())
            {
                result.valid = true;
                return result;
            }
        }
        LOG_ERROR("District generation failed validation " << MAX_GENERATION_ATTEMPTS
                                                           << " times: the room type data cannot satisfy the rules");
        return result;
    }
} // namespace ns_2f2d
