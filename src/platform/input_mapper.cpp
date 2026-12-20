#include "platform/input_mapper.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ns_2f2d
{
    namespace
    {
        constexpr float AXIS_MAX = 32767.0F;

        bool inRange(SDL_Scancode scancode)
        {
            return scancode > SDL_SCANCODE_UNKNOWN && static_cast<std::size_t>(scancode) < SDL_SCANCODE_COUNT;
        }

        bool inRange(SDL_GamepadButton button)
        {
            return button > SDL_GAMEPAD_BUTTON_INVALID && static_cast<std::size_t>(button) < SDL_GAMEPAD_BUTTON_COUNT;
        }
    } // namespace

    InputMapper::InputMapper() : InputMapper(InputMap::defaults()) {}

    InputMapper::InputMapper(InputMap input_map) : input_map(std::move(input_map)) {}

    void InputMapper::setMap(InputMap new_map)
    {
        input_map = std::move(new_map);
        refreshHeld();
    }

    const InputMap& InputMapper::map() const
    {
        return input_map;
    }

    void InputMapper::onKey(SDL_Scancode scancode, bool down)
    {
        if (!inRange(scancode)) return;
        keys_down.set(static_cast<std::size_t>(scancode), down);
        refreshHeld();
    }

    void InputMapper::onGamepadButton(SDL_GamepadButton button, bool down)
    {
        if (!inRange(button)) return;
        buttons_down.set(static_cast<std::size_t>(button), down);
        refreshHeld();
    }

    void InputMapper::onGamepadAxis(SDL_GamepadAxis axis, std::int16_t value)
    {
        const float normalized = std::clamp(static_cast<float>(value) / AXIS_MAX, -1.0F, 1.0F);
        if (axis == SDL_GAMEPAD_AXIS_LEFTX)
        {
            stick_x = normalized;
        }
        else if (axis == SDL_GAMEPAD_AXIS_LEFTY)
        {
            stick_y = -normalized; // SDL: down is positive; ours: up is positive
        }
    }

    void InputMapper::onGamepadReset()
    {
        buttons_down.reset();
        stick_x = 0.0F;
        stick_y = 0.0F;
        refreshHeld();
    }

    void InputMapper::onFocusLost()
    {
        keys_down.reset();
        buttons_down.reset();
        stick_x = 0.0F;
        stick_y = 0.0F;
        refreshHeld();
    }

    ActionSet InputMapper::computeHeld() const
    {
        ActionSet held_now;
        for (std::size_t i = 0; i < ACTION_COUNT; ++i)
        {
            const Binding& binding = input_map.binding(static_cast<Action>(i));
            const bool key_held =
                std::any_of(binding.keys.begin(), binding.keys.end(), [this](SDL_Scancode scancode)
                            { return inRange(scancode) && keys_down.test(static_cast<std::size_t>(scancode)); });
            const bool button_held =
                std::any_of(binding.buttons.begin(), binding.buttons.end(), [this](SDL_GamepadButton button)
                            { return inRange(button) && buttons_down.test(static_cast<std::size_t>(button)); });
            held_now.set(i, key_held || button_held);
        }
        return held_now;
    }

    void InputMapper::refreshHeld()
    {
        const ActionSet held_now = computeHeld();
        latched_pressed |= held_now & ~current_held;
        latched_released |= current_held & ~held_now;
        current_held = held_now;
    }

    Vec2 InputMapper::computeMove(const ActionSet& held_now) const
    {
        // Digital: opposite directions cancel; diagonals are normalized so they are not faster
        Vec2 digital(0.0F, 0.0F);
        digital.x += held_now.test(toIndex(Action::MOVE_RIGHT)) ? 1.0F : 0.0F;
        digital.x -= held_now.test(toIndex(Action::MOVE_LEFT)) ? 1.0F : 0.0F;
        digital.y += held_now.test(toIndex(Action::MOVE_UP)) ? 1.0F : 0.0F;
        digital.y -= held_now.test(toIndex(Action::MOVE_DOWN)) ? 1.0F : 0.0F;
        if (digital.x != 0.0F || digital.y != 0.0F)
        {
            return glm::normalize(digital);
        }

        // Analog: radial deadzone, then rescale so the edge of the deadzone maps to 0 and full deflection to 1
        const Vec2 stick(stick_x, stick_y);
        const float length = glm::length(stick);
        const float dead = input_map.deadzone();
        if (length <= dead || length <= 0.0F)
        {
            return Vec2(0.0F, 0.0F);
        }
        const float scaled = std::min((length - dead) / (1.0F - dead), 1.0F);
        return stick / length * scaled;
    }

    ActionFrame InputMapper::endFrame()
    {
        ActionFrame frame;
        frame.held = current_held;
        frame.pressed = latched_pressed;
        frame.released = latched_released;
        frame.move = computeMove(current_held);

        latched_pressed.reset();
        latched_released.reset();
        return frame;
    }
} // namespace ns_2f2d
