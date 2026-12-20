// Demo: a window, a real GPU named in the log, and a short run: Bucky fights waves of standing
// enemies room by room along a district graph, picking his route at the exit markers. Driven by
// the sim (World, physics, combat, director, run) and drawn from its interpolated snapshot.
// Moves, enemies, arenas, room types and the district are read from data/.
// This becomes the thin entry point of the `game` module.
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>

#include "core/clock.hpp"
#include "core/config.hpp"
#include "core/math.hpp"
#include "data/catalog.hpp"
#include "debug_ui/debug_ui.hpp"
#include "logger/logger.hpp"
#include "meta/commit.hpp"
#include "meta/save.hpp"
#include "platform/gpu_env.hpp"
#include "platform/paths.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"
#include "sim/combat/combat.hpp"
#include "sim/director/director.hpp"
#include "sim/physics/physics.hpp"
#include "sim/run/run.hpp"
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
    constexpr SpriteKey SPRITE_GRUNT = 3;
    constexpr SpriteKey SPRITE_BRUTE = 4;

    constexpr int BUCKY_HP = 200;

    struct Textures
    {
            TextureId bucky = INVALID_TEXTURE;
            TextureId pillar = INVALID_TEXTURE;
            TextureId shadow = INVALID_TEXTURE;
            TextureId grunt = INVALID_TEXTURE;
            TextureId brute = INVALID_TEXTURE;
            TextureId white = INVALID_TEXTURE;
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

    // A one-pixel white image, tinted and stretched into health bars
    Image makeWhiteImage()
    {
        Image image;
        image.width = 1;
        image.height = 1;
        image.pixels = {255, 255, 255, 255};
        return image;
    }

    // Bucky as the run's player prototype; each room places a copy at its start
    Actor makeBucky(const IdTable<MoveTag>& moves)
    {
        Actor bucky;
        bucky.team = Team::PLAYER;
        bucky.sprite = SPRITE_BUCKY;
        bucky.radius = 18.0F;
        bucky.combat.present = true;
        bucky.combat.hp = BUCKY_HP;
        bucky.combat.max_hp = BUCKY_HP;
        bucky.combat.light_move = moves.find("bucky_light");
        bucky.combat.heavy_move = moves.find("bucky_heavy");
        return bucky;
    }

    // Solid pillars (immovable actors) along the strip, at different depths so the depth sort is visible.
    // Kept clear of the player's start and the exit markers at the right edge.
    void spawnDecor(World& world, const ArenaDef& arena)
    {
        const float first = arena.bounds_min.x + 300.0F;
        const float last = arena.bounds_max.x - 250.0F;
        for (int i = 0; first + 380.0F * static_cast<float>(i) <= last; ++i)
        {
            const float x = first + 380.0F * static_cast<float>(i);
            Actor pillar;
            pillar.sprite = SPRITE_PILLAR;
            pillar.ground = {x, (i % 2 == 0 ? -1.0F : 1.0F) * 150.0F};
            pillar.radius = 22.0F;
            pillar.mass = 0.0F;
            world.spawn(pillar);
        }
    }

    const char* roomModeName(RoomMode mode)
    {
        switch (mode)
        {
            case RoomMode::STANDARD_ARENA: return "standard arena";
            case RoomMode::MINI_BOSS: return "mini-boss (placeholder)";
            case RoomMode::DUEL: return "syndicate duel (placeholder)";
            case RoomMode::MARKET: return "black market (placeholder)";
            case RoomMode::ROOST: return "healing roost";
        }
        return "?";
    }

    Vec4 roomModeColor(RoomMode mode)
    {
        switch (mode)
        {
            case RoomMode::STANDARD_ARENA: return {0.9F, 0.9F, 0.9F, 1.0F};
            case RoomMode::MINI_BOSS: return {0.9F, 0.5F, 0.1F, 1.0F};
            case RoomMode::DUEL: return {0.9F, 0.15F, 0.15F, 1.0F};
            case RoomMode::MARKET: return {0.7F, 0.3F, 0.9F, 1.0F};
            case RoomMode::ROOST: return {0.3F, 0.9F, 0.4F, 1.0F};
        }
        return {1.0F, 1.0F, 1.0F, 1.0F};
    }

    // Routing markers: a tall coloured bar per exit, in the colour of the room it leads to
    void addMarkers(SpriteBatch& batch, const Camera2D& camera, const Textures& textures, const Run& run,
                    const IdTable<RoomTypeTag>& room_types)
    {
        if (run.phase != RoomPhase::EXIT_SELECT && run.phase != RoomPhase::TRANSITION) return;
        for (std::size_t i = 0; i < run.marker_count; ++i)
        {
            const RoomTypeDef* type = room_types.get(run.markers[i].type);
            SpriteDraw bar;
            bar.texture = textures.white;
            bar.position = camera.groundToWorld(run.markers[i].ground.x, run.markers[i].ground.y);
            bar.size = {28.0F, 90.0F};
            bar.tint = type != nullptr ? roomModeColor(type->mode) : Vec4{1.0F, 1.0F, 1.0F, 1.0F};
            bar.depth = run.markers[i].ground.y - 1.0F;
            batch.add(bar);
        }
    }

    // Camera follows the player along the strip; a fight lock keeps the view inside its window
    void followPlayer(Camera2D& camera, const RenderSnapshot& snapshot, const Director& director, const ArenaDef* arena)
    {
        const float half_view = camera.viewport.x * 0.5F / std::max(camera.zoom, 0.001F);
        float lo = -1.0e6F;
        float hi = 1.0e6F;
        if (director.camera_lock.active)
        {
            lo = director.camera_lock.min_x;
            hi = director.camera_lock.max_x;
        }
        else if (arena != nullptr)
        {
            lo = arena->bounds_min.x;
            hi = arena->bounds_max.x;
        }
        float x = snapshot.camera_target.x;
        if (hi - lo >= 2.0F * half_view)
            x = clamp(x, lo + half_view, hi - half_view);
        else
            x = 0.5F * (lo + hi); // the window is narrower than the screen: centre it
        camera.center.x = x;
    }

    // Two tall bars at the edges of the fight window while the gates are closed
    void addGates(SpriteBatch& batch, const Camera2D& camera, const Textures& textures, const Director& director)
    {
        if (!director.gates_closed) return;
        for (const float x : {director.camera_lock.min_x, director.camera_lock.max_x})
        {
            for (const float z : {-200.0F, 200.0F})
            {
                SpriteDraw bar;
                bar.texture = textures.white;
                bar.position = camera.groundToWorld(x, z);
                bar.size = {8.0F, 110.0F};
                bar.tint = {0.9F, 0.75F, 0.2F, 0.9F};
                bar.depth = z - 1.0F;
                batch.add(bar);
            }
        }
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
            sprite.texture = is_bucky                       ? textures.bucky
                             : actor.sprite == SPRITE_GRUNT ? textures.grunt
                             : actor.sprite == SPRITE_BRUTE ? textures.brute
                                                            : textures.pillar;
            sprite.position = camera.groundToWorld(actor.ground.x, actor.ground.y, actor.height);
            sprite.size = is_bucky                       ? Vec2{48.0F, 72.0F}
                          : actor.sprite == SPRITE_GRUNT ? Vec2{48.0F, 80.0F}
                          : actor.sprite == SPRITE_BRUTE ? Vec2{64.0F, 100.0F}
                                                         : Vec2{64.0F, 128.0F};
            sprite.flip_x = actor.facing == Facing::LEFT;
            sprite.tint = actor.flash ? Vec4{3.0F, 3.0F, 3.0F, 1.0F} : actor.tint; // hit flash
            sprite.depth = actor.ground.y; // ground Z only: a jump never changes draw order
            batch.add(sprite);

            if (actor.health >= 0.0F)
            {
                // Health bar above the head: dark back, red-to-green fill; in front of everything at its depth
                const float bar_width = 48.0F;
                const Vec2 top = sprite.position + Vec2{0.0F, sprite.size.y + 8.0F};
                SpriteDraw back;
                back.texture = textures.white;
                back.position = top;
                back.size = {bar_width + 2.0F, 7.0F};
                back.origin = {0.5F, 0.5F};
                back.tint = {0.0F, 0.0F, 0.0F, 0.7F};
                back.depth = actor.ground.y - 0.5F;
                batch.add(back);

                SpriteDraw fill = back;
                fill.size = {bar_width * actor.health, 5.0F};
                fill.position = {top.x - bar_width * 0.5F + fill.size.x * 0.5F, top.y};
                fill.tint = {1.0F - actor.health, 0.2F + 0.8F * actor.health, 0.2F, 1.0F};
                fill.depth = actor.ground.y - 0.6F;
                if (fill.size.x > 0.0F) batch.add(fill);
            }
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
    textures.grunt = renderer->createTexture(makeCheckerImage(48, 80, 12, {200, 70, 70, 255}, {120, 40, 40, 255}));
    textures.brute = renderer->createTexture(makeCheckerImage(64, 100, 16, {150, 60, 160, 255}, {80, 30, 100, 255}));
    textures.white = renderer->createTexture(makeWhiteImage());

    // The move table: the first data table. Without it the demo still runs, just without attacks
    Catalog catalog;
    registerCombatTables(catalog);
    registerDirectorTables(catalog);
    registerRunTables(catalog);
    {
        DataErrors data_errors;
        if (!catalog.load(config.getString("data.root", F2D_DATA_DIR), data_errors))
        {
            data_errors.logAll();
            LOG_WARN("Game data failed to load: some of it is unavailable");
        }
    }
    const IdTable<MoveTag>& moves = catalog.table<MoveTag>();
    const RunTables run_tables{catalog.table<RoomTypeTag>(), catalog.table<DistrictTag>(), catalog.table<ArenaTag>(),
                               catalog.table<ArchetypeTag>()};
    const DistrictId district = catalog.table<DistrictTag>().find("back_alleys");
    if (!district.valid()) LOG_WARN("District 'back_alleys' not found: the run cannot start");

    const int max_frames = config.getInt("frames", 0); // 0 = run until the window is closed
    Camera2D camera;
    SpriteBatch batch;
    FixedStepClock clock;
    Stopwatch frame_timer;
    World world;
    Run run;
    const RunSettings run_settings;
    std::uint64_t run_seed = static_cast<std::uint64_t>(std::max(config.getInt("run.seed", 1), 0));
    const Actor bucky_proto = makeBucky(moves);
    std::uint32_t decor_serial = 0;
    RoomPhase logged_phase = RoomPhase::ENDED;
    int logged_scraps = 0;

    // The permanent profile: loaded now, saved when a run starts (so its id is never reused) and when it ends
    const std::filesystem::path save_file = savePath(config.getString("save.file", "profile.json"));
    LoadResult loaded_profile = loadProfile(save_file);
    MetaProfile profile = loaded_profile.profile;
    const char* const source_names[] = {"main file", "backup", "new profile"};
    LOG_INFO("Profile: " << profile.neckbands << " Neckbands (" << source_names[static_cast<int>(loaded_profile.source)]
                         << ")");
    const auto begin_profile_run = [&]() -> std::uint64_t
    {
        const std::uint64_t run_id = beginRun(profile);
        saveProfile(save_file, profile);
        return run_id;
    };

    startRun(world, run, run_tables, district, run_seed, begin_profile_run(), bucky_proto, run_settings);
    const PhysicsSettings physics;
    const CombatSettings combat;
    const DirectorSettings director_settings;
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
                bucky->intent.light_attack = i == 0 && input.wasPressed(Action::LIGHT_ATTACK);
                bucky->intent.heavy_attack = i == 0 && input.wasPressed(Action::HEAVY_ATTACK);
            }
            if (const Actor* bucky = world.get(world.player);
                bucky != nullptr && (bucky->intent.light_attack || bucky->intent.heavy_attack))
            {
                LOG_INFO("Attack pressed (" << (bucky->intent.heavy_attack ? "heavy" : "light") << ")");
            }
            updateFighters(world, moves);
            stepPhysics(world, physics, static_cast<float>(clock.step()));
            resolveCombat(world, moves, combat);
            for (const HitConfirmed& hit : world.events.hits)
            {
                LOG_INFO("Hit: " << moves.nameOf(hit.move) << " for " << hit.damage
                                 << (hit.absorbed ? " (armor)" : ""));
            }
            updateRun(world, run, run_tables, run_settings, director_settings);
            for (const EncounterStarted& event : world.events.encounters_started)
                LOG_INFO("Encounter " << event.encounter + 1 << " started");
            for (const WaveStarted& event : world.events.waves_started)
                LOG_INFO("Wave " << event.wave + 1 << " started");
            for (const EncounterCleared& event : world.events.encounters_cleared)
                LOG_INFO("Encounter " << event.encounter + 1 << " cleared");

            // A new room was loaded (the world was reset): build its decor and say where we are
            if (run.room_serial != decor_serial && run.phase != RoomPhase::ENDED)
            {
                decor_serial = run.room_serial;
                if (const ArenaDef* room_arena = run_tables.arenas.get(run.room_arena)) spawnDecor(world, *room_arena);
                const GraphNode& node = run.state.graph.nodes[static_cast<std::size_t>(run.state.current_node)];
                LOG_INFO("Room " << run.state.rooms_cleared + 1 << ": " << roomModeName(run.room_mode) << " on '"
                                 << run_tables.arenas.nameOf(node.arena) << "' (hp " << run.state.hp << ", scraps "
                                 << run.state.scraps << ")");
            }
            if (run.phase != logged_phase)
            {
                logged_phase = run.phase;
                if (run.phase == RoomPhase::EXIT_SELECT)
                {
                    std::string exits;
                    for (std::size_t m = 0; m < run.marker_count; ++m)
                    {
                        const RoomTypeDef* type = run_tables.room_types.get(run.markers[m].type);
                        exits += (m > 0 ? ", " : "") + std::string(type != nullptr ? roomModeName(type->mode) : "?");
                    }
                    LOG_INFO("Room cleared. Exits: " << exits);
                }
            }
            if (run.state.scraps != logged_scraps)
            {
                logged_scraps = run.state.scraps;
                LOG_INFO("Scraps: " << logged_scraps);
            }
            if (run.phase == RoomPhase::ENDED)
            {
                LOG_INFO((run.result == RunResult::VICTORY ? "Run won" : "Run lost"));
                if (const DistrictDef* district_def = run_tables.districts.get(district))
                {
                    const RunSummary summary = summarizeLedger(run.state, run_tables.room_types, *district_def);
                    if (commitRun(profile, run.state.run_id, summary) == CommitResult::APPLIED)
                    {
                        saveProfile(save_file, profile);
                        LOG_INFO("Run committed: +" << summary.neckbands << " Neckbands (total " << profile.neckbands
                                                    << ")");
                    }
                }
                ++run_seed;
                startRun(world, run, run_tables, district, run_seed, begin_profile_run(), bucky_proto, run_settings);
                logged_phase = RoomPhase::ENDED;
                logged_scraps = 0;
            }
            snapshots.capture(world);
            world.endTick();
        }

        if (renderer->beginFrame(BACKGROUND))
        {
            camera.setViewport(renderer->targetSize().width, renderer->targetSize().height);
            batch.clear();
            snapshots.interpolated(static_cast<float>(clock.alpha()), *drawn);
            followPlayer(camera, *drawn, run.director, run_tables.arenas.get(run.room_arena));
            addSprites(batch, camera, textures, *drawn);
            addGates(batch, camera, textures, run.director);
            addMarkers(batch, camera, textures, run, run_tables.room_types);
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
