#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "core/math.hpp"

namespace ns_2f2d
{
    /**
     * Everything the player can ask Bucky to do, independent of the device that asked.
     * Keys, gamepad buttons and the stick are mapped to these by InputMap; the rest of
     * the game never looks at raw devices.
     */
    enum class Action : std::uint8_t
    {
        MOVE_LEFT,
        MOVE_RIGHT,
        MOVE_UP,
        MOVE_DOWN,
        JUMP,
        LIGHT_ATTACK,
        HEAVY_ATTACK,
        DODGE,
        STYLE_SWAP,
        RAGE,
        INTERACT,
        PAUSE,
        COUNT
    };

    constexpr std::size_t ACTION_COUNT = static_cast<std::size_t>(Action::COUNT);

    constexpr std::size_t toIndex(Action action)
    {
        return static_cast<std::size_t>(action);
    }

    using ActionSet = std::bitset<ACTION_COUNT>;

    // Lower-case snake_case name, as used in config keys ("input.light_attack")
    const char* actionName(Action action);

    // Case-insensitive inverse of actionName; nullopt for unknown names (and for COUNT)
    std::optional<Action> actionFromName(std::string_view name);

    /**
     * One frame of player input, as the game loop's INPUT step produces it.
     *
     * held      actions down at the end of the frame
     * pressed   actions that went down during the frame (also set if pressed and released within it)
     * released  actions that went up during the frame
     * move      movement vector, x: -1 left .. +1 right, y: -1 down .. +1 up (away from the camera).
     *           Length never exceeds 1, so diagonals are not faster. Digital keys take priority over the stick.
     */
    struct ActionFrame
    {
            ActionSet held;
            ActionSet pressed;
            ActionSet released;
            Vec2 move{0.0F, 0.0F};

            bool isHeld(Action action) const
            {
                return held.test(toIndex(action));
            }

            bool wasPressed(Action action) const
            {
                return pressed.test(toIndex(action));
            }

            bool wasReleased(Action action) const
            {
                return released.test(toIndex(action));
            }
    };
} // namespace ns_2f2d
