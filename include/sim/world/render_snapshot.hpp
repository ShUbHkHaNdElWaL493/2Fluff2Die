#pragma once

#include <array>
#include <cstdint>

#include "core/math.hpp"
#include "sim/world/actor.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    /**
     * What the renderer needs to know about one actor, and nothing else (ARCHITECTURE "The
     * sim/render contract"). The game layer turns it into a sprite: it maps `sprite` to a
     * texture and size, and feeds ground and height to the camera. Ground Z alone decides
     * draw order.
     */
    struct SnapshotActor
    {
            ActorHandle handle;
            SpriteKey sprite = NO_SPRITE;
            Vec2 ground{0.0F, 0.0F};
            float height = 0.0F;
            Facing facing = Facing::RIGHT;
            Vec4 tint{1.0F, 1.0F, 1.0F, 1.0F};
            bool flash = false;
            float health = -1.0F; // hp / max_hp, or -1 for an actor that takes no part in combat
    };

    // Plain data, fixed size, no allocation. Actors are in pool slot order.
    struct RenderSnapshot
    {
            std::array<SnapshotActor, MAX_ACTORS> actors;
            std::uint32_t count = 0;
            std::uint64_t tick = 0;
            Vec2 camera_target{0.0F, 0.0F}; // the player's ground position, or the origin without one
    };

    // Fills `out` from the world (call at the end of a tick)
    void captureSnapshot(const World& world, RenderSnapshot& out);

    /**
     * Blends two snapshots for drawing between ticks. alpha (clamped to 0..1) 0 gives
     * `previous` poses, 1 gives `current`. Actors are matched by handle, so a slot reused
     * by a new actor never slides in from the old one; an actor that appeared this tick is
     * drawn at its current pose and one that vanished is dropped. Sprite, facing, tint and
     * flash always come from `current`. `out` must not be one of the inputs.
     */
    void interpolateSnapshot(const RenderSnapshot& previous, const RenderSnapshot& current, float alpha,
                             RenderSnapshot& out);

    // Keeps the last two snapshots
    class SnapshotBuffer
    {
        public:

            // Call once per tick, after the systems ran. The first capture fills both
            // snapshots, so there is nothing to blend from until the second tick.
            void capture(const World& world);

            void interpolated(float alpha, RenderSnapshot& out) const;

            const RenderSnapshot& previous() const
            {
                return previous_snapshot;
            }

            const RenderSnapshot& current() const
            {
                return current_snapshot;
            }

        private:

            RenderSnapshot previous_snapshot;
            RenderSnapshot current_snapshot;
            bool primed = false;
    };
} // namespace ns_2f2d
