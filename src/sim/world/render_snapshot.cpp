#include "sim/world/render_snapshot.hpp"

namespace ns_2f2d
{
    void captureSnapshot(const World& world, RenderSnapshot& out)
    {
        out.count = 0;
        out.tick = world.tick;
        world.forEachActor(
            [&out](ActorHandle handle, const Actor& actor)
            {
                SnapshotActor& entry = out.actors[out.count++];
                entry.handle = handle;
                entry.sprite = actor.sprite;
                entry.ground = actor.ground;
                entry.height = actor.height;
                entry.facing = actor.facing;
                entry.tint = actor.tint;
                entry.flash = actor.flash_ticks > 0;
                entry.health =
                    actor.combat.present && actor.combat.max_hp > 0
                        ? clamp(static_cast<float>(actor.combat.hp) / static_cast<float>(actor.combat.max_hp), 0.0F,
                                1.0F)
                        : -1.0F;
            });
        const Actor* player = world.get(world.player);
        out.camera_target = player != nullptr ? player->ground : Vec2{0.0F, 0.0F};
    }

    void interpolateSnapshot(const RenderSnapshot& previous, const RenderSnapshot& current, float alpha,
                             RenderSnapshot& out)
    {
        const float t = clamp(alpha, 0.0F, 1.0F);
        out.count = current.count;
        out.tick = current.tick;
        out.camera_target = lerp(previous.camera_target, current.camera_target, t);

        // Both lists are in slot order, so one forward walk through `previous` matches them
        std::uint32_t p = 0;
        for (std::uint32_t i = 0; i < current.count; ++i)
        {
            const SnapshotActor& now = current.actors[i];
            while (p < previous.count && previous.actors[p].handle.index < now.handle.index)
            {
                ++p;
            }
            SnapshotActor& entry = out.actors[i];
            entry = now;
            if (p < previous.count && previous.actors[p].handle == now.handle)
            {
                entry.ground = lerp(previous.actors[p].ground, now.ground, t);
                entry.height = lerp(previous.actors[p].height, now.height, t);
            }
        }
    }

    void SnapshotBuffer::capture(const World& world)
    {
        if (!primed)
        {
            captureSnapshot(world, current_snapshot);
            previous_snapshot = current_snapshot;
            primed = true;
            return;
        }
        previous_snapshot = current_snapshot;
        captureSnapshot(world, current_snapshot);
    }

    void SnapshotBuffer::interpolated(float alpha, RenderSnapshot& out) const
    {
        interpolateSnapshot(previous_snapshot, current_snapshot, alpha, out);
    }
} // namespace ns_2f2d
