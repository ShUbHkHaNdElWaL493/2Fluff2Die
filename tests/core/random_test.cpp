#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>

#include "core/random.hpp"

using ns_2f2d::Pcg32;

TEST(Pcg32Test, MatchesReferenceOutput)
{
    // Reference: pcg32-demo from pcg-random.org, seeded with (42, 54)
    Pcg32 rng(42U, 54U);
    const std::array<std::uint32_t, 6> expected = {0xa15c02b7U, 0x7b47f409U, 0xba1d3330U,
                                                   0x83d2f293U, 0xbfa4784bU, 0xcbed606eU};
    for (const std::uint32_t value : expected)
    {
        EXPECT_EQ(rng.nextU32(), value);
    }
}

TEST(Pcg32Test, IsDeterministicAndSeedSensitive)
{
    Pcg32 a(1234U);
    Pcg32 b(1234U);
    Pcg32 c(1235U);
    bool any_difference = false;
    for (int i = 0; i < 100; ++i)
    {
        const std::uint32_t va = a.nextU32();
        EXPECT_EQ(va, b.nextU32());
        any_difference = any_difference || (va != c.nextU32());
    }
    EXPECT_TRUE(any_difference);
}

TEST(Pcg32Test, RangeStaysInBoundsAndHitsEveryValue)
{
    Pcg32 rng(7U);
    std::array<int, 7> seen{};
    for (int i = 0; i < 10000; ++i)
    {
        const std::int32_t v = rng.range(-3, 3);
        ASSERT_GE(v, -3);
        ASSERT_LE(v, 3);
        const int slot = v + 3;
        ++seen[static_cast<std::size_t>(slot)];
    }
    for (const int count : seen)
    {
        // Expected ~1428 each; a broken generator lands far outside this
        EXPECT_GT(count, 1200);
        EXPECT_LT(count, 1650);
    }

    EXPECT_EQ(rng.range(5, 5), 5);
    const std::int32_t swapped = rng.range(10, 0);
    EXPECT_GE(swapped, 0);
    EXPECT_LE(swapped, 10);

    // Full int32 range must not overflow
    const std::int32_t lo = std::numeric_limits<std::int32_t>::min();
    const std::int32_t hi = std::numeric_limits<std::int32_t>::max();
    for (int i = 0; i < 100; ++i)
    {
        const std::int32_t v = rng.range(lo, hi);
        EXPECT_GE(v, lo);
        EXPECT_LE(v, hi);
    }
}

TEST(Pcg32Test, FloatsChanceAndIndex)
{
    Pcg32 rng(99U);
    double sum = 0.0;
    int hits = 0;
    for (int i = 0; i < 10000; ++i)
    {
        const float u = rng.uniform01();
        ASSERT_GE(u, 0.0F);
        ASSERT_LT(u, 1.0F);
        sum += u;

        const float r = rng.rangeF(2.0F, 4.0F);
        ASSERT_GE(r, 2.0F);
        ASSERT_LT(r, 4.0F);

        hits += rng.chance(0.25F) ? 1 : 0;

        ASSERT_LT(rng.index(3), 3U);
    }
    EXPECT_NEAR(sum / 10000.0, 0.5, 0.015);
    EXPECT_GT(hits, 2200);
    EXPECT_LT(hits, 2800);

    EXPECT_FALSE(rng.chance(0.0F));
    EXPECT_TRUE(rng.chance(1.0F));
}

TEST(Pcg32Test, DeriveGivesIndependentReproducibleChildren)
{
    Pcg32 parent(2024U);
    const Pcg32::State before = parent.state();

    Pcg32 room1 = parent.derive(1U);
    Pcg32 room1_again = parent.derive(1U);
    Pcg32 room2 = parent.derive(2U);

    // Deriving does not advance the parent
    EXPECT_EQ(parent.state().state, before.state);
    EXPECT_EQ(parent.state().increment, before.increment);

    bool differs_from_sibling = false;
    bool differs_from_parent = false;
    for (int i = 0; i < 50; ++i)
    {
        const std::uint32_t v = room1.nextU32();
        EXPECT_EQ(v, room1_again.nextU32());
        differs_from_sibling = differs_from_sibling || (v != room2.nextU32());
        differs_from_parent = differs_from_parent || (v != parent.nextU32());
    }
    EXPECT_TRUE(differs_from_sibling);
    EXPECT_TRUE(differs_from_parent);
}

TEST(Pcg32Test, StateRoundTrips)
{
    Pcg32 rng(5U);
    rng.nextU32();
    const Pcg32::State saved = rng.state();
    const std::uint32_t next = rng.nextU32();

    Pcg32 restored;
    restored.setState(saved);
    EXPECT_EQ(restored.nextU32(), next);
}
