#include <gtest/gtest.h>

#include "core/clock.hpp"

using ns_2f2d::FixedStepClock;
using ns_2f2d::Stopwatch;

TEST(FixedStepClockTest, RunsOneStepPerFrameAt60Hz)
{
    FixedStepClock clock;
    int total = 0;
    for (int i = 0; i < 600; ++i)
    {
        total += clock.beginFrame(1.0 / 60.0);
    }
    // Floating-point accumulation may leave one step pending, never more
    EXPECT_GE(total, 599);
    EXPECT_LE(total, 600);
    EXPECT_EQ(clock.tick(), static_cast<std::uint64_t>(total));
    EXPECT_EQ(clock.droppedSteps(), 0);
}

TEST(FixedStepClockTest, ThirtyHzFramesRunTwoSteps)
{
    FixedStepClock clock;
    int total = 0;
    for (int i = 0; i < 30; ++i)
        total += clock.beginFrame(1.0 / 30.0);
    EXPECT_GE(total, 59);
    EXPECT_LE(total, 60);
}

TEST(FixedStepClockTest, HighRateFramesSometimesRunZeroSteps)
{
    FixedStepClock clock;
    int zero_frames = 0;
    int total = 0;
    for (int i = 0; i < 144; ++i)
    {
        const int steps = clock.beginFrame(1.0 / 144.0);
        EXPECT_LE(steps, 1);
        zero_frames += (steps == 0) ? 1 : 0;
        total += steps;
    }
    EXPECT_GT(zero_frames, 0);
    EXPECT_GE(total, 59);
    EXPECT_LE(total, 60);
}

TEST(FixedStepClockTest, NegativeTimeCountsAsNothing)
{
    FixedStepClock clock;
    EXPECT_EQ(clock.beginFrame(-1.0), 0);
    EXPECT_NEAR(clock.alpha(), 0.0, 1e-6);
}

TEST(FixedStepClockTest, CapsStepsAndDropsBacklog)
{
    FixedStepClock clock; // max_frame_time 0.25 s, max 5 steps

    // A 2 s hitch is clamped to 0.25 s = 15 steps; 5 run, 10 are dropped
    EXPECT_EQ(clock.beginFrame(2.0), 5);
    EXPECT_EQ(clock.tick(), 5);
    EXPECT_GE(clock.droppedSteps(), 9);
    EXPECT_LE(clock.droppedSteps(), 10);
    EXPECT_GE(clock.alpha(), 0.0);
    EXPECT_LT(clock.alpha(), 1.0);

    clock.reset();
    EXPECT_EQ(clock.tick(), 0);
    EXPECT_EQ(clock.droppedSteps(), 0);
    EXPECT_NEAR(clock.alpha(), 0.0, 1e-6);
}

TEST(FixedStepClockTest, AlphaIsLeftoverFractionOfStep)
{
    FixedStepClock::Settings settings;
    settings.step = 0.1;
    FixedStepClock clock(settings);

    EXPECT_EQ(clock.beginFrame(0.25), 2);
    EXPECT_NEAR(clock.alpha(), 0.5, 1e-6);
    EXPECT_NEAR(clock.step(), 0.1, 1e-6);

    for (int i = 0; i < 100; ++i)
    {
        clock.beginFrame(0.037);
        EXPECT_GE(clock.alpha(), 0.0);
        EXPECT_LT(clock.alpha(), 1.0);
    }
}

TEST(StopwatchTest, MeasuresNonNegativeIncreasingTime)
{
    Stopwatch watch;
    const double a = watch.elapsedSeconds();
    const double b = watch.elapsedSeconds();
    EXPECT_GE(a, 0.0);
    EXPECT_GE(b, a);
    const double lap = watch.restart();
    EXPECT_GE(lap, b);
    EXPECT_LE(watch.elapsedSeconds(), lap + 1.0);
}
