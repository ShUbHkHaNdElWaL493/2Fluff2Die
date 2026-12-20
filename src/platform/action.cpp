#include "platform/action.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace ns_2f2d
{
    namespace
    {
        constexpr std::array<const char*, ACTION_COUNT> ACTION_NAMES = {
            "move_left",    "move_right", "move_up",    "move_down", "jump",     "light_attack",
            "heavy_attack", "dodge",      "style_swap", "rage",      "interact", "pause"};
    } // namespace

    const char* actionName(Action action)
    {
        const std::size_t index = toIndex(action);
        return index < ACTION_COUNT ? ACTION_NAMES[index] : "unknown";
    }

    std::optional<Action> actionFromName(std::string_view name)
    {
        std::string lower(name);
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (std::size_t i = 0; i < ACTION_COUNT; ++i)
        {
            if (lower == ACTION_NAMES[i]) return static_cast<Action>(i);
        }
        return std::nullopt;
    }
} // namespace ns_2f2d
