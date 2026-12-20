#include <gtest/gtest.h>

#include "data/catalog.hpp"
#include "test_support.hpp"

using f2d_test::BasketTag;
using f2d_test::FruitTag;
using f2d_test::TempDir;
using ns_2f2d::Catalog;
using ns_2f2d::DataErrors;

namespace
{
    constexpr const char* FRUIT_JSON = R"([{"id":"apple","sweetness":3},{"id":"lemon","sweetness":1}])";
    constexpr const char* BASKET_JSON = R"([{"id":"b1","fruit":"lemon","count":4},{"id":"b2","fruit":"apple"}])";

    void registerTables(Catalog& catalog)
    {
        catalog.addTable<FruitTag>("fruit", f2d_test::parseFruit);
        catalog.addTable<BasketTag>("baskets", f2d_test::parseBasket, f2d_test::linkBaskets);
    }
} // namespace

TEST(CatalogTest, LoadsAndLinksTables)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON);
    dir.write("baskets/b.json", BASKET_JSON);
    Catalog catalog;
    registerTables(catalog);
    EXPECT_EQ(catalog.generation(), 0U);

    DataErrors errors;
    ASSERT_TRUE(catalog.load(dir.path(), errors));
    EXPECT_TRUE(errors.empty());
    EXPECT_EQ(catalog.generation(), 1U);

    const auto& fruit = catalog.table<FruitTag>();
    const auto& baskets = catalog.table<BasketTag>();
    ASSERT_EQ(fruit.size(), 2U);
    ASSERT_EQ(baskets.size(), 2U);
    const auto* b1 = baskets.get(baskets.find("b1"));
    ASSERT_NE(b1, nullptr);
    EXPECT_EQ(b1->count, 4);
    EXPECT_EQ(b1->fruit.id, fruit.find("lemon"));
    EXPECT_EQ(fruit.get(b1->fruit.id)->sweetness, 1);
    EXPECT_EQ(baskets.get(baskets.find("b2"))->count, 1); // optional default
}

TEST(CatalogTest, FoldersListsEveryRegisteredTable)
{
    Catalog catalog;
    registerTables(catalog);
    const auto folders = catalog.folders();
    ASSERT_EQ(folders.size(), 2U);
    EXPECT_EQ(folders[0], "fruit");
    EXPECT_EQ(folders[1], "baskets");
}

TEST(CatalogTest, AnUnknownReferenceIsAnErrorAtTheReferringRecord)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON);
    dir.write("baskets/b.json", R"([{"id":"b1","fruit":"lemon"},{"id":"b2","fruit":"durian"}])");
    Catalog catalog;
    registerTables(catalog);
    DataErrors errors;
    EXPECT_FALSE(catalog.load(dir.path(), errors));
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].file, "baskets/b.json");
    EXPECT_EQ(errors.items()[0].field, "/1/fruit");
    EXPECT_EQ(errors.items()[0].message, "unknown fruit id 'durian'");
    EXPECT_EQ(catalog.generation(), 0U);
    EXPECT_TRUE(catalog.table<BasketTag>().empty()); // nothing was committed
}

TEST(CatalogTest, ReportsErrorsFromEveryTableInOneLoadAndCommitsNothing)
{
    TempDir dir;
    dir.write("fruit/f.json", R"([{"id":"apple","sweetness":99}])");
    dir.write("baskets/b.json", R"([{"id":"b1","fruit":"apple","count":0}])");
    Catalog catalog;
    registerTables(catalog);
    DataErrors errors;
    EXPECT_FALSE(catalog.load(dir.path(), errors));
    ASSERT_EQ(errors.size(), 2U);
    EXPECT_EQ(errors.items()[0].file, "fruit/f.json");
    EXPECT_EQ(errors.items()[1].file, "baskets/b.json");
    EXPECT_TRUE(catalog.table<FruitTag>().empty());
    EXPECT_EQ(catalog.generation(), 0U);
}

