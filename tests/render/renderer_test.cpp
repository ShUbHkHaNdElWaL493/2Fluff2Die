#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>

#include "platform/gpu_env.hpp"
#include "platform/platform.hpp"
#include "render/camera.hpp"
#include "render/image.hpp"
#include "render/renderer.hpp"
#include "render/sprite_batch.hpp"

using ns_2f2d::Camera2D;
using ns_2f2d::Image;
using ns_2f2d::INVALID_TEXTURE;
using ns_2f2d::makeCheckerImage;
using ns_2f2d::Platform;
using ns_2f2d::PlatformSettings;
using ns_2f2d::Renderer;
using ns_2f2d::RenderSettings;
using ns_2f2d::Rgba8;
using ns_2f2d::SpriteBatch;
using ns_2f2d::SpriteDraw;
using ns_2f2d::TextureId;
using ns_2f2d::Vec4;

namespace
{
    constexpr int WIDTH = 64;
    constexpr int HEIGHT = 48;
    const Vec4 CLEAR{0.0F, 0.0F, 0.0F, 1.0F};
    const Rgba8 BLACK{0, 0, 0, 255};
    const Rgba8 WHITE{255, 255, 255, 255};
    const Rgba8 RED{255, 0, 0, 255};
    const Rgba8 GREEN{0, 255, 0, 255};
    const Rgba8 BLUE{0, 0, 255, 255};

    // Real GPU work on a machine with no display: SDL's "offscreen" video driver plus an
    // off-screen render target. Needs a Vulkan device (lavapipe is enough); skips without one.
    class RendererTest : public ::testing::Test
    {
        protected:

            void SetUp() override
            {
                SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
                video_started = SDL_InitSubSystem(SDL_INIT_VIDEO);
                if (!video_started)
                {
                    GTEST_SKIP() << "SDL video unavailable: " << SDL_GetError();
                }
                renderer = Renderer::createOffscreen(WIDTH, HEIGHT, RenderSettings{});
                if (!renderer)
                {
                    GTEST_SKIP() << "No Vulkan GPU available";
                }
                camera.setViewport(WIDTH, HEIGHT);
            }

            void TearDown() override
            {
                renderer.reset();
                if (video_started)
                {
                    SDL_QuitSubSystem(SDL_INIT_VIDEO);
                }
                SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
            }

            // A solid-white texture: tinting it gives any flat color
            TextureId whiteTexture()
            {
                return renderer->createTexture(makeCheckerImage(4, 4, 4, WHITE, WHITE));
            }

            // A square whose bottom-left corner is at world (x, y); with the default camera the
            // world origin is the center of the 64 x 48 target
            static SpriteDraw square(TextureId texture, float x, float y, float size, const Vec4& tint)
            {
                SpriteDraw sprite;
                sprite.texture = texture;
                sprite.position = {x, y};
                sprite.size = {size, size};
                sprite.origin = {0.0F, 0.0F};
                sprite.tint = tint;
                return sprite;
            }

            Image render(SpriteBatch& batch)
            {
                EXPECT_TRUE(renderer->beginFrame(CLEAR));
                renderer->drawSprites(camera, batch);
                renderer->endFrame();
                return renderer->readPixels();
            }

            static int countPixels(const Image& image, const Rgba8& color)
            {
                int count = 0;
                for (int y = 0; y < image.height; ++y)
                {
                    for (int x = 0; x < image.width; ++x)
                    {
                        count += image.pixel(x, y) == color ? 1 : 0;
                    }
                }
                return count;
            }

            bool video_started = false;
            std::unique_ptr<Renderer> renderer;
            Camera2D camera;
    };
} // namespace

TEST_F(RendererTest, ReportsTheVulkanBackendAndAnAdapterName)
{
    EXPECT_EQ(renderer->gpuInfo().backend, "vulkan");
    EXPECT_FALSE(renderer->gpuInfo().device.empty());
    EXPECT_TRUE(renderer->isOffscreen());
    EXPECT_EQ(renderer->targetSize().width, WIDTH);
    EXPECT_EQ(renderer->targetSize().height, HEIGHT);
}

TEST_F(RendererTest, AFrameWithNoSpritesIsClearedToTheClearColor)
{
    ASSERT_TRUE(renderer->beginFrame({1.0F, 0.0F, 0.0F, 1.0F}));
    renderer->endFrame();

    const Image image = renderer->readPixels();
    ASSERT_EQ(image.width, WIDTH);
    ASSERT_EQ(image.height, HEIGHT);
    EXPECT_EQ(countPixels(image, RED), WIDTH * HEIGHT);
}

