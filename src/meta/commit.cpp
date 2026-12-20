#include "meta/commit.hpp"

#include <algorithm>

namespace ns_2f2d
{
    std::uint64_t beginRun(MetaProfile& profile)
    {
        const std::int64_t id = std::max<std::int64_t>(profile.next_run_id, profile.last_committed_run_id + 1);
        profile.next_run_id = id + 1;
        ++profile.stats.runs_started;
        return static_cast<std::uint64_t>(id);
    }

    CommitResult commitRun(MetaProfile& profile, std::uint64_t run_id, const RunSummary& summary, double multiplier)
    {
        if (run_id == 0 || static_cast<std::int64_t>(run_id) <= profile.last_committed_run_id)
        {
            return CommitResult::ALREADY_COMMITTED;
        }
        MetaProfile next = profile;
        const int paid = applyMultiplier(summary.neckbands, multiplier);
        next.neckbands += paid;
        next.stats.neckbands_earned += paid;
        next.stats.rooms_cleared += summary.rooms_cleared;
        next.stats.best_rooms_in_run = std::max<std::int64_t>(next.stats.best_rooms_in_run, summary.rooms_cleared);
        if (summary.victory)
        {
            ++next.stats.runs_won;
            next.nine_lives_unlocked = true;
        }
        else
        {
            ++next.stats.runs_lost;
        }
        next.last_committed_run_id = static_cast<std::int64_t>(run_id);
        next.next_run_id = std::max(next.next_run_id, next.last_committed_run_id + 1);
        profile = next;
        return CommitResult::APPLIED;
    }
} // namespace ns_2f2d
