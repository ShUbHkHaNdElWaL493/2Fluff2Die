#include <gtest/gtest.h>

#include "data/data_errors.hpp"

using ns_2f2d::DataError;
using ns_2f2d::DataErrors;

TEST(DataErrorsTest, StartsEmptyAndCollectsInOrder)
{
    DataErrors errors;
    EXPECT_TRUE(errors.empty());
    errors.add("a.json", "/0/hp", "is required");
    errors.add("b.json", "", "bad");
    ASSERT_EQ(errors.size(), 2U);
    EXPECT_FALSE(errors.empty());
    EXPECT_EQ(errors.items()[0].file, "a.json");
    EXPECT_EQ(errors.items()[1].message, "bad");
    errors.clear();
    EXPECT_TRUE(errors.empty());
}

TEST(DataErrorsTest, FormatNamesFileFieldAndMessage)
{
    EXPECT_EQ(DataErrors::format(DataError{"archetypes/cats.json", "/3/hp", "must be between 1 and 9999"}),
              "archetypes/cats.json:/3/hp: must be between 1 and 9999");
}

TEST(DataErrorsTest, FormatOmitsTheFieldForWholeFileErrors)
{
    EXPECT_EQ(DataErrors::format(DataError{"cats.json", "", "must be an array of records"}),
              "cats.json: must be an array of records");
}

TEST(DataErrorsTest, LogAllIsSafeWithAndWithoutErrors)
{
    DataErrors errors;
    errors.logAll();
    errors.add("a.json", "/0", "oops");
    errors.logAll();
    SUCCEED();
}