TEST_F(RendererTest, ASpriteColorsExactlyItsOwnPixels)
{
    const TextureId white = whiteTexture();
    ASSERT_NE(white, INVALID_TEXTURE);

    // World (0..16, 0..16): right of and above the center of the target, so screen x 32..48, y 8..24
    SpriteBatch batch;
    batch.add(square(white, 0.0F, 0.0F, 16.0F, {1.0F, 1.0F, 1.0F, 1.0F}));
    const Image image = render(batch);

    EXPECT_EQ(countPixels(image, WHITE), 16 * 16);
    EXPECT_EQ(countPixels(image, BLACK), (WIDTH * HEIGHT) - (16 * 16));
    EXPECT_EQ(image.pixel(32, 8), WHITE);
    EXPECT_EQ(image.pixel(47, 23), WHITE);
    EXPECT_EQ(image.pixel(31, 8), BLACK);
    EXPECT_EQ(image.pixel(48, 8), BLACK);
    EXPECT_EQ(image.pixel(32, 7), BLACK);
    EXPECT_EQ(image.pixel(32, 24), BLACK);
}

TEST_F(RendererTest, TintMultipliesTheTexture)
{
    const TextureId white = whiteTexture();
    SpriteBatch batch;
    batch.add(square(white, 0.0F, 0.0F, 16.0F, {0.0F, 1.0F, 0.0F, 1.0F}));
    const Image image = render(batch);

    EXPECT_EQ(image.pixel(40, 16), GREEN);
}

TEST_F(RendererTest, NearerSpritesDrawOverFartherOnesWhateverTheSubmissionOrder)
{
    const TextureId white = whiteTexture();
    SpriteBatch batch;
    SpriteDraw near_sprite = square(white, 0.0F, 0.0F, 16.0F, {1.0F, 0.0F, 0.0F, 1.0F});
    near_sprite.depth = 0.0F;
    SpriteDraw far_sprite = square(white, 8.0F, 0.0F, 16.0F, {0.0F, 0.0F, 1.0F, 1.0F});
    far_sprite.depth = 50.0F;
    batch.add(near_sprite); // submitted first, still drawn last
    batch.add(far_sprite);
    const Image image = render(batch);

    EXPECT_EQ(image.pixel(36, 16), RED);  // only the near sprite
    EXPECT_EQ(image.pixel(44, 16), RED);  // overlap: near wins
    EXPECT_EQ(image.pixel(52, 16), BLUE); // only the far sprite
}

TEST_F(RendererTest, TextureOrientationAndFlipXReachTheScreenCorrectly)
{
    // 2 x 2 texture: top-left red, top-right green, bottom-left blue, bottom-right white
    Image image;
    image.width = 2;
    image.height = 2;
    image.pixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    const TextureId texture = renderer->createTexture(image);
    ASSERT_NE(texture, INVALID_TEXTURE);

    SpriteBatch batch;
    batch.add(square(texture, 0.0F, 0.0F, 16.0F, {1.0F, 1.0F, 1.0F, 1.0F}));
    const Image normal = render(batch);
    // Sprite covers screen x 32..48, y 8..24; sample well inside each quadrant
    EXPECT_EQ(normal.pixel(35, 11), RED);
    EXPECT_EQ(normal.pixel(44, 11), GREEN);
    EXPECT_EQ(normal.pixel(35, 21), BLUE);
    EXPECT_EQ(normal.pixel(44, 21), WHITE);

    batch.clear();
    SpriteDraw flipped = square(texture, 0.0F, 0.0F, 16.0F, {1.0F, 1.0F, 1.0F, 1.0F});
    flipped.flip_x = true;
    batch.add(flipped);
    const Image mirrored = render(batch);
    EXPECT_EQ(mirrored.pixel(35, 11), GREEN);
    EXPECT_EQ(mirrored.pixel(44, 11), RED);
    EXPECT_EQ(mirrored.pixel(35, 21), WHITE);
    EXPECT_EQ(mirrored.pixel(44, 21), BLUE);
}

TEST_F(RendererTest, SpritesWithAnUnknownTextureAreSkipped)
{
    SpriteBatch batch;
    batch.add(square(9999, 0.0F, 0.0F, 16.0F, {1.0F, 1.0F, 1.0F, 1.0F}));
    batch.add(square(INVALID_TEXTURE, 0.0F, 0.0F, 16.0F, {1.0F, 1.0F, 1.0F, 1.0F}));
    const Image image = render(batch);

    EXPECT_EQ(countPixels(image, BLACK), WIDTH * HEIGHT);
}

