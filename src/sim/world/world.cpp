#include "sim/world/world.hpp"

namespace ns_2f2d
{
    World::World(std::uint64_t seed) : rng(seed) {}

    ActorHandle World::spawn(const Actor& actor)
    {
        Actor copy = actor;
        copy.previous_ground = copy.ground;
        copy.previous_height = copy.height;
        const ActorHandle handle = actors.create(copy);
        if (handle.valid()) events.spawned.push(ActorSpawned{handle, copy.team});
        return handle;
    }

    bool World::despawn(ActorHandle handle)
    {
        const Actor* actor = actors.get(handle);
        if (actor == nullptr) return false;
        events.despawned.push(ActorDespawned{handle, actor->team});
        actors.destroy(handle);
        if (handle == player) player = ActorHandle{};
        return true;
    }

    void World::beginTick()
    {
        actors.forEach(
            [](ActorHandle, Actor& actor)
            {
                actor.previous_ground = actor.ground;
                actor.previous_height = actor.height;
            });
    }

    void World::endTick()
    {
        events.clear();
        ++tick;
    }

    void World::reset(std::uint64_t seed)
    {
        actors.clear();
        events.clear();
        bounds = GroundBounds{};
        player = ActorHandle{};
        tick = 0;
        rng.seed(seed);
    }
} // namespace ns_2f2d
