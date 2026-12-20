#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "data/record_reader.hpp"

using ns_2f2d::DataErrors;
using ns_2f2d::RecordReader;

namespace
{
    // The json must outlive the reader, so tests keep it in a local next to the reader
    nlohmann::json parse(const char* text)
    {
        return nlohmann::json::parse(text);
    }
} // namespace

TEST(RecordReaderTest, ReadsEveryTypeFromAValidRecord)
{
    const auto json = parse(R"({"name":"Bucky","hp":120,"speed":2.5,"flies":true})");
    DataErrors errors;
    RecordReader reader(json, "cats.json", "/0", errors);
    EXPECT_EQ(reader.string("name"), "Bucky");
    EXPECT_EQ(reader.integer("hp", 1, 9999), 120);
    EXPECT_DOUBLE_EQ(reader.number("speed", 0.0, 50.0), 2.5);
    EXPECT_TRUE(reader.boolean("flies"));
    reader.finish();
    EXPECT_TRUE(errors.empty());
    EXPECT_EQ(reader.file(), "cats.json");
    EXPECT_EQ(reader.path(), "/0");
}

TEST(RecordReaderTest, MissingRequiredKeysAreReportedWithTheirPath)
{
    const auto json = parse("{}");
    DataErrors errors;
    RecordReader reader(json, "cats.json", "/3", errors);
    EXPECT_EQ(reader.string("name"), "");
    EXPECT_EQ(reader.integer("hp", 1, 9999), 1); // safe value: 0 pulled into the range
    EXPECT_DOUBLE_EQ(reader.number("speed", 0.0, 50.0), 0.0);
    EXPECT_FALSE(reader.boolean("flies"));
    ASSERT_EQ(errors.size(), 4U);
    EXPECT_EQ(errors.items()[0].file, "cats.json");
    EXPECT_EQ(errors.items()[0].field, "/3/name");
    EXPECT_EQ(errors.items()[0].message, "is required");
    EXPECT_EQ(errors.items()[1].field, "/3/hp");
}

TEST(RecordReaderTest, OptionalKeysFallBackWithoutErrors)
{
    const auto json = parse("{}");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    EXPECT_EQ(reader.string("tag", "none"), "none");
    EXPECT_EQ(reader.integer("n", 0, 10, 7), 7);
    EXPECT_DOUBLE_EQ(reader.number("x", 0.0, 1.0, 0.5), 0.5);
    EXPECT_TRUE(reader.boolean("b", true));
    EXPECT_TRUE(errors.empty());
}

TEST(RecordReaderTest, WrongTypesAreReportedAndFallBack)
{
    const auto json = parse(R"({"name":5,"hp":"many","speed":"fast","flies":1})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    EXPECT_EQ(reader.string("name", "x"), "x");
    EXPECT_EQ(reader.integer("hp", 0, 10, 4), 4);
    EXPECT_DOUBLE_EQ(reader.number("speed", 0.0, 9.0, 3.0), 3.0);
    EXPECT_TRUE(reader.boolean("flies", true));
    ASSERT_EQ(errors.size(), 4U);
    EXPECT_EQ(errors.items()[0].message, "must be a string");
    EXPECT_EQ(errors.items()[1].message, "must be an integer");
    EXPECT_EQ(errors.items()[2].message, "must be a number");
    EXPECT_EQ(errors.items()[3].message, "must be true or false");
}

TEST(RecordReaderTest, OutOfRangeValuesAreReported)
{
    const auto json = parse(R"({"hp":0,"big":10000,"speed":51.5,"huge":18446744073709551615})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/1", errors);
    reader.integer("hp", 1, 9999);
    reader.integer("big", 1, 9999);
    reader.number("speed", 0.0, 50.0);
    reader.integer("huge", 0, 100);
    ASSERT_EQ(errors.size(), 4U);
    EXPECT_EQ(errors.items()[0].message, "must be between 1 and 9999");
    EXPECT_EQ(errors.items()[0].field, "/1/hp");
    EXPECT_EQ(errors.items()[2].message, "must be between 0.0 and 50.0");
}

TEST(RecordReaderTest, RangeBoundsAreInclusive)
{
    const auto json = parse(R"({"lo":1,"hi":9999})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    EXPECT_EQ(reader.integer("lo", 1, 9999), 1);
    EXPECT_EQ(reader.integer("hi", 1, 9999), 9999);
    EXPECT_TRUE(errors.empty());
}

TEST(RecordReaderTest, AFloatIsNotAnInteger)
{
    const auto json = parse(R"({"hp":1.5,"whole":2})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    reader.integer("hp", 0, 10);
    EXPECT_DOUBLE_EQ(reader.number("whole", 0.0, 10.0), 2.0); // integers are fine as numbers
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].message, "must be an integer");
}

TEST(RecordReaderTest, FinishReportsUnreadKeysOnly)
{
    const auto json = parse(R"({"hp":5,"hp_max":9,"flavour":"x"})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/2", errors);
    reader.integer("hp", 0, 10);
    reader.finish();
    ASSERT_EQ(errors.size(), 2U);
    EXPECT_EQ(errors.items()[0].message, "unknown key");
    EXPECT_EQ(errors.items()[0].field, "/2/flavour");
    EXPECT_EQ(errors.items()[1].field, "/2/hp_max");
}

TEST(RecordReaderTest, AKeyReadAsOptionalCountsAsReadEvenWhenAbsent)
{
    const auto json = parse(R"({"hp":5})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    reader.integer("hp", 0, 10);
    reader.string("note", "");
    reader.finish();
    EXPECT_TRUE(errors.empty());
}

TEST(RecordReaderTest, NestedObjectsReportDeepPaths)
{
    const auto json = parse(R"({"hitbox":{"w":10,"h":-1}})");
    DataErrors errors;
    RecordReader reader(json, "moves.json", "/0", errors);
    auto hitbox_opt = reader.object("hitbox");
    if (!hitbox_opt.has_value())
    {
        FAIL() << "the nested reader is missing";
    }
    RecordReader& hitbox = *hitbox_opt;
    EXPECT_EQ(hitbox.path(), "/0/hitbox");
    hitbox.integer("w", 0, 100);
    hitbox.integer("h", 0, 100);
    hitbox.finish();
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "/0/hitbox/h");
}

TEST(RecordReaderTest, ObjectArraysGiveOneReaderPerElement)
{
    const auto json = parse(R"({"hits":[{"dmg":5},{"dmg":-2}]})");
    DataErrors errors;
    RecordReader reader(json, "moves.json", "/4", errors);
    auto hits = reader.objectArray("hits");
    ASSERT_EQ(hits.size(), 2U);
    hits[0].integer("dmg", 0, 100);
    hits[1].integer("dmg", 0, 100);
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "/4/hits/1/dmg");
}

