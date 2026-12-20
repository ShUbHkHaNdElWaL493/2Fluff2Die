#pragma once

namespace ns_2f2d
{
    /**
     * Global physics tunables. Per-actor values (speed, jump height, mass) live on the Actor.
     * They stay in code until the first tuning table exists in the data module.
     */
    struct PhysicsSettings
    {
            float lane_speed_ratio = 0.6F; // Z speed relative to X speed (ARCHITECTURE 2.2)
            float accel = 2400.0F;         // ground units per second squared, toward the wanted velocity
            float friction = 3000.0F;      // the same, when there is no input

            float max_substep = 8.0F; // longest distance an actor moves between two collision passes
            int max_substeps = 8;     // cap on collision passes per tick

            // Height bands (ARCHITECTURE 2.1): below low_air_height is GROUND, from high_air_height HIGH_AIR
            float low_air_height = 12.0F;
            float high_air_height = 80.0F;
    };
} // namespace ns_2f2d
