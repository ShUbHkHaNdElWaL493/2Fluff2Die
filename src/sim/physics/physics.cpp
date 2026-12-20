#include "sim/physics/physics.hpp"

namespace ns_2f2d
{
    void stepPhysics(World& world, const PhysicsSettings& settings, float dt)
    {
        updateGroundPhysics(world, settings, dt);
        updateAltitude(world, settings, dt);
    }
} // namespace ns_2f2d