TEST(RecordReaderTest, ArrayElementsOfTheWrongTypeAreReported)
{
    const auto json = parse(R"({"hits":[{"dmg":5}, 7],"tags":["a", 3, "c"]})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    EXPECT_EQ(reader.objectArray("hits").size(), 2U);
    const auto tags = reader.stringArray("tags");
    ASSERT_EQ(tags.size(), 2U);
    EXPECT_EQ(tags[1], "c");
    ASSERT_EQ(errors.size(), 2U);
    EXPECT_EQ(errors.items()[0].field, "/0/hits/1");
    EXPECT_EQ(errors.items()[0].message, "must be an object");
    EXPECT_EQ(errors.items()[1].field, "/0/tags/1");
    EXPECT_EQ(errors.items()[1].message, "must be a string");
}

TEST(RecordReaderTest, MissingOrMistypedContainersAreReported)
{
    const auto json = parse(R"({"hits":5})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    EXPECT_TRUE(reader.objectArray("hits").empty());
    EXPECT_TRUE(reader.stringArray("tags").empty());
    EXPECT_FALSE(reader.object("box").has_value());
    EXPECT_TRUE(reader.stringArray("more", false).empty()); // optional: no error
    EXPECT_FALSE(reader.object("opt", false).has_value());
    ASSERT_EQ(errors.size(), 3U);
    EXPECT_EQ(errors.items()[0].message, "must be an array");
    EXPECT_EQ(errors.items()[1].message, "is required");
}

TEST(RecordReaderTest, ANonObjectRecordIsOneErrorAndGettersStaySilent)
{
    const auto json = parse("[1,2]");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/5", errors);
    EXPECT_EQ(reader.string("name"), "");
    EXPECT_EQ(reader.integer("hp", 0, 5), 0);
    reader.finish();
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "/5");
    EXPECT_EQ(errors.items()[0].message, "must be an object");
}

TEST(RecordReaderTest, KeysAreEscapedInPointers)
{
    const auto json = parse(R"({"a/b":"x","c~d":1})");
    DataErrors errors;
    RecordReader reader(json, "f.json", "/0", errors);
    reader.integer("a/b", 0, 1, 0);
    reader.finish(); // "c~d" is unread
    ASSERT_EQ(errors.size(), 2U);
    EXPECT_EQ(errors.items()[0].field, "/0/a~1b");
    EXPECT_EQ(errors.items()[1].field, "/0/c~0d");
    EXPECT_EQ(ns_2f2d::escapePointerToken("a/b~c"), "a~1b~0c");
}

TEST(RecordReaderTest, FailAddsACustomErrorAtAKey)
{
    const auto json = parse(R"({"active":9,"total":5})");
    DataErrors errors;
    RecordReader reader(json, "moves.json", "/0", errors);
    reader.fail("active", "must fit inside total");
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_EQ(errors.items()[0].field, "/0/active");
}
