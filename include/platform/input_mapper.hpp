#pragma once

#include <bitset>
#include <cstdint>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>

#include "platform/action.hpp"
#include "platform/input_map.hpp"

namespace ns_2f2d
{
    /**
     * Turns raw device events into one ActionFrame per game-loop frame.
     *
     * Feed it every key, button and axis event as it arrives, then call endFrame() once per
     * frame. It needs no SDL_Init and no window, so it is unit-testable and can also be driven
     * by recorded or scripted input.
     *
     * Edge rules: a press that is released again before endFrame() is still reported as
     * pressed (and released) in that frame, so a fast tap is never lost.
     */
    class InputMapper
    {
        public:

            InputMapper();
            explicit InputMapper(InputMap input_map);

            void setMap(InputMap new_map);
            const InputMap& map() const;

            void onKey(SDL_Scancode scancode, bool down);
            void onGamepadButton(SDL_GamepadButton button, bool down);

            // value is SDL's raw range -32768..32767. Only the left stick moves Bucky.
            void onGamepadAxis(SDL_GamepadAxis axis, std::int16_t value);

            // A gamepad went away: forget its buttons and stick
            void onGamepadReset();

            // The window lost focus: release everything so no key stays "stuck"
            void onFocusLost();

            // Closes the current frame and starts the next one
            ActionFrame endFrame();

        private:

            ActionSet computeHeld() const;
            void refreshHeld();
            Vec2 computeMove(const ActionSet& held_now) const;

            InputMap input_map;
            std::bitset<SDL_SCANCODE_COUNT> keys_down;
            std::bitset<SDL_GAMEPAD_BUTTON_COUNT> buttons_down;
            float stick_x = 0.0F; // -1 left .. +1 right
            float stick_y = 0.0F; // -1 down .. +1 up

            ActionSet current_held;
            ActionSet latched_pressed;
            ActionSet latched_released;
    };
} // namespace ns_2f2d
