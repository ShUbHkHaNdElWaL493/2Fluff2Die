#pragma once

#include "core/math.hpp"

namespace ns_2f2d
{
    /**
     * Orthographic 2.5D camera (ARCHITECTURE.md 2.2).
     *
     * World space is Y-up and one world unit is one pixel at zoom 1. The game works in ground
     * space (x, z) plus a height; groundToWorld() flattens that into the world plane:
     *
     *     world = (x, z * depth_scale + height)
     *
     * so a larger Z (further from the viewer) sits higher on screen, and a jump lifts a sprite
     * without moving its ground position. Screen space is in pixels with the origin at the
     * top-left and Y down, like the window.
     *
     * Pure math: no SDL, no GPU, fully unit-testable.
     */
    struct Camera2D
    {
            Vec2 center{0.0F, 0.0F};        // world point shown in the middle of the viewport
            float zoom = 1.0F;              // pixels per world unit; values <= 0 are treated as a tiny positive number
            Vec2 viewport{1280.0F, 720.0F}; // render target size in pixels
            float depth_scale = 0.5F;       // screen pixels per unit of ground Z

            void setViewport(int width, int height);

            // Ground (x, z) plus altitude to the world plane
            Vec2 groundToWorld(float x, float z, float height = 0.0F) const;

            // World to clip space (X and Y in -1..1 on screen, Y up, depth 0..1)
            Mat4 viewProjection() const;

            // World to window pixels (origin top-left) and back
            Vec2 worldToScreen(const Vec2& world) const;
            Vec2 screenToWorld(const Vec2& screen) const;
    };
} // namespace ns_2f2d
