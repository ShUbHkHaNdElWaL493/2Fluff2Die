#include <gtest/gtest.h>

#include <memory>

#include <SDL3/SDL_events.h>

#include "core/config.hpp"
#include "debug_ui/debug_ui.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"

using ns_2f2d::Config;
using ns_2f2d::DebugUi;
using ns_2f2d::DebugUiSettings;
using ns_2f2d::FrameStats;
using ns_2f2d::Image;
using ns_2f2d::Platform;
using ns_2f2d::PlatformSettings;
using ns_2f2d::Renderer;
using ns_2f2d::RenderSettings;
using ns_2f2d::Rgba8;
using ns_2f2d::Vec4;

namespace
{
    constexpr int WIDTH = 640;
    constexpr int HEIGHT = 360;
    const Vec4 CLEAR{0.0F, 0.0F, 0.0F, 1.0F};
    const Rgba8 BLACK{0, 0, 0, 255};

    SDL_Event keyEvent(SDL_Scancode scancode, bool down)
    {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = scancode;
        event.key.down = down;
        event.key.repeat = false;
        return event;
    }

    // Real GPU work with no display: SDL's "offscreen" video driver for the window ImGui attaches to,
    // and an off-screen render target of the same size. Skips without a Vulkan GPU.
    class DebugUiTest : public ::testing::Test
    {
        protected:

            void SetUp() override
            {
                PlatformSettings settings;
                settings.video_driver = "offscreen";
                settings.width = WIDTH;
                settings.height = HEIGHT;
                platform = Platform::create(settings);
                if (!platform)
                {
                    GTEST_SKIP() << "No offscreen window available";
                }
                renderer = Renderer::createOffscreen(WIDTH, HEIGHT, RenderSettings{});
                if (!renderer)
                {
                    GTEST_SKIP() << "No Vulkan GPU available";
                }
                ui = DebugUi::create(platform->window(), *renderer, DebugUiSettings{});
                ASSERT_NE(ui, nullptr);
            }

            void TearDown() override
            {
                ui.reset(); // reverse order of creation
                renderer.reset();
                platform.reset();
            }

            // One full frame, the way main() does it
            Image renderFrame()
            {
                EXPECT_TRUE(renderer->beginFrame(CLEAR));
                ui->beginFrame();
                ui->drawFrameStatsPanel(stats, renderer->gpuInfo());
                ui->endFrame();
                renderer->drawOverlay(*ui);
                renderer->endFrame();
                return renderer->readPixels();
            }

            // ImGui hides an auto-sized window on the frame it first appears (it has not measured it yet),
            // so the panel shows from the second frame on
            Image renderSecondFrame()
            {
                renderFrame();
                return renderFrame();
            }

            // Pixels in the top-left corner (where the panel goes) that are not the clear color
            static int litPixelsTopLeft(const Image& image)
            {
                int count = 0;
                for (int y = 0; y < HEIGHT / 2; ++y)
                {
                    for (int x = 0; x < WIDTH / 2; ++x)
                    {
                        count += image.pixel(x, y) == BLACK ? 0 : 1;
                    }
                }
                return count;
            }

            std::unique_ptr<Platform> platform;
            std::unique_ptr<Renderer> renderer;
            std::unique_ptr<DebugUi> ui;
            FrameStats stats;
    };
} // namespace

TEST(DebugUiSettingsTest, FromConfigUsesValueAndFallsBack)
{
    Config config;
    config.loadString("[debug_ui]\nvisible = false\n");
    EXPECT_FALSE(DebugUiSettings::fromConfig(config).visible);
    EXPECT_TRUE(DebugUiSettings::fromConfig(Config{}).visible);
}

TEST_F(DebugUiTest, StartsVisibleAndFollowsTheSettings)
{
    EXPECT_TRUE(ui->visible());

    ui.reset();
    DebugUiSettings hidden;
    hidden.visible = false;
    ui = DebugUi::create(platform->window(), *renderer, hidden);
    ASSERT_NE(ui, nullptr);
    EXPECT_FALSE(ui->visible());
}

TEST_F(DebugUiTest, F1TogglesVisibility)
{
    ui->processEvent(keyEvent(SDL_SCANCODE_F1, true));
    EXPECT_FALSE(ui->visible());
    ui->processEvent(keyEvent(SDL_SCANCODE_F1, false)); // key-up does nothing
    EXPECT_FALSE(ui->visible());
    ui->processEvent(keyEvent(SDL_SCANCODE_F1, true));
    EXPECT_TRUE(ui->visible());
}

TEST_F(DebugUiTest, OtherKeysDoNotToggleAndDoNotClaimTheKeyboard)
{
    // No text box has focus, so the game keeps its keys
    EXPECT_FALSE(ui->processEvent(keyEvent(SDL_SCANCODE_SPACE, true)));
    EXPECT_TRUE(ui->visible());
}

TEST_F(DebugUiTest, HiddenOverlayNeverClaimsTheKeyboard)
{
    ui->setVisible(false);
    EXPECT_FALSE(ui->processEvent(keyEvent(SDL_SCANCODE_A, true)));
}

TEST_F(DebugUiTest, ThePanelReachesTheFrame)
{
    for (int i = 0; i < 30; ++i)
    {
        stats.push(0.016);
    }
    const Image image = renderSecondFrame();

    ASSERT_EQ(image.width, WIDTH);
    EXPECT_GT(litPixelsTopLeft(image), 2000) << "the Performance panel should cover a good part of the corner";
    // The far corner of the frame is untouched
    EXPECT_EQ(image.pixel(WIDTH - 1, HEIGHT - 1), BLACK);
}

TEST_F(DebugUiTest, AHiddenOverlayLeavesTheFrameUntouched)
{
    ui->setVisible(false);
    const Image image = renderFrame();

    EXPECT_EQ(litPixelsTopLeft(image), 0);
}

TEST_F(DebugUiTest, TogglingBackOnDrawsAgain)
{
    ui->setVisible(false);
    renderFrame();
    ui->setVisible(true);

    EXPECT_GT(litPixelsTopLeft(renderSecondFrame()), 2000);
}

TEST_F(DebugUiTest, OnlyOneInstanceCanExist)
{
    EXPECT_EQ(DebugUi::create(platform->window(), *renderer, DebugUiSettings{}), nullptr);
    EXPECT_TRUE(ui->visible()); // the first one is unharmed
}

TEST_F(DebugUiTest, CanBeRecreatedAfterBeingDestroyed)
{
    ui.reset();
    ui = DebugUi::create(platform->window(), *renderer, DebugUiSettings{});
    ASSERT_NE(ui, nullptr);

    EXPECT_GT(litPixelsTopLeft(renderSecondFrame()), 2000);
}
