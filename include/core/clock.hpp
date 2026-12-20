#pragma once

#include <chrono>
#include <cstdint>

namespace ns_2f2d
{
    /**
     * Fixed-timestep clock for the simulation (see ARCHITECTURE.md 1.5).
     *
     * Each frame, feed it the real elapsed time; it says how many fixed sim steps to run
     * and how far the renderer should interpolate between the last two sim states:
     *
     *     const int steps = clock.beginFrame(stopwatch.restart());
     *     for (int i = 0; i < steps; ++i) simulate(clock.step());
     *     render(clock.alpha());
     *
     * It never reads the system clock itself, so it is fully deterministic and testable.
     */
    class FixedStepClock
    {
        public:

            struct Settings
            {
                    double step = 1.0 / 60.0;     // seconds per sim step
                    double max_frame_time = 0.25; // longer frames are clamped (debugger pause, window drag)
                    int max_steps_per_frame = 5;  // spiral-of-death guard: extra steps are dropped
            };

            FixedStepClock();
            explicit FixedStepClock(const Settings& settings);

            // Adds real_dt (seconds) and returns how many sim steps to run this frame
            int beginFrame(double real_dt);

            // Interpolation factor between the previous and current sim state, in [0, 1)
            double alpha() const;

            double step() const;

            // Total sim steps run so far (the sim's frame number)
            std::uint64_t tick() const;

            // Total sim steps skipped because a frame needed more than max_steps_per_frame
            std::uint64_t droppedSteps() const;

            void reset();

        private:

            Settings settings;
            double accumulator = 0.0;
            std::uint64_t ticks = 0;
            std::uint64_t dropped_steps = 0;
    };

    // Measures real time with a monotonic clock
    class Stopwatch
    {
        public:

            Stopwatch();

            // Seconds since construction or the last restart()
            double elapsedSeconds() const;

            // Returns elapsedSeconds() and starts timing again from now
            double restart();

        private:

            std::chrono::steady_clock::time_point start;
    };
} // namespace ns_2f2d
