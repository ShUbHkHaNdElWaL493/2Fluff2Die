#pragma once

#include <cstddef>
#include <cstdint>

namespace ns_2f2d
{
    /**
     * PCG32 random number generator (PCG-XSH-RR, 64-bit state, 32-bit output).
     *
     * All gameplay randomness goes through this class, never through <random>:
     * std:: distributions give different numbers on libstdc++, libc++ and MSVC,
     * while everything here is integer math and gives the same sequence on every OS.
     *
     * Seeds derive hierarchically with derive(), so one subsystem's draws never shift
     * another's: run -> district -> room -> wave.
     */
    class Pcg32
    {
        public:

            // Full generator state, e.g. for a run-suspend save
            struct State
            {
                    std::uint64_t state = 0;
                    std::uint64_t increment = 0;
            };

            static constexpr std::uint64_t k_default_stream = 0xda3e39cb94b95bdbULL;

            Pcg32();
            explicit Pcg32(std::uint64_t seed, std::uint64_t stream = k_default_stream);

            void seed(std::uint64_t seed, std::uint64_t stream = k_default_stream);

            std::uint32_t nextU32();

            // Uniform in [0, bound), without modulo bias. bound must be > 0.
            std::uint32_t below(std::uint32_t bound);

            // Uniform in [lo, hi], both inclusive (arguments may come in either order)
            std::int32_t range(std::int32_t lo, std::int32_t hi);

            // Uniform in [0, 1), 24 bits of precision
            float uniform01();

            // Uniform in [lo, hi)
            float rangeF(float lo, float hi);

            // True with probability p (p <= 0 never, p >= 1 always)
            bool chance(float p);

            // Uniform index into a container of the given size. size must be > 0.
            std::size_t index(std::size_t size);

            /**
             * Independent child generator for a sub-system or sub-seed.
             * Does not advance this generator; the same key always gives the same child.
             */
            Pcg32 derive(std::uint64_t key) const;

            State state() const;
            void setState(const State& state);

        private:

            std::uint64_t rng_state = 0;
            std::uint64_t rng_increment = 0;
    };

    // SplitMix64 mixing function: turns related 64-bit values into unrelated ones
    std::uint64_t splitMix64(std::uint64_t value);
} // namespace ns_2f2d
