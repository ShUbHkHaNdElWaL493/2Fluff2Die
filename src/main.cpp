// Demo: a window, a real GPU named in the log, and Bucky moving and jumping in a walled arena
// with solid pillars, driven by the sim (World + physics) and drawn from its interpolated snapshot.
// This becomes the thin entry point of the `game` module.
#include <SDL3/SDL_timer.h>

#include <cmath>
#include <memory>

#include "core/clock.hpp"
#include "core/config.hpp"
#include "core/math.hpp"
#include "debug_ui/debug_ui.hpp"
#include "logger/logger.hpp"
#include "platform/gpu_env.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"
#include "sim/physics/physics.hpp"
#include "sim/world/render_snapshot.hpp"
#include "sim/world/world.hpp"

namespace
{
    using namespace ns_2f2d;

    constexpr int EXIT_NO_WINDOW = 1;
    constexpr int EXIT_NO_GPU = 2;
    constexpr double STATS_INTERVAL = 5.0; // seconds between frame time log lines
    const Vec4 BACKGROUND{0.09F, 0.10F, 0.14F, 1.0F};

    // What the sim calls its sprites; the game layer decides what they look like
    constexpr SpriteKey SPRITE_BUCKY = 1;
    constexpr SpriteKey SPRITE_PILLAR = 2;

    struct Textures
    {
            TextureId bucky = INVALID_TEXTURE;
            TextureId pillar = INVALID_TEXTURE;
            TextureId shadow = INVALID_TEXTURE;
    };

    // A soft-edged dark ellipse, until art exists
    Image makeShadowImage(int width, int height)
    {
        Image image;
        image.width = width;
        image.height = height;
        image.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U, 0);
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const float nx = (static_cast<float>(x) + 0.5F) / static_cast<float>(width) * 2.0F - 1.0F;
                const float ny = (static_cast<float>(y) + 0.5F) / static_cast<float>(height) * 2.0F - 1.0F;
                const float edge = 1.0F - std::sqrt(nx * nx + ny * ny);
                const float alpha = clamp(edge * 3.0F, 0.0F, 1.0F) * 0.45F;
                const std::size_t i =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
                image.pixels[i + 3] = static_cast<std::uint8_t>(alpha * 255.0F);
            }
        }
        return image;
    }

    // The arena: a walled strip with solid pillars (immovable actors) and Bucky
    void buildArena(World& world)
    {
        world.bounds = {{-560.0F, -200.0F}, {560.0F, 200.0F}};

        // Scenery at different depths, so the depth sort is visible
        for (int i = -2; i <= 2; ++i)
        {
            Actor pillar;
            pillar.sprite = SPRITE_PILLAR;
            pillar.ground = {static_cast<float>(i) * 170.0F, static_cast<float>(i) * 90.0F};
            pillar.radius = 22.0F;
            pillar.mass = 0.0F;
            world.spawn(pillar);
        }

        Actor bucky;
        bucky.team = Team::PLAYER;
        bucky.sprite = SPRITE_BUCKY;
        bucky.ground = {-400.0F, 0.0F};
        bucky.radius = 18.0F;
        world.player = world.spawn(bucky);
    }

    // The game layer's job: sprite keys to textures and sizes, ground and height to the world plane
    void addSprites(SpriteBatch& batch, const Camera2D& camera, const Textures& textures,
                    const RenderSnapshot& snapshot)
    {
        for (std::uint32_t i = 0; i < snapshot.count; ++i)
        {
            const SnapshotActor& actor = snapshot.actors[i];
            const bool is_bucky = actor.sprite == SPRITE_BUCKY;

            if (is_bucky)
            {
                // The shadow stays on the ground and shrinks as Bucky rises; just behind him in the sort
                SpriteDraw shadow;
                shadow.texture = textures.shadow;
                shadow.position = camera.groundToWorld(actor.ground.x, actor.ground.y);
                const float scale = 1.0F - clamp(actor.height / 200.0F, 0.0F, 0.5F);
                shadow.size = {56.0F * scale, 18.0F * scale};
                shadow.origin = {0.5F, 0.5F};
                shadow.depth = actor.ground.y + 0.5F;
                batch.add(shadow);
            }

            SpriteDraw sprite;
            sprite.texture = is_bucky ? textures.bucky : textures.pillar;
            sprite.position = camera.groundToWorld(actor.ground.x, actor.ground.y, actor.height);
            sprite.size = is_bucky ? Vec2{48.0F, 72.0F} : Vec2{64.0F, 128.0F};
            sprite.flip_x = actor.facing == Facing::LEFT;
            sprite.tint = actor.tint;
            sprite.depth = actor.ground.y; // ground Z only: a jump never changes draw order
            batch.add(sprite);
        }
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

    Textures textures;
    textures.bucky = renderer->createTexture(makeCheckerImage(48, 72, 12, {255, 205, 40, 255}, {60, 170, 90, 255}));
    textures.pillar = renderer->createTexture(makeCheckerImage(32, 64, 8, {150, 150, 170, 255}, {110, 110, 130, 255}));
    textures.shadow = renderer->createTexture(makeShadowImage(56, 18));

    const int max_frames = config.getInt("frames", 0); // 0 = run until the window is closed
    Camera2D camera;
    SpriteBatch batch;
    FixedStepClock clock;
    Stopwatch frame_timer;
    World world;
    buildArena(world);
    const PhysicsSettings physics;
    SnapshotBuffer snapshots;
    snapshots.capture(world);
    auto drawn = std::make_unique<RenderSnapshot>(); // a few KB: kept off the stack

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
            world.beginTick();
            if (Actor* bucky = world.get(world.player))
            {
                bucky->intent.move = input.move;
                // A frame can run several ticks, but a key press is one jump request
                bucky->intent.jump = i == 0 && input.wasPressed(Action::JUMP);
            }
            stepPhysics(world, physics, static_cast<float>(clock.step()));
            snapshots.capture(world);
            world.endTick();
        }

        if (renderer->beginFrame(BACKGROUND))
        {
            camera.setViewport(renderer->targetSize().width, renderer->targetSize().height);
            batch.clear();
            snapshots.interpolated(static_cast<float>(clock.alpha()), *drawn);
            addSprites(batch, camera, textures, *drawn);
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
