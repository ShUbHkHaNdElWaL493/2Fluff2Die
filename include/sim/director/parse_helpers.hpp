#pragma once

#include <string_view>

#include "core/math.hpp"
#include "data/record_reader.hpp"

namespace ns_2f2d
{
    // Reads {"x": ..., "z": ...} under `key` as a ground-plane Vec2 (x, z); reports and returns 0,0 if wrong
    inline Vec2 readGroundPoint(RecordReader& parent, std::string_view key, double min, double max)
    {
        auto reader = parent.object(key);
        if (!reader) return {0.0F, 0.0F};
        Vec2 result;
        result.x = static_cast<float>(reader->number("x", min, max));
        result.y = static_cast<float>(reader->number("z", min, max));
        reader->finish();
        return result;
    }
} // namespace ns_2f2d
