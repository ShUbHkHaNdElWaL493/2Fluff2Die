#include <gtest/gtest.h>

#include "meta/commit.hpp"

using namespace ns_2f2d;

namespace
{
    RunSummary win(int neckbands, int rooms)
    {
        RunSummary summary;
        summary.neckbands = neckbands;
        summary.rooms_cleared = rooms;
        summary.victory = true;
        return summary;
    }

    RunSummary loss(int neckbands, int rooms)
    {
        RunSummary summary = win(neckbands, rooms);
        summary.victory = false;
        return summary;
    }
} // namespace

TEST(CommitTest, BeginRunHandsOutIncreasingIdsAndCountsTheRun)
{
    MetaProfile profile;
    EXPECT_EQ(beginRun(profile), 1U);
    EXPECT_EQ(beginRun(profile), 2U);
    EXPECT_EQ(beginRun(profile), 3U);
    EXPECT_EQ(profile.stats.runs_started, 3);
}

TEST(CommitTest, ACommitAddsNeckbandsAndStats)
{
    MetaProfile profile;
    const std::uint64_t id = beginRun(profile);
    ASSERT_EQ(commitRun(profile, id, loss(4, 3)), CommitResult::APPLIED);
    EXPECT_EQ(profile.neckbands, 4);
    EXPECT_EQ(profile.stats.neckbands_earned, 4);
    EXPECT_EQ(profile.stats.rooms_cleared, 3);
    EXPECT_EQ(profile.stats.best_rooms_in_run, 3);
    EXPECT_EQ(profile.stats.runs_lost, 1);
    EXPECT_EQ(profile.stats.runs_won, 0);
    EXPECT_EQ(profile.last_committed_run_id, static_cast<std::int64_t>(id));

    const std::uint64_t second = beginRun(profile);
    ASSERT_EQ(commitRun(profile, second, loss(1, 2)), CommitResult::APPLIED);
    EXPECT_EQ(profile.neckbands, 5);
    EXPECT_EQ(profile.stats.rooms_cleared, 5);
    EXPECT_EQ(profile.stats.best_rooms_in_run, 3); // the best run stays
}

TEST(CommitTest, TheSameRunIsNeverPaidTwice)
{
    MetaProfile profile;
    const std::uint64_t id = beginRun(profile);
    ASSERT_EQ(commitRun(profile, id, win(6, 4)), CommitResult::APPLIED);
    const MetaProfile after_first = profile;
    EXPECT_EQ(commitRun(profile, id, win(6, 4)), CommitResult::ALREADY_COMMITTED);
    EXPECT_EQ(profile, after_first);
}

TEST(CommitTest, AnOlderRunIdAndTheNoneIdArePaidNothing)
{
    MetaProfile profile;
    const std::uint64_t first = beginRun(profile);
    const std::uint64_t second = beginRun(profile);
    ASSERT_EQ(commitRun(profile, second, loss(2, 1)), CommitResult::APPLIED);
    const MetaProfile before = profile;
    EXPECT_EQ(commitRun(profile, first, loss(9, 9)), CommitResult::ALREADY_COMMITTED);
    EXPECT_EQ(commitRun(profile, 0, loss(9, 9)), CommitResult::ALREADY_COMMITTED);
    EXPECT_EQ(profile, before);
}

TEST(CommitTest, ADuelVictoryUnlocksNineLivesAndCountsAWin)
{
    MetaProfile profile;
    ASSERT_FALSE(profile.nine_lives_unlocked);
    ASSERT_EQ(commitRun(profile, beginRun(profile), loss(1, 2)), CommitResult::APPLIED);
    EXPECT_FALSE(profile.nine_lives_unlocked);
    ASSERT_EQ(commitRun(profile, beginRun(profile), win(8, 5)), CommitResult::APPLIED);
    EXPECT_TRUE(profile.nine_lives_unlocked);
    EXPECT_EQ(profile.stats.runs_won, 1);
    EXPECT_EQ(profile.stats.runs_lost, 1);
    // A later defeat never takes the unlock back
    ASSERT_EQ(commitRun(profile, beginRun(profile), loss(0, 1)), CommitResult::APPLIED);
    EXPECT_TRUE(profile.nine_lives_unlocked);
}

TEST(CommitTest, TheRewardMultiplierScalesWhatIsPaid)
{
    MetaProfile profile;
    ASSERT_EQ(commitRun(profile, beginRun(profile), win(5, 3), 1.5), CommitResult::APPLIED);
    EXPECT_EQ(profile.neckbands, 7);
    EXPECT_EQ(profile.stats.neckbands_earned, 7);
}

TEST(CommitTest, ARunIdIsNeverHandedOutAgainAfterACommit)
{
    // A profile whose counter fell behind the guard (a hand-edited file) must still hand out fresh ids
    MetaProfile profile;
    profile.last_committed_run_id = 10;
    profile.next_run_id = 4;
    EXPECT_EQ(beginRun(profile), 11U);
}
