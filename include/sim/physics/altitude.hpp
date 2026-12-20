#pragma once

#include "sim/physics/physics_settings.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    // GROUND below low_air_height, LOW_AIR below high_air_height, HIGH_AIR from there up
    HeightBand bandForHeight(float height, const PhysicsSettings& settings);

    /**
     * Altitude channel (ARCHITECTURE 2.1 rule 4, 2.2): a jump is a timeline. intent.jump
     * starts it if the actor is not already jumping (no double jump). Height then follows
     * 4 * apex * t * (1 - t) over duration (t = 0..1), the band follows the height, and on
     * the last tick the actor is back at height 0 on GROUND and a Landed event is pushed.
     * Ground position and velocity are never touched.
     */
    void updateAltitude(World& world, const PhysicsSettings& settings, float dt);
} // namespace ns_2f2d
