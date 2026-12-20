#include <gtest/gtest.h>

#include "data/table_loader.hpp"
#include "test_support.hpp"

using f2d_test::FruitTag;
using f2d_test::TempDir;
using ns_2f2d::DataErrors;
using ns_2f2d::IdTable;

namespace
{
    IdTable<FruitTag> load(const TempDir& dir, DataErrors& errors, const std::string& folder = "fruit")
    {
        IdTable<FruitTag> table;
        ns_2f2d::loadTable<FruitTag>(dir.path(), folder, f2d_test::parseFruit, table, errors);
        return table;
    }
} // namespace

TEST(TableLoaderTest, LoadsRecordsFromSeveralFilesInSortedPathOrder)
{
    TempDir dir;
    dir.write("fruit/b.json", R"([{"id":"cherry","sweetness":6}])");
    dir.write("fruit/a.json", R"([{"id":"apple","sweetness":3},{"id":"banana","sweetness":5}])");
    dir.write("fruit/sub/c.json", R"([{"id":"date","sweetness":9}])");
    DataErrors errors;
    const auto table = load(dir, errors);
    EXPECT_TRUE(errors.empty());
    ASSERT_EQ(table.size(), 4U);
    EXPECT_EQ(table.nameOf(table.idAt(0)), "apple");
    EXPECT_EQ(table.nameOf(table.idAt(1)), "banana");
    EXPECT_EQ(table.nameOf(table.idAt(2)), "cherry");
    EXPECT_EQ(table.nameOf(table.idAt(3)), "date");
    EXPECT_EQ(table.locationOf(table.find("banana")).file, "fruit/a.json");
    EXPECT_EQ(table.locationOf(table.find("banana")).field, "/1");
}

TEST(TableLoaderTest, EmptyFolderGivesEmptyTable)
{
    TempDir dir;
    std::filesystem::create_directories(dir.path() / "fruit");
    DataErrors errors;
    EXPECT_TRUE(load(dir, errors).empty());
    EXPECT_TRUE(errors.empty());
}

TEST(TableLoaderTest, NonJsonFilesAreIgnored)
{
    TempDir dir;
    dir.write("fruit/notes.txt", "not json at all");
    dir.write("fruit/a.json.bak", "[{");
    dir.write("fruit/a.json", R"([{"id":"apple","sweetness":3}])");
    DataErrors errors;
    EXPECT_EQ(load(dir, errors).size(), 1U);
    EXPECT_TRUE(errors.empty());
}

TEST(TableLoaderTest, MissingFolderIsAnError)
{
    TempDir dir;
    DataErrors errors;
    EXPECT_TRUE(load(dir, errors, "nope").empty());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].file, "nope");
    EXPECT_NE(errors.items()[0].message.find("data folder not found"), std::string::npos);
}

TEST(TableLoaderTest, SyntaxErrorsNameTheFileAndLine)
{
    TempDir dir;
    dir.write("fruit/bad.json", "[\n  {\"id\": \"apple\",\n  \"sweetness\" 3}\n]");
    DataErrors errors;
    const auto table = load(dir, errors);
    EXPECT_TRUE(table.empty());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].file, "fruit/bad.json");
    EXPECT_NE(errors.items()[0].message.find("line 3"), std::string::npos);
}

TEST(TableLoaderTest, ATopLevelThatIsNotAnArrayIsAnError)
{
    TempDir dir;
    dir.write("fruit/obj.json", R"({"id":"apple","sweetness":3})");
    DataErrors errors;
    EXPECT_TRUE(load(dir, errors).empty());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "");
    EXPECT_EQ(errors.items()[0].message, "must be an array of records");
}

TEST(TableLoaderTest, RecordsWithoutAValidIdAreReportedAndSkipped)
{
    TempDir dir;
    dir.write("fruit/a.json", R"([{"sweetness":1},{"id":7,"sweetness":1},{"id":"","sweetness":1},5,
                                  {"id":"ok","sweetness":2}])");
    DataErrors errors;
    const auto table = load(dir, errors);
    EXPECT_EQ(table.size(), 1U);
    ASSERT_EQ(errors.size(), 4U);
    EXPECT_EQ(errors.items()[0].field, "/0/id");
    EXPECT_EQ(errors.items()[0].message, "is required");
    EXPECT_EQ(errors.items()[1].field, "/1/id");
    EXPECT_EQ(errors.items()[1].message, "must be a string");
    EXPECT_EQ(errors.items()[2].field, "/2/id");
    EXPECT_EQ(errors.items()[2].message, "must not be empty");
    EXPECT_EQ(errors.items()[3].field, "/3");
}

TEST(TableLoaderTest, DuplicateIdsNameBothLocations)
{
    TempDir dir;
    dir.write("fruit/a.json", R"([{"id":"apple","sweetness":3}])");
    dir.write("fruit/b.json", R"([{"id":"pear","sweetness":2},{"id":"apple","sweetness":4}])");
    DataErrors errors;
    const auto table = load(dir, errors);
    EXPECT_EQ(table.size(), 2U);
    EXPECT_EQ(table.get(table.find("apple"))->sweetness, 3); // the first definition wins
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].file, "fruit/b.json");
    EXPECT_EQ(errors.items()[0].field, "/1/id");
    EXPECT_NE(errors.items()[0].message.find("duplicate fruit id 'apple'"), std::string::npos);
    EXPECT_NE(errors.items()[0].message.find("fruit/a.json:/0"), std::string::npos);
}

TEST(TableLoaderTest, FieldErrorsLeaveOutOnlyTheBadRecord)
{
    TempDir dir;
    dir.write("fruit/a.json", R"([{"id":"apple","sweetness":99},{"id":"pear","sweetness":2}])");
    DataErrors errors;
    const auto table = load(dir, errors);
    EXPECT_FALSE(table.find("apple").valid());
    EXPECT_TRUE(table.find("pear").valid());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "/0/sweetness");
}

TEST(TableLoaderTest, UnknownKeysAreErrors)
{
    TempDir dir;
    dir.write("fruit/a.json", R"([{"id":"apple","sweetness":3,"sweetnes":4}])");
    DataErrors errors;
    const auto table = load(dir, errors);
    EXPECT_TRUE(table.empty());
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "/0/sweetnes");
    EXPECT_EQ(errors.items()[0].message, "unknown key");
}

TEST(TableLoaderTest, ParseReturningNothingSkipsTheRecord)
{
    TempDir dir;
    dir.write("fruit/a.json", R"([{"id":"apple","sweetness":3}])");
    IdTable<FruitTag> table;
    DataErrors errors;
    ns_2f2d::loadTable<FruitTag>(
        dir.path(), "fruit",
        [](ns_2f2d::RecordReader& reader) -> std::optional<FruitTag::Record>
        {
            reader.integer("sweetness", 0, 10);
            return std::nullopt;
        },
        table, errors);
    EXPECT_TRUE(table.empty());
}
