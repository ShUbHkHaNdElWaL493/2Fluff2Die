#include <gtest/gtest.h>

#include <cmath>

#include "platform/input_mapper.hpp"

using ns_2f2d::Action;
using ns_2f2d::ActionFrame;
using ns_2f2d::InputMapper;

TEST(InputMapperTest, KeyPressAndReleaseProduceEdgesOnce)
{
    InputMapper mapper;

    mapper.onKey(SDL_SCANCODE_SPACE, true);
    ActionFrame frame = mapper.endFrame();
    EXPECT_TRUE(frame.isHeld(Action::JUMP));
    EXPECT_TRUE(frame.wasPressed(Action::JUMP));
    EXPECT_FALSE(frame.wasReleased(Action::JUMP));

    frame = mapper.endFrame(); // still held, no new edge
    EXPECT_TRUE(frame.isHeld(Action::JUMP));
    EXPECT_FALSE(frame.wasPressed(Action::JUMP));

    mapper.onKey(SDL_SCANCODE_SPACE, false);
    frame = mapper.endFrame();
    EXPECT_FALSE(frame.isHeld(Action::JUMP));
    EXPECT_TRUE(frame.wasReleased(Action::JUMP));
    EXPECT_FALSE(frame.wasPressed(Action::JUMP));

    frame = mapper.endFrame();
    EXPECT_FALSE(frame.wasReleased(Action::JUMP));
}

TEST(InputMapperTest, TapWithinOneFrameIsNotLost)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_J, true);
    mapper.onKey(SDL_SCANCODE_J, false);
    const ActionFrame frame = mapper.endFrame();
    EXPECT_TRUE(frame.wasPressed(Action::LIGHT_ATTACK));
    EXPECT_TRUE(frame.wasReleased(Action::LIGHT_ATTACK));
    EXPECT_FALSE(frame.isHeld(Action::LIGHT_ATTACK));
}

TEST(InputMapperTest, KeyboardAndGamepadShareAnAction)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_SPACE, true);
    mapper.onGamepadButton(SDL_GAMEPAD_BUTTON_SOUTH, true);
    EXPECT_TRUE(mapper.endFrame().wasPressed(Action::JUMP));

    // Releasing one device keeps the action held; it only ends when both are up
    mapper.onKey(SDL_SCANCODE_SPACE, false);
    ActionFrame frame = mapper.endFrame();
    EXPECT_TRUE(frame.isHeld(Action::JUMP));
    EXPECT_FALSE(frame.wasReleased(Action::JUMP));

    mapper.onGamepadButton(SDL_GAMEPAD_BUTTON_SOUTH, false);
    frame = mapper.endFrame();
    EXPECT_FALSE(frame.isHeld(Action::JUMP));
    EXPECT_TRUE(frame.wasReleased(Action::JUMP));
}

TEST(InputMapperTest, DiagonalMovementIsNormalized)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_W, true);
    mapper.onKey(SDL_SCANCODE_D, true);
    const ActionFrame frame = mapper.endFrame();
    EXPECT_NEAR(glm::length(frame.move), 1.0F, 1e-5F);
    EXPECT_GT(frame.move.x, 0.0F);
    EXPECT_GT(frame.move.y, 0.0F);
}

TEST(InputMapperTest, SingleDirectionAndOppositesCancel)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_A, true);
    ActionFrame frame = mapper.endFrame();
    EXPECT_NEAR(frame.move.x, -1.0F, 1e-6F);
    EXPECT_NEAR(frame.move.y, 0.0F, 1e-6F);

    mapper.onKey(SDL_SCANCODE_D, true); // left + right
    frame = mapper.endFrame();
    EXPECT_FLOAT_EQ(frame.move.x, 0.0F);
    EXPECT_FLOAT_EQ(frame.move.y, 0.0F);
}

