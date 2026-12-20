#include "sim/run/seed.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr std::uint64_t GOLDEN = 0x9E3779B97F4A7C15ULL;
        constexpr std::uint64_t SALT_OFFSET = 0xD1B54A32D192ED03ULL;
        constexpr std::uint64_t DISTRICT_BASE = 0x44495354ULL << 16; // "DIST"
        constexpr std::uint64_t ATTEMPT_BASE = 0x41545450ULL << 16;  // "ATTP"
        constexpr std::uint64_t ROOM_BASE = 0x524F4F4DULL << 16;     // "ROOM"

        std::uint64_t mix(std::uint64_t x)
        {
            x += GOLDEN;
            std::uint64_t z = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31U);
        }
    } // namespace

    std::uint64_t deriveSeed(std::uint64_t parent, std::uint64_t salt)
    {
        return mix(parent ^ (salt * GOLDEN + SALT_OFFSET));
    }

    std::uint64_t districtSeed(std::uint64_t run_seed, std::uint64_t district_index)
    {
        return deriveSeed(run_seed, DISTRICT_BASE + district_index);
    }

    std::uint64_t attemptSeed(std::uint64_t district_seed, std::uint64_t attempt)
    {
        return deriveSeed(district_seed, ATTEMPT_BASE + attempt);
    }

    std::uint64_t roomSeed(std::uint64_t district_seed, std::uint64_t node_index)
    {
        return deriveSeed(district_seed, ROOM_BASE + node_index);
    }
} // namespace ns_2f2d
