#pragma once

#include "sim/physics/altitude.hpp"
#include "sim/physics/ground_physics.hpp"
#include "sim/physics/physics_settings.hpp"

namespace ns_2f2d
{
    /**
     * Physics part of one sim tick, in the order of ARCHITECTURE 1.5 (steps c and d):
     * ground physics, then altitude. The caller runs the tick around it:
     *
     *     world.beginTick();
     *     ...set intents...
     *     stepPhysics(world, settings, dt);
     *     snapshots.capture(world);
     *     world.endTick();
     */
    void stepPhysics(World& world, const PhysicsSettings& settings, float dt);
} // namespace ns_2f2d
