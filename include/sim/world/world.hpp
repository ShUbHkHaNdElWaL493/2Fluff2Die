#pragma once

#include <cstddef>
#include <cstdint>

#include "core/event_queue.hpp"
#include "core/pool.hpp"
#include "core/random.hpp"
#include "sim/world/actor.hpp"

namespace ns_2f2d
{
    inline constexpr std::uint32_t MAX_ACTORS = 64;

    struct ActorSpawned
    {
            ActorHandle actor;
            Team team = Team::NEUTRAL;
    };

    struct ActorDespawned
    {
            ActorHandle actor; // already stale when consumers read it
            Team team = Team::NEUTRAL;
    };

    // An actor's jump ended and it is back on the ground (the locomotion FSM consumes this)
    struct Landed
    {
            ActorHandle actor;
    };

    // A move connected (sim/combat). `damage` is what the defender lost; `absorbed` means hyper-armor took the hit.
    struct HitConfirmed
    {
            ActorHandle attacker;
            ActorHandle defender;
            MoveId move;
            int damage = 0;
            bool absorbed = false;
    };

    struct DamageTaken
    {
            ActorHandle defender;
            ActorHandle attacker;
            int damage = 0;
    };

    // Hyper-armor soaked a hit (the Brawling meter will listen to this)
    struct ArmorAbsorbed
    {
            ActorHandle defender;
            ActorHandle attacker;
            int hits_left = 0;
    };

    // An actor's hp reached 0 (pushed once); what happens to it is up to the game or the director
    struct Defeated
    {
            ActorHandle actor;
            ActorHandle by;
    };

    // Director input: a prop, switch or script fired trigger `id` (the game pushes it before the Director runs)
    struct TriggerFired
    {
            std::uint32_t id = 0;
    };

    // Director outputs, each pushed once per occurrence (sim/director)
    struct EncounterStarted
    {
            std::uint32_t encounter = 0;
    };

    struct WaveStarted
    {
            std::uint32_t encounter = 0;
            std::uint32_t wave = 0;
    };

    struct EncounterCleared
    {
            std::uint32_t encounter = 0;
    };

    struct ArenaCleared
    {
    };

    // Run flow outputs (sim/run); `node` is a district graph node index
    struct RoomEntered
    {
            std::uint32_t node = 0;
    };

    struct RoomCleared
    {
            std::uint32_t node = 0;
    };

    struct RunEnded
    {
            bool victory = false;
    };

    // The walkable area on the ground plane (x, z). Actors stay inside it, shrunk by their radius.
    struct GroundBounds
    {
            Vec2 min{-1.0e6F, -1.0e6F};
            Vec2 max{1.0e6F, 1.0e6F};
    };

    inline constexpr std::uint32_t MAX_COMBAT_EVENTS = 128;
    inline constexpr std::uint32_t MAX_DIRECTOR_EVENTS = 16;

    // One typed queue per event type (ARCHITECTURE "Events"); later systems add theirs here
    struct WorldEvents
    {
            EventQueue<ActorSpawned, MAX_ACTORS> spawned;
            EventQueue<ActorDespawned, MAX_ACTORS> despawned;
            EventQueue<Landed, MAX_ACTORS> landed;
            EventQueue<HitConfirmed, MAX_COMBAT_EVENTS> hits;
            EventQueue<DamageTaken, MAX_COMBAT_EVENTS> damage;
            EventQueue<ArmorAbsorbed, MAX_COMBAT_EVENTS> armor_absorbed;
            EventQueue<Defeated, MAX_COMBAT_EVENTS> defeated;
            EventQueue<TriggerFired, MAX_DIRECTOR_EVENTS> triggers;
            EventQueue<EncounterStarted, MAX_DIRECTOR_EVENTS> encounters_started;
            EventQueue<WaveStarted, MAX_DIRECTOR_EVENTS> waves_started;
            EventQueue<EncounterCleared, MAX_DIRECTOR_EVENTS> encounters_cleared;
            EventQueue<ArenaCleared, MAX_DIRECTOR_EVENTS> arenas_cleared;
            EventQueue<RoomEntered, MAX_DIRECTOR_EVENTS> rooms_entered;
            EventQueue<RoomCleared, MAX_DIRECTOR_EVENTS> rooms_cleared;
            EventQueue<RunEnded, MAX_DIRECTOR_EVENTS> run_ended;

            void clear()
            {
                spawned.clear();
                despawned.clear();
                landed.clear();
                hits.clear();
                damage.clear();
                armor_absorbed.clear();
                defeated.clear();
                triggers.clear();
                encounters_started.clear();
                waves_started.clear();
                encounters_cleared.clear();
                arenas_cleared.clear();
                rooms_entered.clear();
                rooms_cleared.clear();
                run_ended.clear();
            }
    };

    /**
     * All simulation state of one room: the actor pool, the seeded RNG, the event queues
     * and the tick counter. Systems are free functions over World&, called in the fixed
     * order of the tick (ARCHITECTURE 1.5). No SDL, no GPU.
     *
     * A tick looks like:  beginTick(); ...systems...; endTick();
     */
    struct World
    {
            explicit World(std::uint64_t seed = 0);

            Pool<Actor, MAX_ACTORS, ActorTag> actors;
            Pcg32 rng;
            WorldEvents events;
            GroundBounds bounds; // set by the room; reset() makes it unbounded again
            ActorHandle player;  // invalid until the game sets it; cleared when that actor despawns
            std::uint64_t tick = 0;

            // Adds an actor (its previous pose is set to its pose). Invalid handle if the pool is full.
            ActorHandle spawn(const Actor& actor);

            // False if the handle was already stale. Stale handles are safe to pass.
            bool despawn(ActorHandle handle);

            Actor* get(ActorHandle handle)
            {
                return actors.get(handle);
            }

            const Actor* get(ActorHandle handle) const
            {
                return actors.get(handle);
            }

            std::size_t actorCount() const
            {
                return actors.size();
            }

            // fn(ActorHandle, Actor&) for every live actor in slot order (deterministic).
            // Despawning inside is fine; spawning inside is not.
            template <typename Fn> void forEachActor(Fn&& fn)
            {
                actors.forEach(fn);
            }

            template <typename Fn> void forEachActor(Fn&& fn) const
            {
                actors.forEach(fn);
            }

            // Start of a tick: remember every actor's pose so the renderer can interpolate
            void beginTick();

            // End of a tick: clear the event queues and advance the tick counter
            void endTick();

            // Room transition: drop every actor and event, restart the tick count, reseed
            void reset(std::uint64_t seed);
    };
} // namespace ns_2f2d
