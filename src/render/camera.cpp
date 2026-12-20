#include "render/camera.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace ns_2f2d
{
    namespace
    {
        constexpr float MIN_ZOOM = 1e-4F;
        constexpr float MIN_VIEWPORT = 1.0F;

        float safeZoom(float zoom)
        {
            return std::max(zoom, MIN_ZOOM);
        }

        Vec2 safeViewport(const Vec2& viewport)
        {
            return {std::max(viewport.x, MIN_VIEWPORT), std::max(viewport.y, MIN_VIEWPORT)};
        }
    } // namespace

    void Camera2D::setViewport(int width, int height)
    {
        viewport = {static_cast<float>(width), static_cast<float>(height)};
    }

    Vec2 Camera2D::groundToWorld(float x, float z, float height) const
    {
        return {x, (z * depth_scale) + height};
    }

    Mat4 Camera2D::viewProjection() const
    {
        const Vec2 half = safeViewport(viewport) * 0.5F / safeZoom(zoom);
        // SDL_GPU clip space is Y-up with depth 0..1 on every backend
        return glm::orthoRH_ZO(center.x - half.x, center.x + half.x, center.y - half.y, center.y + half.y, -1.0F, 1.0F);
    }

    Vec2 Camera2D::worldToScreen(const Vec2& world) const
    {
        const Vec2 size = safeViewport(viewport);
        const float scale = safeZoom(zoom);
        return {(size.x * 0.5F) + ((world.x - center.x) * scale), (size.y * 0.5F) - ((world.y - center.y) * scale)};
    }

    Vec2 Camera2D::screenToWorld(const Vec2& screen) const
    {
        const Vec2 size = safeViewport(viewport);
        const float scale = safeZoom(zoom);
        return {center.x + ((screen.x - (size.x * 0.5F)) / scale), center.y - ((screen.y - (size.y * 0.5F)) / scale)};
    }
} // namespace ns_2f2d
