#include <gtest/gtest.h>

#include <set>

#include "run_test_support.hpp"
#include "sim/run/district_graph.hpp"

using namespace f2d_test;

namespace
{
    bool has(const std::vector<Violation>& violations, Rule rule)
    {
        for (const Violation& v : violations)
        {
            if (v.rule == rule) return true;
        }
        return false;
    }

    // layers: std | std roost | market std | duel
    DistrictGraph validGraph(const RunRig& rig)
    {
        DistrictGraph g;
        g.layer_count = 4;
        g.widths = {1, 2, 2, 1};
        auto set = [&](int layer, int slot, RoomTypeId type, std::uint8_t edges)
        {
            GraphNode& n = g.nodes[static_cast<std::size_t>(nodeIndex(layer, slot))];
            n.type = type;
            n.edges = edges;
            n.arena = rig.arena;
        };
        set(0, 0, rig.standard, 0b11);
        set(1, 0, rig.standard, 0b01);
        set(1, 1, rig.roost, 0b10);
        set(2, 0, rig.market, 0b01);
        set(2, 1, rig.standard, 0b01);
        set(3, 0, rig.duel, 0);
        return g;
    }

    GraphNode& nodeAt(DistrictGraph& g, int layer, int slot)
    {
        return g.nodes[static_cast<std::size_t>(nodeIndex(layer, slot))];
    }

    std::vector<int> signature(const DistrictGraph& g)
    {
        std::vector<int> out{g.layer_count};
        for (int layer = 0; layer < g.layer_count; ++layer)
        {
            for (int slot = 0; slot < g.widths[static_cast<std::size_t>(layer)]; ++slot)
            {
                out.push_back(static_cast<int>(g.at(layer, slot).type.index));
                out.push_back(g.at(layer, slot).edges);
            }
        }
        return out;
    }
} // namespace

TEST(DistrictGraphTest, AHandBuiltGraphIsValid)
{
    RunRig rig;
    EXPECT_TRUE(validateDistrict(validGraph(rig), rig.types).empty());
}

TEST(DistrictGraphTest, EveryRuleIsEnforced)
{
    RunRig rig(10, 3, 2, 3);

    DistrictGraph g = validGraph(rig);
    nodeAt(g, 0, 0).type = rig.roost;
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::ENTRY_NOT_STANDARD));

    g = validGraph(rig);
    nodeAt(g, 1, 0).type = rig.duel; // a Duel in the middle
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::DUEL_PLACEMENT));

    g = validGraph(rig);
    nodeAt(g, 3, 0).type = rig.standard; // the last layer is not a Duel
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::DUEL_PLACEMENT));

    g = validGraph(rig);
    nodeAt(g, 2, 0).type = rig.standard; // no Market before the Duel
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::NO_MARKET_BEFORE_DUEL));

    g = validGraph(rig);
    nodeAt(g, 1, 0).type = rig.market; // Market (layer 1) -> Market (layer 2)
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::MARKET_AFTER_MARKET));

    g = validGraph(rig);
    nodeAt(g, 1, 0).type = rig.mini;
    nodeAt(g, 1, 1).type = rig.mini; // max one Mini-boss per layer
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::LAYER_LIMIT));

    g = validGraph(rig);
    nodeAt(g, 0, 0).edges = 0b01; // nothing leads to layer 1 slot 1
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::UNREACHABLE));

    g = validGraph(rig);
    nodeAt(g, 1, 0).edges = 0; // a room with no way on
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::DEAD_END));

    g = validGraph(rig);
    g.layer_count = 2;
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::BAD_SHAPE));

    g = validGraph(rig);
    nodeAt(g, 2, 1).type = RoomTypeId{};
    EXPECT_TRUE(has(validateDistrict(g, rig.types), Rule::BAD_SHAPE));
}

TEST(DistrictGraphTest, GeneratedGraphsAlwaysSatisfyTheRulesAndTheDistrictsRanges)
{
    RunRig rig(10, 3, 2, 3, 4, 7);
    const DistrictDef& district = *rig.districts.get(rig.district);
    for (std::uint64_t seed = 0; seed < 1000; ++seed)
    {
        const GenerationResult result = generateDistrict(seed, district, rig.types);
        ASSERT_TRUE(result.valid) << "seed " << seed;
        EXPECT_TRUE(validateDistrict(result.graph, rig.types).empty());
        EXPECT_GE(result.graph.layer_count, 4);
        EXPECT_LE(result.graph.layer_count, 7);
        EXPECT_EQ(result.graph.widths[0], 1);
        EXPECT_EQ(result.graph.widths[static_cast<std::size_t>(result.graph.layer_count - 1)], 1);
        for (int layer = 0; layer < result.graph.layer_count; ++layer)
        {
            EXPECT_GE(result.graph.widths[static_cast<std::size_t>(layer)], 1);
            EXPECT_LE(result.graph.widths[static_cast<std::size_t>(layer)], 3);
            for (int slot = 0; slot < result.graph.widths[static_cast<std::size_t>(layer)]; ++slot)
            {
                EXPECT_EQ(result.graph.at(layer, slot).arena, rig.arena);
            }
        }
    }
}

TEST(DistrictGraphTest, AGraphIsDeterministicAndSeedsDiffer)
{
    RunRig rig(10, 3, 2, 3, 4, 7);
    const DistrictDef& district = *rig.districts.get(rig.district);
    EXPECT_EQ(signature(generateDistrict(77, district, rig.types).graph),
              signature(generateDistrict(77, district, rig.types).graph));
    std::set<std::vector<int>> shapes;
    for (std::uint64_t seed = 0; seed < 50; ++seed)
    {
        shapes.insert(signature(generateDistrict(seed, district, rig.types).graph));
    }
    EXPECT_GT(shapes.size(), 20U);
}

TEST(DistrictGraphTest, AFailingAttemptIsRerolledNotPatched)
{
    // Markets dominate, so the Market before the Duel often has a Market behind it: those attempts fail
    RunRig rig(10, 0, 0, 2, 4, 4);
    rig.types.getMutable(rig.market)->weight = 40;
    const DistrictDef& district = *rig.districts.get(rig.district);
    int rerolled = 0;
    for (std::uint64_t seed = 0; seed < 500; ++seed)
    {
        const GenerationResult result = generateDistrict(seed, district, rig.types);
        if (result.attempts > 1 && result.valid) ++rerolled;
        EXPECT_EQ(result.attempts, generateDistrict(seed, district, rig.types).attempts); // same path every time
    }
    EXPECT_GT(rerolled, 0);
}

TEST(DistrictGraphTest, AnImpossibleDistrictGivesUpWithoutCrashing)
{
    // Only Markets can fill the middle, so a Market always follows a Market
    RunRig rig(0, 0, 0, 1, 4, 4);
    rig.types.getMutable(rig.market)->weight = 5;
    const DistrictDef& district = *rig.districts.get(rig.district);
    const GenerationResult result = generateDistrict(1, district, rig.types);
    EXPECT_FALSE(result.valid);
    EXPECT_EQ(result.attempts, MAX_GENERATION_ATTEMPTS);
}
