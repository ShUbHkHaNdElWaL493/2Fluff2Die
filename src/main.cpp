// M0 demo: a window, a real GPU named in the log, and a sprite you can move.
// This becomes the thin entry point of the `game` module once the sim exists.
#include <SDL3/SDL_timer.h>

#include "core/clock.hpp"
#include "core/config.hpp"
#include "core/math.hpp"
#include "debug_ui/debug_ui.hpp"
#include "logger/logger.hpp"
#include "platform/gpu_env.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"

namespace
{
    using namespace ns_2f2d;

    constexpr int EXIT_NO_WINDOW = 1;
    constexpr int EXIT_NO_GPU = 2;
    constexpr float MOVE_SPEED = 260.0F;     // ground units per second
    constexpr float LANE_SPEED_RATIO = 0.6F; // moving in Z is slower than in X (ARCHITECTURE.md 2.2)
    constexpr double STATS_INTERVAL = 5.0;   // seconds between frame time log lines
    const Vec4 BACKGROUND{0.09F, 0.10F, 0.14F, 1.0F};

    struct Actor
    {
            Vec2 position; // ground (x, z)
            Vec2 previous;
    };

    void step(Actor& actor, const ActionFrame& input, float dt)
    {
        actor.previous = actor.position;
        actor.position.x += input.move.x * MOVE_SPEED * dt;
        actor.position.y += input.move.y * MOVE_SPEED * LANE_SPEED_RATIO * dt;
        actor.position.y = clamp(actor.position.y, -200.0F, 200.0F);
    }

    void addSprites(SpriteBatch& batch, const Camera2D& camera, TextureId pillar, TextureId bucky,
                    const Actor& bucky_actor, float alpha)
    {
        // Static scenery at different depths, so the depth sort is visible
        for (int i = -2; i <= 2; ++i)
        {
            const float z = static_cast<float>(i) * 90.0F;
            SpriteDraw sprite;
            sprite.texture = pillar;
            sprite.position = camera.groundToWorld(static_cast<float>(i) * 170.0F, z);
            sprite.size = {64.0F, 128.0F};
            sprite.depth = z;
            batch.add(sprite);
        }

        SpriteDraw sprite;
        sprite.texture = bucky;
        const Vec2 ground = lerp(bucky_actor.previous, bucky_actor.position, alpha);
        sprite.position = camera.groundToWorld(ground.x, ground.y);
        sprite.size = {48.0F, 72.0F};
        sprite.depth = ground.y;
        batch.add(sprite);
    }
} // namespace

int main(int argc, char** argv)
{
    using namespace ns_2f2d;

    Logger::get().init(LogLevel::DEBUG, true);
    Logger::installCrashHandlers();

    Config config;
    config.loadFile("config.ini"); // optional
    config.applyArgs(argc, argv);

    // Must run before SDL and Vulkan start: see platform/gpu_env.hpp
    applyNvidiaOffload(config.getBool("render.nvidia_offload", true));

    auto platform = Platform::create(PlatformSettings::fromConfig(config));
    if (!platform)
    {
        Logger::get().shutdown();
        return EXIT_NO_WINDOW;
    }
    auto renderer = Renderer::create(platform->window(), RenderSettings::fromConfig(config));
    if (!renderer)
    {
        platform.reset();
        Logger::get().shutdown();
        return EXIT_NO_GPU;
    }

    // The overlay is a dev tool: if it cannot start, the game still runs without it
    auto debug_ui = DebugUi::create(platform->window(), *renderer, DebugUiSettings::fromConfig(config));
    if (debug_ui)
    {
        platform->setEventObserver([&debug_ui](const SDL_Event& event) { return debug_ui->processEvent(event); });
    }
    else
    {
        LOG_WARN("Running without the debug overlay");
    }
    FrameStats frame_stats;

    const TextureId bucky_texture =
        renderer->createTexture(makeCheckerImage(48, 72, 12, {255, 205, 40, 255}, {60, 170, 90, 255}));
    const TextureId pillar_texture =
        renderer->createTexture(makeCheckerImage(32, 64, 8, {150, 150, 170, 255}, {110, 110, 130, 255}));

    const int max_frames = config.getInt("frames", 0); // 0 = run until the window is closed
    Camera2D camera;
    SpriteBatch batch;
    FixedStepClock clock;
    Stopwatch frame_timer;
    Actor bucky;
    bucky.position = {0.0F, 0.0F};
    bucky.previous = bucky.position;

    double stats_time = 0.0;
    int stats_frames = 0;
    int frame = 0;
    bool running = true;
    while (running)
    {
        const double frame_seconds = frame_timer.restart();
        frame_stats.push(frame_seconds);

        if (platform->pumpEvents().quit)
        {
            break;
        }
        const ActionFrame input = platform->sampleInput();
        if (input.wasPressed(Action::PAUSE))
        {
            break;
        }

        const int steps = clock.beginFrame(frame_seconds);
        for (int i = 0; i < steps; ++i)
        {
            step(bucky, input, static_cast<float>(clock.step()));
        }

        if (renderer->beginFrame(BACKGROUND))
        {
            camera.setViewport(renderer->targetSize().width, renderer->targetSize().height);
            batch.clear();
            addSprites(batch, camera, pillar_texture, bucky_texture, bucky, static_cast<float>(clock.alpha()));
            renderer->drawSprites(camera, batch);
            if (debug_ui)
            {
                debug_ui->beginFrame();
                debug_ui->drawFrameStatsPanel(frame_stats, renderer->gpuInfo());
                debug_ui->endFrame();
                renderer->drawOverlay(*debug_ui);
            }
            renderer->endFrame();
        }
        else
        {
            SDL_Delay(16); // minimized: do not spin
        }

        stats_time += frame_seconds;
        ++stats_frames;
        if (stats_time >= STATS_INTERVAL)
        {
            LOG_INFO("Frame time: " << (stats_time / stats_frames) * 1000.0 << " ms avg over " << stats_frames
                                    << " frames (" << stats_frames / stats_time << " fps)");
            stats_time = 0.0;
            stats_frames = 0;
        }

        ++frame;
        running = max_frames <= 0 || frame < max_frames;
    }

    LOG_INFO("Exiting after " << frame << " frames");
    platform->setEventObserver({}); // the observer points at debug_ui
    debug_ui.reset();               // the overlay's GPU resources go before the renderer's
    renderer.reset();               // and the renderer's before the window
    platform.reset();
    Logger::get().shutdown();
    return 0;
}
