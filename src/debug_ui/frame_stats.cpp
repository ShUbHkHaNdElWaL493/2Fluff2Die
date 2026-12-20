#include "debug_ui/frame_stats.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace ns_2f2d
{
    namespace
    {
        constexpr double MS_PER_SECOND = 1000.0;
        constexpr double P99 = 0.99;
    } // namespace

    void FrameStats::push(double seconds)
    {
        if (!std::isfinite(seconds) || seconds < 0.0 || seconds > MAX_SAMPLE_SECONDS)
        {
            return;
        }
        samples[next] = static_cast<float>(seconds * MS_PER_SECOND);
        next = (next + 1) % CAPACITY;
        filled = std::min(filled + 1, CAPACITY);
    }

    void FrameStats::reset()
    {
        next = 0;
        filled = 0;
    }

    std::size_t FrameStats::count() const
    {
        return filled;
    }

    double FrameStats::averageMs() const
    {
        if (filled == 0)
        {
            return 0.0;
        }
        const double sum = std::accumulate(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(filled), 0.0);
        return sum / static_cast<double>(filled);
    }

    double FrameStats::minMs() const
    {
        if (filled == 0)
        {
            return 0.0;
        }
        return *std::min_element(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(filled));
    }

    double FrameStats::maxMs() const
    {
        if (filled == 0)
        {
            return 0.0;
        }
        return *std::max_element(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(filled));
    }

    double FrameStats::p99Ms() const
    {
        if (filled == 0)
        {
            return 0.0;
        }
        std::vector<float> sorted(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(filled));
        const auto rank = static_cast<std::size_t>(std::ceil(P99 * static_cast<double>(filled)));
        const std::size_t index = std::min(std::max<std::size_t>(rank, 1), filled) - 1;
        std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(index), sorted.end());
        return sorted[index];
    }

    double FrameStats::fps() const
    {
        const double average = averageMs();
        return average > 0.0 ? MS_PER_SECOND / average : 0.0;
    }

    std::vector<float> FrameStats::historyMs() const
    {
        std::vector<float> history;
        history.reserve(filled);
        // Once the ring is full the oldest sample sits where the next one will go
        const std::size_t start = filled == CAPACITY ? next : 0;
        for (std::size_t i = 0; i < filled; ++i)
        {
            history.push_back(samples[(start + i) % CAPACITY]);
        }
        return history;
    }
} // namespace ns_2f2d
