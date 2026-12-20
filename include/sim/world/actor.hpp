#pragma once

#include <cstdint>

#include "core/handle.hpp"
#include "core/math.hpp"

namespace ns_2f2d
{
    enum class Team : std::uint8_t
    {
        PLAYER,
        ENEMY,
        NEUTRAL
    };

    enum class Facing : std::uint8_t
    {
        RIGHT,
        LEFT
    };

    // Coarse altitude used by gameplay rules (ARCHITECTURE 2.1). Physics maps height to a band.
    enum class HeightBand : std::uint8_t
    {
        GROUND,
        LOW_AIR,
        HIGH_AIR
    };

    // Opaque id of a sprite. The game layer maps it to a texture and size; the sim never
    // knows what it looks like. 0 means "draw nothing".
    using SpriteKey = std::uint32_t;
    inline constexpr SpriteKey NO_SPRITE = 0;

    struct ActorTag
    {
    };
    using ActorHandle = Handle<ActorTag>;

    /**
     * One thing in the world: Bucky, an enemy, a prop. A plain struct (ARCHITECTURE "World,
     * pools and handles"). Optional component blocks (combat, AI, pickup) are added by the
     * systems that own them, each behind a presence flag.
     *
     * The three spatial channels stay separate (ARCHITECTURE 2.1): ground (x, z) and
     * velocity belong to ground physics; height and band to the altitude system; nothing
     * here holds screen positions.
     */
    struct Actor
    {
            Team team = Team::NEUTRAL;
            Facing facing = Facing::RIGHT;
            HeightBand band = HeightBand::GROUND;
            SpriteKey sprite = NO_SPRITE;

            Vec2 ground{0.0F, 0.0F};   // x, z on the ground plane
            Vec2 velocity{0.0F, 0.0F}; // ground units per second
            float height = 0.0F;       // altitude; presentation only, never used by ground physics
            float radius = 16.0F;      // push circle on the ground plane

            Vec4 tint{1.0F, 1.0F, 1.0F, 1.0F};
            int flash_ticks = 0; // > 0: drawn flashing (hit feedback)

            // Pose at the start of the current tick (World::beginTick), for interpolation and swept checks
            Vec2 previous_ground{0.0F, 0.0F};
            float previous_height = 0.0F;
    };
} // namespace ns_2f2d