TEST_F(RendererTest, TwoDrawCallsInOneFrameBothAppear)
{
    const TextureId white = whiteTexture();
    SpriteBatch first;
    first.add(square(white, -16.0F, 0.0F, 8.0F, {1.0F, 0.0F, 0.0F, 1.0F}));
    SpriteBatch second;
    second.add(square(white, 8.0F, 0.0F, 8.0F, {0.0F, 0.0F, 1.0F, 1.0F}));

    ASSERT_TRUE(renderer->beginFrame(CLEAR));
    renderer->drawSprites(camera, first);
    renderer->drawSprites(camera, second); // a second pass must not erase the first
    renderer->endFrame();
    const Image image = renderer->readPixels();

    EXPECT_EQ(countPixels(image, RED), 8 * 8);
    EXPECT_EQ(countPixels(image, BLUE), 8 * 8);
}

TEST_F(RendererTest, BeginFrameTwiceWithoutEndFrameFails)
{
    ASSERT_TRUE(renderer->beginFrame(CLEAR));
    EXPECT_FALSE(renderer->beginFrame(CLEAR));
    renderer->endFrame();
}

TEST_F(RendererTest, EmptyImagesAreRejected)
{
    EXPECT_EQ(renderer->createTexture(Image{}), INVALID_TEXTURE);
}

TEST_F(RendererTest, ReadPixelsDuringAFrameGivesNothing)
{
    ASSERT_TRUE(renderer->beginFrame(CLEAR));
    EXPECT_TRUE(renderer->readPixels().empty());
    renderer->endFrame();
}

TEST_F(RendererTest, ARendererCanBeCreatedAfterAnotherIsDestroyed)
{
    renderer.reset();
    renderer = Renderer::createOffscreen(WIDTH, HEIGHT, RenderSettings{});
    ASSERT_NE(renderer, nullptr);
    ASSERT_TRUE(renderer->beginFrame({0.0F, 1.0F, 0.0F, 1.0F}));
    renderer->endFrame();
    EXPECT_EQ(countPixels(renderer->readPixels(), GREEN), WIDTH * HEIGHT);
}

TEST(RendererCreationTest, InvalidArgumentsGiveNullptr)
{
    EXPECT_EQ(Renderer::create(nullptr, RenderSettings{}), nullptr);
    EXPECT_EQ(Renderer::createOffscreen(0, 10, RenderSettings{}), nullptr);
    EXPECT_EQ(Renderer::createOffscreen(10, -5, RenderSettings{}), nullptr);
}

namespace
{
    // Sets an environment variable for one scope and puts the old value back
    class ScopedEnv
    {
        public:

            ScopedEnv(const char* env_name, const char* value) : name(env_name)
            {
                const char* old = std::getenv(env_name);
                if (old != nullptr)
                {
                    previous = old;
                }
                set(value);
            }

            ~ScopedEnv()
            {
                set(previous.has_value() ? previous->c_str() : nullptr);
            }

            ScopedEnv(const ScopedEnv&) = delete;
            ScopedEnv& operator=(const ScopedEnv&) = delete;

        private:

            void set(const char* value) const
            {
#ifdef _WIN32
                _putenv_s(name.c_str(), value != nullptr ? value : "");
#else
                if (value != nullptr)
                {
                    setenv(name.c_str(), value, 1);
                }
                else
                {
                    unsetenv(name.c_str());
                }
#endif
            }

            std::string name;
            std::optional<std::string> previous;
    };

    // One frame to a window's swapchain: begin, an empty batch, end
    void drawOneWindowFrame(Renderer& renderer)
    {
        ASSERT_TRUE(renderer.beginFrame(CLEAR));
        EXPECT_GT(renderer.targetSize().width, 0);
        EXPECT_GT(renderer.targetSize().height, 0);
        SpriteBatch batch;
        Camera2D camera;
        camera.setViewport(renderer.targetSize().width, renderer.targetSize().height);
        renderer.drawSprites(camera, batch);
        renderer.endFrame();
        EXPECT_TRUE(renderer.readPixels().empty()); // read-back is for off-screen renderers only
    }
} // namespace

// The window swapchain path, once on the CPU and once on the real GPU. They are separate because NVIDIA's
// driver crashes when asked to present to SDL's fake "offscreen" window, which is all a headless machine has.