TEST(CatalogTest, AFailedReloadKeepsTheOldDataAndGeneration)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON);
    dir.write("baskets/b.json", BASKET_JSON);
    Catalog catalog;
    registerTables(catalog);
    DataErrors errors;
    ASSERT_TRUE(catalog.load(dir.path(), errors));

    dir.write("fruit/f.json", R"([{"id":"apple","sweetness":)"); // half-written file
    DataErrors reload_errors;
    EXPECT_FALSE(catalog.load(dir.path(), reload_errors));
    EXPECT_FALSE(reload_errors.empty());
    EXPECT_EQ(catalog.generation(), 1U);
    EXPECT_EQ(catalog.table<FruitTag>().size(), 2U);
    EXPECT_EQ(catalog.table<FruitTag>().get(catalog.table<FruitTag>().find("apple"))->sweetness, 3);
}

TEST(CatalogTest, ReloadKeepsExistingIndicesAndAppendsNewIds)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON); // apple=0, lemon=1
    dir.write("baskets/b.json", BASKET_JSON);
    Catalog catalog;
    registerTables(catalog);
    DataErrors errors;
    ASSERT_TRUE(catalog.load(dir.path(), errors));
    const auto apple = catalog.table<FruitTag>().find("apple");
    const auto lemon = catalog.table<FruitTag>().find("lemon");

    // New order, one edit, one new fruit
    dir.write("fruit/f.json",
              R"([{"id":"mango","sweetness":8},{"id":"lemon","sweetness":2},{"id":"apple","sweetness":4}])");
    DataErrors reload_errors;
    ASSERT_TRUE(catalog.load(dir.path(), reload_errors)) << ns_2f2d::DataErrors::format(reload_errors.items()[0]);
    EXPECT_EQ(catalog.generation(), 2U);

    const auto& fruit = catalog.table<FruitTag>();
    EXPECT_EQ(fruit.find("apple"), apple);
    EXPECT_EQ(fruit.find("lemon"), lemon);
    EXPECT_EQ(fruit.find("mango").index, 2U);
    EXPECT_EQ(fruit.get(apple)->sweetness, 4);
    // Links were re-resolved against the new table
    const auto& baskets = catalog.table<BasketTag>();
    EXPECT_EQ(baskets.get(baskets.find("b1"))->fruit.id, lemon);
}

TEST(CatalogTest, ReloadThatRemovesAnIdFailsAndKeepsTheOldData)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON);
    dir.write("baskets/b.json", R"([{"id":"b2","fruit":"apple"}])");
    Catalog catalog;
    registerTables(catalog);
    DataErrors errors;
    ASSERT_TRUE(catalog.load(dir.path(), errors));

    dir.write("fruit/f.json", R"([{"id":"apple","sweetness":3}])"); // lemon removed
    DataErrors reload_errors;
    EXPECT_FALSE(catalog.load(dir.path(), reload_errors));
    ASSERT_EQ(reload_errors.size(), 1U);
    EXPECT_NE(reload_errors.items()[0].message.find("'lemon' was removed"), std::string::npos);
    EXPECT_EQ(catalog.table<FruitTag>().size(), 2U);
    EXPECT_EQ(catalog.generation(), 1U);
}

TEST(CatalogTest, LoadAppendsToExistingErrorsAndJudgesOnlyItsOwn)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON);
    dir.write("baskets/b.json", BASKET_JSON);
    Catalog catalog;
    registerTables(catalog);
    DataErrors errors;
    errors.add("earlier.json", "", "old problem");
    EXPECT_TRUE(catalog.load(dir.path(), errors));
    EXPECT_EQ(errors.size(), 1U);
}

TEST(CatalogTest, ALinkCanReferToATableRegisteredLater)
{
    TempDir dir;
    dir.write("fruit/f.json", FRUIT_JSON);
    dir.write("baskets/b.json", BASKET_JSON);
    Catalog catalog;
    catalog.addTable<BasketTag>("baskets", f2d_test::parseBasket, f2d_test::linkBaskets); // before fruit
    catalog.addTable<FruitTag>("fruit", f2d_test::parseFruit);
    DataErrors errors;
    EXPECT_TRUE(catalog.load(dir.path(), errors));
}
