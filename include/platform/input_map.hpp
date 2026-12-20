#pragma once

#include <array>
#include <optional>
#include <string_view>
#include <vector>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_scancode.h>

#include "core/config.hpp"
#include "platform/action.hpp"

namespace ns_2f2d
{
    // The physical inputs that trigger one action; any one of them is enough
    struct Binding
    {
            std::vector<SDL_Scancode> keys;
            std::vector<SDL_GamepadButton> buttons;
    };

    /**
     * Which keys and gamepad buttons trigger which Action, plus the left-stick deadzone.
     *
     * Config overrides (all optional), e.g.:
     *     [input]
     *     jump = space, gamepad:south
     *     dodge = left shift, gamepad:east     ; keys use SDL names: "Space", "Left Shift", "Return", "F5", ...
     *     deadzone = 0.3
     * A value replaces that action's defaults. Gamepad buttons are written "gamepad:<name>" with
     * name one of: south east west north back guide start lstick rstick lshoulder rshoulder
     * dpup dpdown dpleft dpright. An empty value unbinds the action.
     */
    class InputMap
    {
        public:

            // The built-in controls (placeholders until the game's control scheme is final)
            static InputMap defaults();

            /**
             * Applies "input.*" overrides from the config. A name that does not parse is logged and skipped;
             * an action with no valid entry keeps its current binding. Returns false if anything was skipped.
             */
            bool loadFromConfig(const Config& config);

            const Binding& binding(Action action) const;
            Binding& binding(Action action);

            // Stick values below this fraction of full deflection count as zero (0 .. 0.95)
            float deadzone() const;
            void setDeadzone(float value);

            // Gamepad button <-> name used in config files; nullopt / nullptr for unknown
            static std::optional<SDL_GamepadButton> buttonFromName(std::string_view name);
            static const char* buttonName(SDL_GamepadButton button);

        private:

            std::array<Binding, ACTION_COUNT> bindings;
            float stick_deadzone = 0.25F;
    };
} // namespace ns_2f2d
