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
     * What an actor wants to do this tick: the player's input or an AI decision, written by
     * the game layer or the AI before physics runs. `move` has x right and y up/away from the
     * camera, length at most 1 (the ActionFrame convention). `jump` is an edge: set it for
     * exactly one tick, not while the button is held.
     */
    struct Intent
    {
            Vec2 move{0.0F, 0.0F};
            bool jump = false;
    };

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
            float mass = 1.0F;         // share of push-out an actor takes; 0 = immovable
            bool solid = true;         // takes part in push-out against other solid actors

            Intent intent;
            float move_speed = 260.0F;  // top ground speed in X; Z is slower by the lane ratio
            float jump_apex = 64.0F;    // peak height of a jump
            float jump_duration = 0.6F; // seconds from take-off to landing

            // Jump timeline, in ticks (owned by the altitude system); jump_total 0 = not jumping
            int jump_elapsed = 0;
            int jump_total = 0;

            Vec4 tint{1.0F, 1.0F, 1.0F, 1.0F};
            int flash_ticks = 0; // > 0: drawn flashing (hit feedback)

            // Pose at the start of the current tick (World::beginTick), for interpolation and swept checks
            Vec2 previous_ground{0.0F, 0.0F};
            float previous_height = 0.0F;
    };
} // namespace ns_2f2d
