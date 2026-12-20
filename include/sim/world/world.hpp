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

    // The walkable area on the ground plane (x, z). Actors stay inside it, shrunk by their radius.
    struct GroundBounds
    {
            Vec2 min{-1.0e6F, -1.0e6F};
            Vec2 max{1.0e6F, 1.0e6F};
    };

    // One typed queue per event type (ARCHITECTURE "Events"); later systems add theirs here
    struct WorldEvents
    {
            EventQueue<ActorSpawned, MAX_ACTORS> spawned;
            EventQueue<ActorDespawned, MAX_ACTORS> despawned;
            EventQueue<Landed, MAX_ACTORS> landed;

            void clear()
            {
                spawned.clear();
                despawned.clear();
                landed.clear();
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