TEST(RendererWindowTest, DrawsAFrameToAWindowOnTheCpuDriver)
{
    // Lavapipe (software Vulkan) copes with the headless "offscreen" window on every machine that has it
    const ScopedEnv only_lavapipe("VK_LOADER_DRIVERS_SELECT", "*lvp*");

    PlatformSettings settings;
    settings.video_driver = "offscreen";
    settings.width = WIDTH;
    settings.height = HEIGHT;
    const std::unique_ptr<Platform> platform = Platform::create(settings);
    if (!platform)
    {
        GTEST_SKIP() << "No offscreen window available";
    }
    const std::unique_ptr<Renderer> renderer = Renderer::create(platform->window(), RenderSettings{});
    if (!renderer)
    {
        GTEST_SKIP() << "Lavapipe (the CPU Vulkan driver) is not installed";
    }

    EXPECT_FALSE(renderer->isOffscreen());
    EXPECT_TRUE(renderer->gpuInfo().software) << "expected lavapipe, got " << renderer->gpuInfo().device;
    drawOneWindowFrame(*renderer);
}

TEST(RendererWindowTest, DrawsAFrameToAWindowOnTheRealGpu)
{
    // Needs a real display and a real GPU, so it runs on developer machines and skips in headless CI
    ns_2f2d::applyNvidiaOffload(true);    // hybrid laptops need this before Vulkan starts
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER); // an earlier Platform may have forced a headless driver

    PlatformSettings settings;
    settings.width = WIDTH;
    settings.height = HEIGHT;
    const std::unique_ptr<Platform> platform = Platform::create(settings);
    if (!platform)
    {
        GTEST_SKIP() << "No display available";
    }
    const std::unique_ptr<Renderer> renderer = Renderer::create(platform->window(), RenderSettings{});
    if (!renderer)
    {
        GTEST_SKIP() << "No Vulkan GPU that can present to this display";
    }
    if (renderer->gpuInfo().software)
    {
        GTEST_SKIP() << "Only a software GPU is available; the CPU test covers that path";
    }

    EXPECT_FALSE(renderer->isOffscreen());
    drawOneWindowFrame(*renderer);
}

namespace
{
    // Stands in for the debug UI: records what the renderer asks of an overlay
    class RecordingOverlay final : public ns_2f2d::RenderOverlay
    {
        public:

            void prepare(SDL_GPUCommandBuffer* commands) override
            {
                calls.emplace_back(commands != nullptr ? "prepare" : "prepare(null)");
            }

            void render(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass) override
            {
                calls.emplace_back(commands != nullptr && pass != nullptr ? "render" : "render(null)");
            }

            std::vector<std::string> calls;
    };
} // namespace

TEST_F(RendererTest, OverlayIsPreparedThenRenderedInsideTheFrame)
{
    RecordingOverlay overlay;
    ASSERT_TRUE(renderer->beginFrame(CLEAR));
    renderer->drawOverlay(overlay);
    renderer->endFrame();

    ASSERT_EQ(overlay.calls.size(), 2U);
    EXPECT_EQ(overlay.calls[0], "prepare");
    EXPECT_EQ(overlay.calls[1], "render");
}

TEST_F(RendererTest, OverlayOnAnEmptyFrameStillClearsIt)
{
    RecordingOverlay overlay;
    ASSERT_TRUE(renderer->beginFrame({1.0F, 0.0F, 0.0F, 1.0F}));
    renderer->drawOverlay(overlay);
    renderer->endFrame();

    EXPECT_EQ(countPixels(renderer->readPixels(), RED), WIDTH * HEIGHT);
}

TEST_F(RendererTest, OverlayKeepsWhatWasDrawnBeforeIt)
{
    const TextureId white = whiteTexture();
    SpriteBatch batch;
    batch.add(square(white, 0.0F, 0.0F, 16.0F, {1.0F, 1.0F, 1.0F, 1.0F}));
    RecordingOverlay overlay;

    ASSERT_TRUE(renderer->beginFrame(CLEAR));
    renderer->drawSprites(camera, batch);
    renderer->drawOverlay(overlay);
    renderer->endFrame();

    EXPECT_EQ(countPixels(renderer->readPixels(), WHITE), 16 * 16);
}

TEST_F(RendererTest, OverlayOutsideAFrameIsIgnored)
{
    RecordingOverlay overlay;
    renderer->drawOverlay(overlay);

    EXPECT_TRUE(overlay.calls.empty());
}

TEST_F(RendererTest, ExposesTheDeviceAndTargetFormatForOtherLibraries)
{
    EXPECT_NE(renderer->gpuDevice(), nullptr);
    EXPECT_NE(renderer->targetFormat(), 0U);
}
