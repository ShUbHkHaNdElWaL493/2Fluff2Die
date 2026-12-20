#include <gtest/gtest.h>

#include <SDL3/SDL_events.h>

#include "core/config.hpp"
#include "platform/platform.hpp"

using ns_2f2d::Action;
using ns_2f2d::Config;
using ns_2f2d::Platform;
using ns_2f2d::PlatformSettings;

namespace
{
    // "dummy" is SDL's display-less video driver: windows exist, nothing is shown. Works in CI.
    PlatformSettings headlessSettings()
    {
        PlatformSettings settings;
        settings.video_driver = "dummy";
        settings.width = 640;
        settings.height = 360;
        return settings;
    }

    void pushKey(SDL_Scancode scancode, bool down)
    {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = scancode;
        event.key.down = down;
        event.key.repeat = false;
        ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    }

    void pushSimple(SDL_EventType type)
    {
        SDL_Event event{};
        event.type = type;
        ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();
    }
} // namespace

TEST(PlatformTest, SettingsFromConfigUseValuesAndFallBack)
{
    Config config;
    config.loadString("[window]\n"
                      "title = Test Title\n"
                      "width = 800\n"
                      "height = 450\n"
                      "fullscreen = true\n"
                      "resizable = false\n"
                      "video_driver = dummy\n");
    const PlatformSettings settings = PlatformSettings::fromConfig(config);
    EXPECT_EQ(settings.title, "Test Title");
    EXPECT_EQ(settings.width, 800);
    EXPECT_EQ(settings.height, 450);
    EXPECT_TRUE(settings.fullscreen);
    EXPECT_FALSE(settings.resizable);
    EXPECT_EQ(settings.video_driver, "dummy");

    const PlatformSettings defaults = PlatformSettings::fromConfig(Config{});
    EXPECT_EQ(defaults.width, 1280);
    EXPECT_EQ(defaults.height, 720);
    EXPECT_FALSE(defaults.fullscreen);

    Config bad;
    bad.set("window.width", "0");
    EXPECT_EQ(PlatformSettings::fromConfig(bad).width, 1280);
}

TEST(PlatformTest, OpensAWindowWithTheRequestedSize)
{
    const auto platform = Platform::create(headlessSettings());
    ASSERT_NE(platform, nullptr);
    ASSERT_NE(platform->window(), nullptr);
    EXPECT_EQ(platform->windowSize().width, 640);
    EXPECT_EQ(platform->windowSize().height, 360);
    EXPECT_GE(platform->pixelSize().width, 640);
}

TEST(PlatformTest, KeyEventsBecomeActions)
{
    const auto platform = Platform::create(headlessSettings());
    ASSERT_NE(platform, nullptr);

    pushKey(SDL_SCANCODE_SPACE, true);
    pushKey(SDL_SCANCODE_D, true);
    const auto events = platform->pumpEvents();
    EXPECT_FALSE(events.quit);
    auto frame = platform->sampleInput();
    EXPECT_TRUE(frame.wasPressed(Action::JUMP));
    EXPECT_TRUE(frame.isHeld(Action::MOVE_RIGHT));
    EXPECT_NEAR(frame.move.x, 1.0F, 1e-5F);

    pushKey(SDL_SCANCODE_SPACE, false);
    platform->pumpEvents();
    frame = platform->sampleInput();
    EXPECT_TRUE(frame.wasReleased(Action::JUMP));
    EXPECT_TRUE(frame.isHeld(Action::MOVE_RIGHT));
}

TEST(PlatformTest, GamepadButtonEventsBecomeActions)
{
    const auto platform = Platform::create(headlessSettings());
    ASSERT_NE(platform, nullptr);

    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
    event.gbutton.down = true;
    ASSERT_TRUE(SDL_PushEvent(&event)) << SDL_GetError();

    platform->pumpEvents();
    EXPECT_TRUE(platform->sampleInput().wasPressed(Action::LIGHT_ATTACK));
}

TEST(PlatformTest, QuitAndFocusLossAreReported)
{
    const auto platform = Platform::create(headlessSettings());
    ASSERT_NE(platform, nullptr);

    pushKey(SDL_SCANCODE_W, true);
    platform->pumpEvents();
    EXPECT_TRUE(platform->sampleInput().isHeld(Action::MOVE_UP));

    pushSimple(SDL_EVENT_WINDOW_FOCUS_LOST);
    auto events = platform->pumpEvents();
    EXPECT_TRUE(events.focus_lost);
    EXPECT_FALSE(events.quit);
    EXPECT_TRUE(platform->sampleInput().held.none()); // focus loss released the key

    pushSimple(SDL_EVENT_QUIT);
    events = platform->pumpEvents();
    EXPECT_TRUE(events.quit);

    // The next pump starts clean
    EXPECT_FALSE(platform->pumpEvents().quit);
}

TEST(PlatformTest, CanBeRecreatedAfterBeingDestroyed)
{
    for (int i = 0; i < 2; ++i)
    {
        const auto platform = Platform::create(headlessSettings());
        ASSERT_NE(platform, nullptr) << "attempt " << i;
        EXPECT_NE(platform->window(), nullptr);
    }
}

TEST(PlatformTest, ReplacingTheInputMapChangesBindings)
{
    const auto platform = Platform::create(headlessSettings());
    ASSERT_NE(platform, nullptr);

    ns_2f2d::InputMap map = ns_2f2d::InputMap::defaults();
    map.binding(Action::INTERACT).keys = {SDL_SCANCODE_F};
    platform->setInputMap(map);

    pushKey(SDL_SCANCODE_F, true);
    platform->pumpEvents();
    EXPECT_TRUE(platform->sampleInput().wasPressed(Action::INTERACT));
}
