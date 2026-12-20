#include <gtest/gtest.h>

#include <set>
#include <string>

#include "platform/action.hpp"

using ns_2f2d::Action;
using ns_2f2d::ACTION_COUNT;
using ns_2f2d::actionFromName;
using ns_2f2d::actionName;

TEST(ActionTest, NamesRoundTrip)
{
    for (std::size_t i = 0; i < ACTION_COUNT; ++i)
    {
        const auto action = static_cast<Action>(i);
        const auto parsed = actionFromName(actionName(action));
        if (parsed.has_value())
        {
            EXPECT_EQ(*parsed, action);
        }
        else
        {
            ADD_FAILURE() << "no action for name " << actionName(action);
        }
    }
}

TEST(ActionTest, NamesAreUniqueAndLowerCase)
{
    std::set<std::string> seen;
    for (std::size_t i = 0; i < ACTION_COUNT; ++i)
    {
        const std::string name = actionName(static_cast<Action>(i));
        EXPECT_FALSE(name.empty());
        EXPECT_EQ(name.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ "), std::string::npos) << name;
        EXPECT_TRUE(seen.insert(name).second) << "duplicate name " << name;
    }
}

TEST(ActionTest, FromNameIsCaseInsensitiveAndRejectsUnknown)
{
    EXPECT_EQ(actionFromName("JUMP"), Action::JUMP);
    EXPECT_EQ(actionFromName("Light_Attack"), Action::LIGHT_ATTACK);
    EXPECT_FALSE(actionFromName("fly").has_value());
    EXPECT_FALSE(actionFromName("").has_value());
    EXPECT_FALSE(actionFromName("unknown").has_value());
}

TEST(ActionTest, OutOfRangeActionHasPlaceholderName)
{
    EXPECT_STREQ(actionName(Action::COUNT), "unknown");
}
