#pragma once

#include "sim/physics/physics_settings.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    /**
     * Ground channel (ARCHITECTURE 2.2): intent -> velocity -> move -> collide -> commit.
     *
     * - The wanted velocity is (move.x * speed, move.y * speed * lane_speed_ratio); the intent
     *   vector is limited to length 1, so diagonals are not faster.
     * - Velocity approaches it by accel * dt (friction * dt with no input), never overshooting.
     * - The move is split into sub-steps so a fast actor cannot tunnel through another.
     * - After each sub-step, overlapping solid circles are pushed apart by inverse mass
     *   (mass 0 is immovable) and everyone is clamped inside world.bounds; actors slide along
     *   walls and lose only the velocity going into them.
     *
     * Never reads height or band: the ground plane is all it knows (ARCHITECTURE 2.1, rule 2).
     */
    void updateGroundPhysics(World& world, const PhysicsSettings& settings, float dt);
} // namespace ns_2f2d
