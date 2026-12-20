#include <gtest/gtest.h>

#include <cmath>

#include "render/camera.hpp"

using ns_2f2d::Camera2D;
using ns_2f2d::Vec2;
using ns_2f2d::Vec4;

namespace
{
    Camera2D makeCamera()
    {
        Camera2D camera;
        camera.setViewport(800, 600);
        return camera;
    }

    Vec2 toClip(const Camera2D& camera, const Vec2& world)
    {
        const Vec4 clip = camera.viewProjection() * Vec4(world.x, world.y, 0.0F, 1.0F);
        return {clip.x / clip.w, clip.y / clip.w};
    }
} // namespace

TEST(CameraTest, CenterMapsToScreenCenterAndClipOrigin)
{
    Camera2D camera = makeCamera();
    camera.center = {120.0F, -40.0F};

    const Vec2 screen = camera.worldToScreen(camera.center);
    EXPECT_FLOAT_EQ(screen.x, 400.0F);
    EXPECT_FLOAT_EQ(screen.y, 300.0F);

    const Vec2 clip = toClip(camera, camera.center);
    EXPECT_NEAR(clip.x, 0.0F, 1e-6F);
    EXPECT_NEAR(clip.y, 0.0F, 1e-6F);
}

TEST(CameraTest, ViewportCornersMapToClipCorners)
{
    const Camera2D camera = makeCamera();

    // At zoom 1 the viewport shows 800 x 600 world units around the center
    const Vec2 top_right = toClip(camera, {400.0F, 300.0F});
    EXPECT_NEAR(top_right.x, 1.0F, 1e-6F);
    EXPECT_NEAR(top_right.y, 1.0F, 1e-6F); // clip Y is up

    const Vec2 bottom_left = toClip(camera, {-400.0F, -300.0F});
    EXPECT_NEAR(bottom_left.x, -1.0F, 1e-6F);
    EXPECT_NEAR(bottom_left.y, -1.0F, 1e-6F);
}

TEST(CameraTest, ZoomScalesWhatTheViewportShows)
{
    Camera2D camera = makeCamera();
    camera.zoom = 2.0F;

    // Twice the zoom: half the world fits, so 200 units right of center is the right edge
    EXPECT_NEAR(toClip(camera, {200.0F, 0.0F}).x, 1.0F, 1e-6F);
    EXPECT_FLOAT_EQ(camera.worldToScreen({100.0F, 0.0F}).x, 400.0F + 200.0F);
}

TEST(CameraTest, WorldUpIsScreenUp)
{
    const Camera2D camera = makeCamera();
    EXPECT_LT(camera.worldToScreen({0.0F, 50.0F}).y, camera.worldToScreen({0.0F, 0.0F}).y);
}

TEST(CameraTest, WorldToScreenAndBackRoundTrips)
{
    Camera2D camera = makeCamera();
    camera.center = {100.0F, 50.0F};
    camera.zoom = 1.5F;

    const Vec2 world{-37.25F, 912.5F};
    const Vec2 back = camera.screenToWorld(camera.worldToScreen(world));
    EXPECT_NEAR(back.x, world.x, 1e-3F);
    EXPECT_NEAR(back.y, world.y, 1e-3F);
}

TEST(CameraTest, GroundZRaisesScreenPositionAndHeightLiftsIt)
{
    Camera2D camera = makeCamera();
    camera.depth_scale = 0.5F;

    const Vec2 near_point = camera.groundToWorld(10.0F, 0.0F);
    const Vec2 far_point = camera.groundToWorld(10.0F, 100.0F);
    EXPECT_FLOAT_EQ(far_point.x, near_point.x);
    EXPECT_FLOAT_EQ(far_point.y - near_point.y, 50.0F); // 100 * depth_scale

    const Vec2 jumping = camera.groundToWorld(10.0F, 0.0F, 30.0F);
    EXPECT_FLOAT_EQ(jumping.x, 10.0F);
    EXPECT_FLOAT_EQ(jumping.y - near_point.y, 30.0F);
}

TEST(CameraTest, ResizingTheViewportKeepsTheCenter)
{
    Camera2D camera = makeCamera();
    camera.center = {33.0F, 77.0F};

    camera.setViewport(1920, 1080);
    const Vec2 screen = camera.worldToScreen(camera.center);
    EXPECT_FLOAT_EQ(screen.x, 960.0F);
    EXPECT_FLOAT_EQ(screen.y, 540.0F);
}

TEST(CameraTest, DegenerateZoomAndViewportStayFinite)
{
    Camera2D camera;
    camera.zoom = 0.0F;
    camera.setViewport(0, 0);

    const Vec2 screen = camera.worldToScreen({1.0F, 1.0F});
    EXPECT_TRUE(std::isfinite(screen.x));
    EXPECT_TRUE(std::isfinite(screen.y));
    const Vec2 clip = toClip(camera, {1.0F, 1.0F});
    EXPECT_TRUE(std::isfinite(clip.x));
    EXPECT_TRUE(std::isfinite(clip.y));
}
