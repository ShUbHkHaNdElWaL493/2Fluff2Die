#pragma once

#include <cstdint>

#include "meta/ledger.hpp"
#include "meta/profile.hpp"

namespace ns_2f2d
{
    /**
     * Hands out the next run id and counts the run as started. Save the profile right after, so a crash
     * can never hand the same id out twice.
     */
    std::uint64_t beginRun(MetaProfile& profile);

    enum class CommitResult : std::uint8_t
    {
        APPLIED,
        ALREADY_COMMITTED // the run id is 0, or at or below the last committed one: nothing changed
    };

    /**
     * The one place a run's result reaches the profile (ARCHITECTURE 4.3): Neckbands (after the reward
     * multiplier), lifetime stats and the Nine Lives unlock on a first victory. Guarded by the run id, so
     * committing twice, or replaying a stale run after a crash and reload, pays nothing. It is all or nothing:
     * the profile changes only when the whole commit succeeded.
     */
    CommitResult commitRun(MetaProfile& profile, std::uint64_t run_id, const RunSummary& summary,
                           double multiplier = 1.0);
} // namespace ns_2f2d
