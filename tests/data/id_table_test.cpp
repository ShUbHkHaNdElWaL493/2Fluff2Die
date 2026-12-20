#include <gtest/gtest.h>

#include "data/id_table.hpp"
#include "test_support.hpp"

using f2d_test::FruitTag;
using ns_2f2d::DataErrors;
using ns_2f2d::DataLocation;
using ns_2f2d::Id;
using ns_2f2d::IdTable;
using ns_2f2d::Ref;

namespace
{
    IdTable<FruitTag> makeTable()
    {
        IdTable<FruitTag> table;
        table.add("apple", {3}, {"fruit.json", "/0"});
        table.add("lemon", {1}, {"fruit.json", "/1"});
        return table;
    }
} // namespace

TEST(IdTableTest, DefaultIdIsInvalid)
{
    const Id<FruitTag> id;
    EXPECT_FALSE(id.valid());
    EXPECT_FALSE(static_cast<bool>(id));
    EXPECT_EQ(id, Id<FruitTag>{});
}

TEST(IdTableTest, AddAssignsDenseIndicesInOrder)
{
    IdTable<FruitTag> table;
    EXPECT_TRUE(table.empty());
    const auto apple = table.add("apple", {3}, {"f.json", "/0"});
    const auto lemon = table.add("lemon", {1}, {"f.json", "/1"});
    EXPECT_EQ(apple.index, 0U);
    EXPECT_EQ(lemon.index, 1U);
    EXPECT_EQ(table.size(), 2U);
    EXPECT_NE(apple, lemon);
    EXPECT_EQ(table.idAt(1), lemon);
}

TEST(IdTableTest, FindGetNameAndLocation)
{
    const auto table = makeTable();
    const auto lemon = table.find("lemon");
    ASSERT_TRUE(lemon.valid());
    ASSERT_NE(table.get(lemon), nullptr);
    EXPECT_EQ(table.get(lemon)->sweetness, 1);
    EXPECT_EQ(table.nameOf(lemon), "lemon");
    EXPECT_EQ(table.locationOf(lemon).file, "fruit.json");
    EXPECT_EQ(table.locationOf(lemon).field, "/1");
    EXPECT_EQ(table.all().size(), 2U);
}

TEST(IdTableTest, UnknownAndInvalidIdsResolveToNothing)
{
    const auto table = makeTable();
    EXPECT_FALSE(table.find("durian").valid());
    EXPECT_EQ(table.get(Id<FruitTag>{}), nullptr);
    EXPECT_EQ(table.get(Id<FruitTag>{99}), nullptr);
    EXPECT_FALSE(table.contains(Id<FruitTag>{2}));
    EXPECT_EQ(table.nameOf(Id<FruitTag>{}), "");
    EXPECT_TRUE(table.locationOf(Id<FruitTag>{}).file.empty());
}

TEST(IdTableTest, DuplicateNamesAreRejectedAndChangeNothing)
{
    auto table = makeTable();
    EXPECT_FALSE(table.add("apple", {9}, {"other.json", "/0"}).valid());
    EXPECT_EQ(table.size(), 2U);
    EXPECT_EQ(table.get(table.find("apple"))->sweetness, 3);
}

TEST(IdTableTest, MutableAccessEditsTheRecord)
{
    auto table = makeTable();
    table.getMutable(table.find("apple"))->sweetness = 8;
    EXPECT_EQ(table.get(table.find("apple"))->sweetness, 8);
    EXPECT_EQ(table.getMutable(Id<FruitTag>{}), nullptr);
}

TEST(IdTableTest, RefStartsUnresolved)
{
    const Ref<FruitTag> ref;
    EXPECT_TRUE(ref.name.empty());
    EXPECT_FALSE(ref.id.valid());
}

TEST(IdTableTest, StableAgainstKeepsOldIndicesAndAppendsNewNames)
{
    const auto previous = makeTable(); // apple=0, lemon=1
    IdTable<FruitTag> fresh;           // file order changed, plus a new fruit, values edited
    fresh.add("mango", {7}, {"f.json", "/0"});
    fresh.add("lemon", {2}, {"f.json", "/1"});
    fresh.add("apple", {4}, {"f.json", "/2"});
    DataErrors errors;
    const auto result = std::move(fresh).stableAgainst(previous, errors);
    EXPECT_TRUE(errors.empty());
    ASSERT_EQ(result.size(), 3U);
    EXPECT_EQ(result.find("apple").index, 0U);
    EXPECT_EQ(result.find("lemon").index, 1U);
    EXPECT_EQ(result.find("mango").index, 2U);
    EXPECT_EQ(result.get(result.find("apple"))->sweetness, 4); // new values
    EXPECT_EQ(result.locationOf(result.find("apple")).field, "/2");
}

TEST(IdTableTest, StableAgainstReportsRemovedNamesAtTheirOldLocation)
{
    const auto previous = makeTable();
    IdTable<FruitTag> fresh;
    fresh.add("apple", {3}, {"f.json", "/0"});
    DataErrors errors;
    const auto result = std::move(fresh).stableAgainst(previous, errors);
    EXPECT_TRUE(result.empty());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].file, "fruit.json");
    EXPECT_EQ(errors.items()[0].field, "/1");
    EXPECT_NE(errors.items()[0].message.find("'lemon' was removed"), std::string::npos);
}
