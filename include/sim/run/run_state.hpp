#pragma once

#include <array>
#include <cstdint>

#include "sim/run/district_graph.hpp"

namespace ns_2f2d
{
    enum class LedgerKind : std::uint8_t
    {
        ROOM_CLEARED,
        DISTRICT_CLEARED
    };

    // A Neckband-eligible event, appended during the run and summarized at its end (ARCHITECTURE 4.3).
    // The meta module summarizes it into Neckbands and commits it to the profile.
    struct LedgerEntry
    {
            LedgerKind kind = LedgerKind::ROOM_CLEARED;
            int node = 0; // graph node index
    };

    inline constexpr std::size_t MAX_LEDGER_ENTRIES = 64;

    /**
     * Everything that crosses a room boundary (ARCHITECTURE 4.2: "RunState is the sole carrier
     * between rooms"). Room-local things (triggers, live enemies, pools) live in World and Director.
     */
    struct RunState
    {
            std::uint64_t run_id = 0; // token for the atomic commit at the run's end (handed out by the meta profile)
            std::uint64_t seed = 0;
            std::uint64_t district_seed = 0;
            DistrictGraph graph;
            int current_node = 0; // graph node index

            int hp = 0;
            int max_hp = 0;
            int scraps = 0; // temporary currency: zeroed at the start of a run, gone at its end
            int rooms_cleared = 0;

            std::array<LedgerEntry, MAX_LEDGER_ENTRIES> ledger{};
            std::size_t ledger_count = 0;
    };
} // namespace ns_2f2d
