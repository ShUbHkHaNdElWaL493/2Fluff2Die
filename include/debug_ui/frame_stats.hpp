#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace ns_2f2d
{
    /**
     * Rolling statistics over the most recent frame times, for the performance panel.
     *
     *     stats.push(frame_seconds);        // once per frame
     *     stats.averageMs(), stats.fps(), stats.p99Ms(), stats.historyMs()
     *
     * Samples that cannot be real (NaN, negative, longer than MAX_SAMPLE_SECONDS) are ignored,
     * so one debugger pause does not wreck the numbers. Pure CPU: no SDL, no ImGui.
     */
    class FrameStats
    {
        public:

            static constexpr std::size_t CAPACITY = 240; // four seconds at 60 fps
            static constexpr double MAX_SAMPLE_SECONDS = 10.0;

            void push(double seconds);
            void reset();

            std::size_t count() const;

            // All zero while there are no samples
            double averageMs() const;
            double minMs() const;
            double maxMs() const;
            double p99Ms() const; // the frame time 99% of recent frames stayed under
            double fps() const;   // 1000 / averageMs()

            // Oldest first, for plotting
            std::vector<float> historyMs() const;

        private:

            std::array<float, CAPACITY> samples{};
            std::size_t next = 0; // slot the next sample goes to
            std::size_t filled = 0;
    };
} // namespace ns_2f2d
