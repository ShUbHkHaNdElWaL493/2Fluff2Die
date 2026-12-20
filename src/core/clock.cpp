#include "core/clock.hpp"

#include <algorithm>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    FixedStepClock::FixedStepClock() : FixedStepClock(Settings{}) {}

    FixedStepClock::FixedStepClock(const Settings& settings) : settings(settings)
    {
        F2D_ASSERT(settings.step > 0.0, "FixedStepClock step must be positive, got " << settings.step);
        F2D_ASSERT(settings.max_steps_per_frame > 0,
                   "FixedStepClock max_steps_per_frame must be positive, got " << settings.max_steps_per_frame);
    }

    int FixedStepClock::beginFrame(double real_dt)
    {
        // Negative time (clock adjustments) counts as no time; long hitches are clamped
        accumulator += std::clamp(real_dt, 0.0, settings.max_frame_time);

        int steps = 0;
        while (accumulator >= settings.step && steps < settings.max_steps_per_frame)
        {
            accumulator -= settings.step;
            ++steps;
        }
        ticks += static_cast<std::uint64_t>(steps);

        if (accumulator >= settings.step)
        {
            // Still behind after the cap: drop whole steps so the game slows down instead of freezing
            const auto behind = static_cast<std::uint64_t>(accumulator / settings.step);
            accumulator -= static_cast<double>(behind) * settings.step;
            dropped_steps += behind;
            LOG_WARN("Simulation fell behind: dropped " << behind << " step(s) at tick " << ticks);
        }
        return steps;
    }

    double FixedStepClock::alpha() const
    {
        return accumulator / settings.step;
    }

    double FixedStepClock::step() const
    {
        return settings.step;
    }

    std::uint64_t FixedStepClock::tick() const
    {
        return ticks;
    }

    std::uint64_t FixedStepClock::droppedSteps() const
    {
        return dropped_steps;
    }

    void FixedStepClock::reset()
    {
        accumulator = 0.0;
        ticks = 0;
        dropped_steps = 0;
    }

    Stopwatch::Stopwatch() : start(std::chrono::steady_clock::now()) {}

    double Stopwatch::elapsedSeconds() const
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }

    double Stopwatch::restart()
    {
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - start).count();
        start = now;
        return elapsed;
    }
} // namespace ns_2f2d
