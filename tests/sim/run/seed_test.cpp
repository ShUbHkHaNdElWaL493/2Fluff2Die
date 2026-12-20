#include <gtest/gtest.h>

#include <set>

#include "core/random.hpp"
#include "sim/run/seed.hpp"

using namespace ns_2f2d;

// Known values: a seed that changes with the compiler or a refactor would silently change every run
TEST(SeedTest, DeriveSeedMatchesKnownValues)
{
    EXPECT_EQ(deriveSeed(0, 0), 0x2d0f28c7e7e786b2ULL);
    EXPECT_EQ(deriveSeed(1, 0), 0x48416938ef0dcf6fULL);
    EXPECT_EQ(deriveSeed(1, 1), 0xd11f5a75f7215b2aULL);
    EXPECT_EQ(deriveSeed(12345, 7), 0x9d05ac1a651e0f85ULL);
    EXPECT_EQ(deriveSeed(0xFFFFFFFFFFFFFFFFULL, 3), 0x24bd54f6fd24cdd6ULL);
}

TEST(SeedTest, SameInputsGiveTheSameSeed)
{
    EXPECT_EQ(roomSeed(districtSeed(42, 0), 5), roomSeed(districtSeed(42, 0), 5));
    EXPECT_EQ(attemptSeed(99, 3), attemptSeed(99, 3));
}

TEST(SeedTest, DifferentSaltsAndParentsGiveDifferentSeeds)
{
    std::set<std::uint64_t> seen;
    for (std::uint64_t run = 0; run < 20; ++run)
    {
        for (std::uint64_t node = 0; node < 24; ++node)
        {
            seen.insert(roomSeed(districtSeed(run, 0), node));
        }
    }
    EXPECT_EQ(seen.size(), 20U * 24U);
    EXPECT_NE(districtSeed(1, 0), districtSeed(1, 1));
    EXPECT_NE(districtSeed(1, 0), districtSeed(2, 0));
}

TEST(SeedTest, LevelsDoNotCollide)
{
    // The same number used as a district index, an attempt and a node must not give the same child
    EXPECT_NE(districtSeed(7, 3), attemptSeed(7, 3));
    EXPECT_NE(attemptSeed(7, 3), roomSeed(7, 3));
    EXPECT_NE(districtSeed(7, 3), roomSeed(7, 3));
}

TEST(SeedTest, ASiblingsDrawsNeverShiftAnother)
{
    const std::uint64_t district = districtSeed(1234, 0);
    Pcg32 room_a(roomSeed(district, 1));
    const std::uint32_t first = room_a.nextU32();

    Pcg32 room_b(roomSeed(district, 2)); // drawing a lot from another room changes nothing for room 1
    for (int i = 0; i < 1000; ++i)
        room_b.nextU32();
    Pcg32 room_a_again(roomSeed(district, 1));
    EXPECT_EQ(room_a_again.nextU32(), first);
}
