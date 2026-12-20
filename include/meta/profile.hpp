#pragma once

#include <cstdint>

namespace ns_2f2d
{
    inline constexpr int CURRENT_SCHEMA_VERSION = 1;

    // Totals over every committed run (ARCHITECTURE 4.3 "lifetime stats")
    struct LifetimeStats
    {
            std::int64_t runs_started = 0;
            std::int64_t runs_won = 0;
            std::int64_t runs_lost = 0;
            std::int64_t rooms_cleared = 0;
            std::int64_t best_rooms_in_run = 0;
            std::int64_t neckbands_earned = 0;

            bool operator==(const LifetimeStats& other) const
            {
                return runs_started == other.runs_started && runs_won == other.runs_won &&
                       runs_lost == other.runs_lost && rooms_cleared == other.rooms_cleared &&
                       best_rooms_in_run == other.best_rooms_in_run && neckbands_earned == other.neckbands_earned;
            }
    };

    /**
     * The permanent, saved state (ARCHITECTURE 4.3). Scraps are never stored here: they belong to the run.
     * Counters are signed 64-bit so they round-trip through JSON without unsigned corner cases.
     */
    struct MetaProfile
    {
            std::int64_t neckbands = 0;             // Cat Neckband balance
            std::int64_t next_run_id = 1;           // the id the next run gets (ids start at 1; 0 means "none")
            std::int64_t last_committed_run_id = 0; // the guard: a run id at or below it is never paid again
            LifetimeStats stats;
            bool nine_lives_unlocked = false; // set by the first Duel victory
            std::int64_t best_heat = 0;       // best Heat cleared (the Nine Lives step fills it in)

            bool operator==(const MetaProfile& other) const
            {
                return neckbands == other.neckbands && next_run_id == other.next_run_id &&
                       last_committed_run_id == other.last_committed_run_id && stats == other.stats &&
                       nine_lives_unlocked == other.nine_lives_unlocked && best_heat == other.best_heat;
            }
    };
} // namespace ns_2f2d
