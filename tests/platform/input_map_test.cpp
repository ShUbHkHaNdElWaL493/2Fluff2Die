#include <gtest/gtest.h>

#include <algorithm>

#include "core/config.hpp"
#include "platform/input_map.hpp"

using ns_2f2d::Action;
using ns_2f2d::ACTION_COUNT;
using ns_2f2d::Binding;
using ns_2f2d::Config;
using ns_2f2d::InputMap;

namespace
{
    bool hasKey(const InputMap& map, Action action, SDL_Scancode key)
    {
        const auto& keys = map.binding(action).keys;
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }

    bool hasButton(const InputMap& map, Action action, SDL_GamepadButton button)
    {
        const auto& buttons = map.binding(action).buttons;
        return std::find(buttons.begin(), buttons.end(), button) != buttons.end();
    }
} // namespace

TEST(InputMapTest, DefaultsBindEveryActionToSomething)
{
    const InputMap map = InputMap::defaults();
    for (std::size_t i = 0; i < ACTION_COUNT; ++i)
    {
        const Binding& binding = map.binding(static_cast<Action>(i));
        EXPECT_FALSE(binding.keys.empty()) << ns_2f2d::actionName(static_cast<Action>(i));
        EXPECT_FALSE(binding.buttons.empty()) << ns_2f2d::actionName(static_cast<Action>(i));
    }
    EXPECT_TRUE(hasKey(map, Action::MOVE_LEFT, SDL_SCANCODE_A));
    EXPECT_TRUE(hasKey(map, Action::MOVE_LEFT, SDL_SCANCODE_LEFT));
    EXPECT_TRUE(hasButton(map, Action::JUMP, SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FLOAT_EQ(map.deadzone(), 0.25F);
}

TEST(InputMapTest, ConfigReplacesBindingsWithKeysAndButtons)
{
    Config config;
    config.loadString("[input]\n"
                      "jump = Return, gamepad:EAST\n"
                      "dodge = left shift\n"
                      "deadzone = 0.4\n");
    InputMap map = InputMap::defaults();
    EXPECT_TRUE(map.loadFromConfig(config));

    EXPECT_TRUE(hasKey(map, Action::JUMP, SDL_SCANCODE_RETURN));
    EXPECT_FALSE(hasKey(map, Action::JUMP, SDL_SCANCODE_SPACE)); // replaced, not appended
    EXPECT_TRUE(hasButton(map, Action::JUMP, SDL_GAMEPAD_BUTTON_EAST));
    EXPECT_FALSE(hasButton(map, Action::JUMP, SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_TRUE(hasKey(map, Action::DODGE, SDL_SCANCODE_LSHIFT));
    EXPECT_TRUE(map.binding(Action::DODGE).buttons.empty());
    EXPECT_FLOAT_EQ(map.deadzone(), 0.4F);

    // Untouched actions keep their defaults
    EXPECT_TRUE(hasKey(map, Action::PAUSE, SDL_SCANCODE_ESCAPE));
}

TEST(InputMapTest, BadEntriesAreSkippedAndKeepDefaults)
{
    Config config;
    config.loadString("[input]\n"
                      "jump = notakey, gamepad:nonsense\n"
                      "rage = r, gamepad:bogus\n"
                      "deadzone = 5\n");
    InputMap map = InputMap::defaults();
    EXPECT_FALSE(map.loadFromConfig(config));

    // jump had nothing valid: default stays
    EXPECT_TRUE(hasKey(map, Action::JUMP, SDL_SCANCODE_SPACE));
    // rage had one valid key: only that survives
    EXPECT_TRUE(hasKey(map, Action::RAGE, SDL_SCANCODE_R));
    EXPECT_TRUE(map.binding(Action::RAGE).buttons.empty());
    // out-of-range deadzone is rejected
    EXPECT_FLOAT_EQ(map.deadzone(), 0.25F);
}

TEST(InputMapTest, EmptyValueUnbindsTheAction)
{
    Config config;
    config.set("input.pause", "");
    InputMap map = InputMap::defaults();
    EXPECT_TRUE(map.loadFromConfig(config));
    EXPECT_TRUE(map.binding(Action::PAUSE).keys.empty());
    EXPECT_TRUE(map.binding(Action::PAUSE).buttons.empty());
}

TEST(InputMapTest, ButtonNamesRoundTrip)
{
    for (const char* name : {"south", "east", "west", "north", "back", "guide", "start", "lstick", "rstick",
                             "lshoulder", "rshoulder", "dpup", "dpdown", "dpleft", "dpright"})
    {
        const auto button = InputMap::buttonFromName(name);
        if (button.has_value())
        {
            EXPECT_STREQ(InputMap::buttonName(*button), name);
        }
        else
        {
            ADD_FAILURE() << "no button for name " << name;
        }
    }
    EXPECT_FALSE(InputMap::buttonFromName("triangle").has_value());
}

TEST(InputMapTest, DeadzoneSetterClamps)
{
    InputMap map = InputMap::defaults();
    map.setDeadzone(2.0F);
    EXPECT_LE(map.deadzone(), 0.95F);
    map.setDeadzone(-1.0F);
    EXPECT_FLOAT_EQ(map.deadzone(), 0.0F);
}
