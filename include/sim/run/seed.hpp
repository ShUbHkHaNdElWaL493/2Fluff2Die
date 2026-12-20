#pragma once

#include <cstdint>

namespace ns_2f2d
{
    /**
     * A child seed from a parent seed and a salt (ARCHITECTURE "Determinism": seeds derive
     * hierarchically, so one subsystem's draws never shift another's). Integer-only
     * (splitmix64 finalizer), so every compiler and OS gives the same value.
     */
    std::uint64_t deriveSeed(std::uint64_t parent, std::uint64_t salt);

    // run seed -> district seed -> generation attempt (rerolls) ; district seed -> room seed (per node)
    std::uint64_t districtSeed(std::uint64_t run_seed, std::uint64_t district_index);
    std::uint64_t attemptSeed(std::uint64_t district_seed, std::uint64_t attempt);
    std::uint64_t roomSeed(std::uint64_t district_seed, std::uint64_t node_index);
} // namespace ns_2f2d
