#include "platform/input_map.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        struct ButtonName
        {
                const char* name;
                SDL_GamepadButton button;
        };

        constexpr ButtonName BUTTON_NAMES[] = {
            {"south", SDL_GAMEPAD_BUTTON_SOUTH},
            {"east", SDL_GAMEPAD_BUTTON_EAST},
            {"west", SDL_GAMEPAD_BUTTON_WEST},
            {"north", SDL_GAMEPAD_BUTTON_NORTH},
            {"back", SDL_GAMEPAD_BUTTON_BACK},
            {"guide", SDL_GAMEPAD_BUTTON_GUIDE},
            {"start", SDL_GAMEPAD_BUTTON_START},
            {"lstick", SDL_GAMEPAD_BUTTON_LEFT_STICK},
            {"rstick", SDL_GAMEPAD_BUTTON_RIGHT_STICK},
            {"lshoulder", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
            {"rshoulder", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
            {"dpup", SDL_GAMEPAD_BUTTON_DPAD_UP},
            {"dpdown", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
            {"dpleft", SDL_GAMEPAD_BUTTON_DPAD_LEFT},
            {"dpright", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        };

        constexpr float MAX_DEADZONE = 0.95F;

        std::string trim(std::string_view s)
        {
            const auto is_space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
            while (!s.empty() && is_space(s.front()))
                s.remove_prefix(1);
            while (!s.empty() && is_space(s.back()))
                s.remove_suffix(1);
            return std::string(s);
        }

        std::string toLower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        void bind(InputMap& map, Action action, std::vector<SDL_Scancode> keys, std::vector<SDL_GamepadButton> buttons)
        {
            map.binding(action) = Binding{std::move(keys), std::move(buttons)};
        }
    } // namespace

    InputMap InputMap::defaults()
    {
        InputMap map;
        bind(map, Action::MOVE_LEFT, {SDL_SCANCODE_A, SDL_SCANCODE_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT});
        bind(map, Action::MOVE_RIGHT, {SDL_SCANCODE_D, SDL_SCANCODE_RIGHT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT});
        bind(map, Action::MOVE_UP, {SDL_SCANCODE_W, SDL_SCANCODE_UP}, {SDL_GAMEPAD_BUTTON_DPAD_UP});
        bind(map, Action::MOVE_DOWN, {SDL_SCANCODE_S, SDL_SCANCODE_DOWN}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN});
        bind(map, Action::JUMP, {SDL_SCANCODE_SPACE}, {SDL_GAMEPAD_BUTTON_SOUTH});
        bind(map, Action::LIGHT_ATTACK, {SDL_SCANCODE_J}, {SDL_GAMEPAD_BUTTON_WEST});
        bind(map, Action::HEAVY_ATTACK, {SDL_SCANCODE_K}, {SDL_GAMEPAD_BUTTON_NORTH});
        bind(map, Action::DODGE, {SDL_SCANCODE_L, SDL_SCANCODE_LSHIFT}, {SDL_GAMEPAD_BUTTON_EAST});
        bind(map, Action::STYLE_SWAP, {SDL_SCANCODE_Q}, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER});
        bind(map, Action::RAGE, {SDL_SCANCODE_R}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER});
        bind(map, Action::INTERACT, {SDL_SCANCODE_E}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK});
        bind(map, Action::PAUSE, {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_P}, {SDL_GAMEPAD_BUTTON_START});
        return map;
    }

    std::optional<SDL_GamepadButton> InputMap::buttonFromName(std::string_view name)
    {
        const std::string lower = toLower(trim(name));
        for (const ButtonName& entry : BUTTON_NAMES)
        {
            if (lower == entry.name) return entry.button;
        }
        return std::nullopt;
    }

    const char* InputMap::buttonName(SDL_GamepadButton button)
    {
        for (const ButtonName& entry : BUTTON_NAMES)
        {
            if (entry.button == button) return entry.name;
        }
        return nullptr;
    }

    bool InputMap::loadFromConfig(const Config& config)
    {
        bool all_good = true;

        for (std::size_t i = 0; i < ACTION_COUNT; ++i)
        {
            const auto action = static_cast<Action>(i);
            const std::string key = std::string("input.") + actionName(action);
            if (!config.has(key)) continue;

            const std::string value = config.getString(key, "");
            Binding parsed;
            bool any_bad = false;
            std::size_t token_count = 0;

            std::size_t start = 0;
            while (start <= value.size())
            {
                const std::size_t comma = value.find(',', start);
                const std::string token =
                    trim(std::string_view(value).substr(start, comma == std::string::npos ? comma : comma - start));
                start = (comma == std::string::npos) ? value.size() + 1 : comma + 1;
                if (token.empty()) continue;
                ++token_count;

                if (toLower(token).rfind("gamepad:", 0) == 0)
                {
                    const auto button = buttonFromName(token.substr(8));
                    if (button.has_value())
                    {
                        parsed.buttons.push_back(*button);
                    }
                    else
                    {
                        LOG_WARN("Config " << key << ": unknown gamepad button '" << token << "', ignored");
                        any_bad = true;
                    }
                }
                else
                {
                    const SDL_Scancode scancode = SDL_GetScancodeFromName(token.c_str());
                    if (scancode != SDL_SCANCODE_UNKNOWN)
                    {
                        parsed.keys.push_back(scancode);
                    }
                    else
                    {
                        LOG_WARN("Config " << key << ": unknown key '" << token << "', ignored");
                        any_bad = true;
                    }
                }
            }

            if (token_count == 0)
            {
                // "jump =" explicitly unbinds the action
                binding(action) = Binding{};
            }
            else if (parsed.keys.empty() && parsed.buttons.empty())
            {
                LOG_WARN("Config " << key << ": no valid binding, keeping the default");
            }
            else
            {
                binding(action) = std::move(parsed);
            }
            all_good = all_good && !any_bad;
        }

        if (config.has("input.deadzone"))
        {
            const float value = config.getFloat("input.deadzone", stick_deadzone);
            if (value < 0.0F || value > MAX_DEADZONE)
            {
                LOG_WARN("Config input.deadzone = " << value << " is outside 0.." << MAX_DEADZONE << ", keeping "
                                                    << stick_deadzone);
                all_good = false;
            }
            else
            {
                stick_deadzone = value;
            }
        }
        return all_good;
    }

    const Binding& InputMap::binding(Action action) const
    {
        return bindings.at(toIndex(action));
    }

    Binding& InputMap::binding(Action action)
    {
        return bindings.at(toIndex(action));
    }

    float InputMap::deadzone() const
    {
        return stick_deadzone;
    }

    void InputMap::setDeadzone(float value)
    {
        stick_deadzone = std::clamp(value, 0.0F, MAX_DEADZONE);
    }
} // namespace ns_2f2d
