#include "meta/ledger.hpp"

#include <algorithm>
#include <cmath>

namespace ns_2f2d
{
    RunSummary summarizeLedger(const RunState& state, const IdTable<RoomTypeTag>& room_types,
                               const DistrictDef& district)
    {
        RunSummary summary;
        summary.rooms_cleared = state.rooms_cleared;
        for (std::size_t i = 0; i < state.ledger_count; ++i)
        {
            const LedgerEntry& entry = state.ledger[i];
            if (entry.kind == LedgerKind::DISTRICT_CLEARED)
            {
                summary.neckbands += district.clear_bonus;
                summary.victory = true;
            }
            else if (entry.node >= 0 && entry.node < MAX_GRAPH_NODES)
            {
                const RoomTypeDef* type = room_types.get(state.graph.nodes[static_cast<std::size_t>(entry.node)].type);
                if (type != nullptr) summary.neckbands += type->neckbands;
            }
        }
        return summary;
    }

    int applyMultiplier(int amount, double multiplier)
    {
        if (amount <= 0 || !(multiplier > 0.0)) return 0;
        return static_cast<int>(std::floor(static_cast<double>(amount) * multiplier));
    }
} // namespace ns_2f2d
