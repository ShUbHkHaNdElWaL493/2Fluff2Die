#include "core/random.hpp"

#include <utility>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr std::uint64_t k_multiplier = 6364136223846793005ULL;
        constexpr std::uint64_t k_default_seed = 0x853c49e6748fea9bULL;
    } // namespace

    std::uint64_t splitMix64(std::uint64_t value)
    {
        value += 0x9e3779b97f4a7c15ULL;
        value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31U);
    }

    Pcg32::Pcg32() : Pcg32(k_default_seed) {}

    Pcg32::Pcg32(std::uint64_t seed, std::uint64_t stream)
    {
        this->seed(seed, stream);
    }

    void Pcg32::seed(std::uint64_t seed, std::uint64_t stream)
    {
        // Reference pcg32_srandom_r
        rng_state = 0U;
        rng_increment = (stream << 1U) | 1U;
        nextU32();
        rng_state += seed;
        nextU32();
    }

    std::uint32_t Pcg32::nextU32()
    {
        const std::uint64_t old_state = rng_state;
        rng_state = old_state * k_multiplier + rng_increment;
        const auto xorshifted = static_cast<std::uint32_t>(((old_state >> 18U) ^ old_state) >> 27U);
        const auto rotation = static_cast<std::uint32_t>(old_state >> 59U);
        return (xorshifted >> rotation) | (xorshifted << ((32U - rotation) & 31U));
    }

    std::uint32_t Pcg32::below(std::uint32_t bound)
    {
        F2D_ASSERT(bound > 0U, "Pcg32::below needs a positive bound");
        // Reject the low values that would make r % bound uneven (reference pcg32_boundedrand_r)
        const std::uint32_t threshold = (0U - bound) % bound;
        for (;;)
        {
            const std::uint32_t r = nextU32();
            if (r >= threshold) return r % bound;
        }
    }

    std::int32_t Pcg32::range(std::int32_t lo, std::int32_t hi)
    {
        if (lo > hi) std::swap(lo, hi);
        const auto span = static_cast<std::uint64_t>(static_cast<std::int64_t>(hi) - lo) + 1U;
        if (span > 0xffffffffULL)
        {
            // The full int32 range: every 32-bit value is valid
            return static_cast<std::int32_t>(static_cast<std::int64_t>(nextU32()) + lo);
        }
        const std::uint32_t offset = below(static_cast<std::uint32_t>(span));
        return static_cast<std::int32_t>(static_cast<std::int64_t>(lo) + offset);
    }

    float Pcg32::uniform01()
    {
        return static_cast<float>(nextU32() >> 8U) * (1.0F / 16777216.0F);
    }

    float Pcg32::rangeF(float lo, float hi)
    {
        return lo + (hi - lo) * uniform01();
    }

    bool Pcg32::chance(float p)
    {
        return uniform01() < p;
    }

    std::size_t Pcg32::index(std::size_t size)
    {
        F2D_ASSERT(size > 0U && size <= 0xffffffffULL, "Pcg32::index needs a size in [1, 2^32), got " << size);
        return below(static_cast<std::uint32_t>(size));
    }

    Pcg32 Pcg32::derive(std::uint64_t key) const
    {
        const std::uint64_t mixed_key = splitMix64(key);
        return Pcg32(splitMix64(rng_state ^ mixed_key), splitMix64(rng_increment ^ mixed_key));
    }

    Pcg32::State Pcg32::state() const
    {
        return State{rng_state, rng_increment};
    }

    void Pcg32::setState(const State& state)
    {
        rng_state = state.state;
        rng_increment = state.increment | 1U; // the increment must be odd
    }
} // namespace ns_2f2d
