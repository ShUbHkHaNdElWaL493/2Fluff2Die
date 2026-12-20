#include <doctest/doctest.h>

#include "core/clock.hpp"

using ns_2f2d::FixedStepClock;
using ns_2f2d::Stopwatch;

TEST_CASE("FixedStepClock runs one step per 60 Hz frame")
{
    FixedStepClock clock;
    int total = 0;
    for (int i = 0; i < 600; ++i)
    {
        total += clock.beginFrame(1.0 / 60.0);
    }
    // Floating-point accumulation may leave one step pending, never more
    CHECK(total >= 599);
    CHECK(total <= 600);
    CHECK(clock.tick() == static_cast<std::uint64_t>(total));
    CHECK(clock.droppedSteps() == 0);
}

TEST_CASE("FixedStepClock step counts for slow and fast frames")
{
    FixedStepClock clock;

    SUBCASE("30 Hz frames run two steps")
    {
        int total = 0;
        for (int i = 0; i < 30; ++i)
            total += clock.beginFrame(1.0 / 30.0);
        CHECK(total >= 59);
        CHECK(total <= 60);
    }

    SUBCASE("144 Hz frames sometimes run zero steps")
    {
        int zero_frames = 0;
        int total = 0;
        for (int i = 0; i < 144; ++i)
        {
            const int steps = clock.beginFrame(1.0 / 144.0);
            CHECK(steps <= 1);
            zero_frames += (steps == 0) ? 1 : 0;
            total += steps;
        }
        CHECK(zero_frames > 0);
        CHECK(total >= 59);
        CHECK(total <= 60);
    }

    SUBCASE("negative time counts as nothing")
    {
        CHECK(clock.beginFrame(-1.0) == 0);
        CHECK(clock.alpha() == doctest::Approx(0.0));
    }
}

TEST_CASE("FixedStepClock caps steps and drops the backlog")
{
    FixedStepClock clock; // max_frame_time 0.25 s, max 5 steps

    // A 2 s hitch is clamped to 0.25 s = 15 steps; 5 run, 10 are dropped
    CHECK(clock.beginFrame(2.0) == 5);
    CHECK(clock.tick() == 5);
    CHECK(clock.droppedSteps() >= 9);
    CHECK(clock.droppedSteps() <= 10);
    CHECK(clock.alpha() >= 0.0);
    CHECK(clock.alpha() < 1.0);

    clock.reset();
    CHECK(clock.tick() == 0);
    CHECK(clock.droppedSteps() == 0);
    CHECK(clock.alpha() == doctest::Approx(0.0));
}

TEST_CASE("FixedStepClock alpha is the leftover fraction of a step")
{
    FixedStepClock::Settings settings;
    settings.step = 0.1;
    FixedStepClock clock(settings);

    CHECK(clock.beginFrame(0.25) == 2);
    CHECK(clock.alpha() == doctest::Approx(0.5));
    CHECK(clock.step() == doctest::Approx(0.1));

    for (int i = 0; i < 100; ++i)
    {
        clock.beginFrame(0.037);
        CHECK(clock.alpha() >= 0.0);
        CHECK(clock.alpha() < 1.0);
    }
}

TEST_CASE("Stopwatch measures non-negative, increasing time")
{
    Stopwatch watch;
    const double a = watch.elapsedSeconds();
    const double b = watch.elapsedSeconds();
    CHECK(a >= 0.0);
    CHECK(b >= a);
    const double lap = watch.restart();
    CHECK(lap >= b);
    CHECK(watch.elapsedSeconds() <= lap + 1.0);
}
