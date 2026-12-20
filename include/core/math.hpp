#pragma once

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace ns_2f2d
{
    // GLM types under engine names, so the rest of the code never spells glm:: directly
    using Vec2 = glm::vec2;
    using Vec3 = glm::vec3;
    using Vec4 = glm::vec4;
    using Mat4 = glm::mat4;

    inline constexpr float kPi = 3.14159265358979323846F;

    // a at t = 0, b at t = 1; works for floats and Vec types
    template <typename T> T lerp(const T& a, const T& b, float t)
    {
        return a + (b - a) * t;
    }

    template <typename T> constexpr const T& clamp(const T& value, const T& lo, const T& hi)
    {
        return std::clamp(value, lo, hi);
    }

    // True if a and b differ by at most epsilon, relative to their size once it exceeds 1
    inline bool approxEqual(float a, float b, float epsilon = 1e-5F)
    {
        const float scale = std::max({1.0F, std::fabs(a), std::fabs(b)});
        return std::fabs(a - b) <= epsilon * scale;
    }
} // namespace ns_2f2d
