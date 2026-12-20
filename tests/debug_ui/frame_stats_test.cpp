#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "debug_ui/frame_stats.hpp"

using ns_2f2d::FrameStats;

TEST(FrameStatsTest, EmptyStatsAreAllZero)
{
    const FrameStats stats;
    EXPECT_EQ(stats.count(), 0U);
    EXPECT_DOUBLE_EQ(stats.averageMs(), 0.0);
    EXPECT_DOUBLE_EQ(stats.minMs(), 0.0);
    EXPECT_DOUBLE_EQ(stats.maxMs(), 0.0);
    EXPECT_DOUBLE_EQ(stats.p99Ms(), 0.0);
    EXPECT_DOUBLE_EQ(stats.fps(), 0.0);
    EXPECT_TRUE(stats.historyMs().empty());
}

TEST(FrameStatsTest, AverageMinMaxAndFps)
{
    FrameStats stats;
    stats.push(0.010);
    stats.push(0.020);
    stats.push(0.030);

    EXPECT_EQ(stats.count(), 3U);
    EXPECT_NEAR(stats.averageMs(), 20.0, 1e-4);
    EXPECT_NEAR(stats.minMs(), 10.0, 1e-4);
    EXPECT_NEAR(stats.maxMs(), 30.0, 1e-4);
    EXPECT_NEAR(stats.fps(), 50.0, 1e-3);
}

TEST(FrameStatsTest, RingBufferKeepsOnlyTheNewestSamplesInOrder)
{
    FrameStats stats;
    const std::size_t total = FrameStats::CAPACITY + 10;
    for (std::size_t i = 0; i < total; ++i)
    {
        stats.push(static_cast<double>(i) / 1000.0); // sample i is i ms
    }

    EXPECT_EQ(stats.count(), FrameStats::CAPACITY);
    const std::vector<float> history = stats.historyMs();
    ASSERT_EQ(history.size(), FrameStats::CAPACITY);
    EXPECT_NEAR(history.front(), 10.0F, 1e-3F); // the ten oldest were overwritten
    EXPECT_NEAR(history.back(), static_cast<float>(total - 1), 1e-3F);
    for (std::size_t i = 1; i < history.size(); ++i)
    {
        EXPECT_LT(history[i - 1], history[i]);
    }
    EXPECT_NEAR(stats.minMs(), 10.0, 1e-3);
}

TEST(FrameStatsTest, HistoryBeforeTheRingIsFullIsOldestFirst)
{
    FrameStats stats;
    stats.push(0.001);
    stats.push(0.002);
    stats.push(0.003);

    const std::vector<float> history = stats.historyMs();
    ASSERT_EQ(history.size(), 3U);
    EXPECT_NEAR(history[0], 1.0F, 1e-4F);
    EXPECT_NEAR(history[2], 3.0F, 1e-4F);
}

TEST(FrameStatsTest, P99ReflectsTheWorstOnePercent)
{
    FrameStats stats;
    for (int i = 0; i < 98; ++i)
    {
        stats.push(0.010);
    }
    stats.push(0.050);
    stats.push(0.050); // two slow frames out of 100

    EXPECT_NEAR(stats.p99Ms(), 50.0, 1e-3);
    EXPECT_NEAR(stats.averageMs(), 10.0 * 0.98 + 50.0 * 0.02, 1e-3);
}

TEST(FrameStatsTest, OneSpikeShowsInMaxButNotInP99)
{
    FrameStats stats;
    for (int i = 0; i < 99; ++i)
    {
        stats.push(0.010);
    }
    stats.push(0.080);

    EXPECT_NEAR(stats.maxMs(), 80.0, 1e-3);
    EXPECT_NEAR(stats.p99Ms(), 10.0, 1e-3);
}

TEST(FrameStatsTest, ImpossibleSamplesAreIgnored)
{
    FrameStats stats;
    stats.push(0.016);
    stats.push(std::numeric_limits<double>::quiet_NaN());
    stats.push(std::numeric_limits<double>::infinity());
    stats.push(-0.5);
    stats.push(FrameStats::MAX_SAMPLE_SECONDS + 1.0);

    EXPECT_EQ(stats.count(), 1U);
    EXPECT_NEAR(stats.averageMs(), 16.0, 1e-3);
}

TEST(FrameStatsTest, ResetForgetsEverything)
{
    FrameStats stats;
    stats.push(0.016);
    stats.reset();

    EXPECT_EQ(stats.count(), 0U);
    EXPECT_TRUE(stats.historyMs().empty());
    stats.push(0.005);
    EXPECT_NEAR(stats.averageMs(), 5.0, 1e-3);
}
