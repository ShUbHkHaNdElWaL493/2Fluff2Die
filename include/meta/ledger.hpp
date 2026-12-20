#pragma once

#include "data/id_table.hpp"
#include "sim/run/district_table.hpp"
#include "sim/run/room_type_table.hpp"
#include "sim/run/run_state.hpp"

namespace ns_2f2d
{
    // What a finished run is worth, before any reward multiplier
    struct RunSummary
    {
            int neckbands = 0;
            int rooms_cleared = 0;
            bool victory = false; // the district was cleared
    };

    /**
     * Adds up the run's ledger: each ROOM_CLEARED pays its room type's `neckbands`, DISTRICT_CLEARED pays
     * the district's `clear_bonus`. A defeated run still pays for what it cleared.
     */
    RunSummary summarizeLedger(const RunState& state, const IdTable<RoomTypeTag>& room_types,
                               const DistrictDef& district);

    // amount * multiplier rounded down, never below 0 (the Nine Lives reward multiplier; 1.0 until that step)
    int applyMultiplier(int amount, double multiplier);
} // namespace ns_2f2d