TEST(InputMapperTest, StickInsideDeadzoneIsZero)
{
    InputMapper mapper;                                 // default deadzone 0.25
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, 6000); // ~0.18
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTY, -3000);
    const ActionFrame frame = mapper.endFrame();
    EXPECT_FLOAT_EQ(frame.move.x, 0.0F);
    EXPECT_FLOAT_EQ(frame.move.y, 0.0F);
}

TEST(InputMapperTest, StickIsRescaledAndYIsFlipped)
{
    InputMapper mapper;
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767);
    ActionFrame frame = mapper.endFrame();
    EXPECT_NEAR(frame.move.x, 1.0F, 1e-5F);

    // Pushing the stick up (negative in SDL) moves up (positive y) for us
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, 0);
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTY, -32768);
    frame = mapper.endFrame();
    EXPECT_NEAR(frame.move.y, 1.0F, 1e-5F);
    EXPECT_NEAR(frame.move.x, 0.0F, 1e-5F);

    // Halfway between the deadzone edge and full deflection reads about half
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTY, 0);
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, static_cast<std::int16_t>(0.625F * 32767.0F));
    frame = mapper.endFrame();
    EXPECT_NEAR(frame.move.x, 0.5F, 0.01F);

    // Diagonal stick never exceeds length 1
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767);
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTY, 32767);
    frame = mapper.endFrame();
    EXPECT_LE(glm::length(frame.move), 1.0F + 1e-5F);
}

TEST(InputMapperTest, KeysTakePriorityOverTheStick)
{
    InputMapper mapper;
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767);
    mapper.onKey(SDL_SCANCODE_A, true);
    const ActionFrame frame = mapper.endFrame();
    EXPECT_NEAR(frame.move.x, -1.0F, 1e-6F);
}

TEST(InputMapperTest, FocusLossReleasesEverything)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_W, true);
    mapper.onGamepadButton(SDL_GAMEPAD_BUTTON_WEST, true);
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX, 32767);
    mapper.endFrame();

    mapper.onFocusLost();
    const ActionFrame frame = mapper.endFrame();
    EXPECT_TRUE(frame.held.none());
    EXPECT_TRUE(frame.wasReleased(Action::MOVE_UP));
    EXPECT_TRUE(frame.wasReleased(Action::LIGHT_ATTACK));
    EXPECT_FLOAT_EQ(frame.move.x, 0.0F);
    EXPECT_FLOAT_EQ(frame.move.y, 0.0F);
}

TEST(InputMapperTest, GamepadResetClearsButtonsAndStick)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_SPACE, true);
    mapper.onGamepadButton(SDL_GAMEPAD_BUTTON_WEST, true);
    mapper.onGamepadAxis(SDL_GAMEPAD_AXIS_LEFTY, 32767);
    mapper.endFrame();

    mapper.onGamepadReset();
    const ActionFrame frame = mapper.endFrame();
    EXPECT_FALSE(frame.isHeld(Action::LIGHT_ATTACK));
    EXPECT_TRUE(frame.isHeld(Action::JUMP)); // keyboard is unaffected
    EXPECT_FLOAT_EQ(frame.move.y, 0.0F);
}

TEST(InputMapperTest, UnboundAndInvalidInputsAreIgnored)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_F9, true);                      // not bound
    mapper.onKey(SDL_SCANCODE_UNKNOWN, true);                 // invalid
    mapper.onGamepadButton(SDL_GAMEPAD_BUTTON_INVALID, true); // invalid
    EXPECT_TRUE(mapper.endFrame().held.none());
}

TEST(InputMapperTest, ReplacingTheMapRebindsImmediately)
{
    InputMapper mapper;
    mapper.onKey(SDL_SCANCODE_F, true);
    EXPECT_TRUE(mapper.endFrame().held.none());

    ns_2f2d::InputMap map = ns_2f2d::InputMap::defaults();
    map.binding(Action::INTERACT).keys = {SDL_SCANCODE_F};
    mapper.setMap(map);
    const ActionFrame frame = mapper.endFrame();
    EXPECT_TRUE(frame.isHeld(Action::INTERACT));
    EXPECT_TRUE(frame.wasPressed(Action::INTERACT));
}
