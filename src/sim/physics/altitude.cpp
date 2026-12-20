#include "sim/physics/altitude.hpp"

#include <algorithm>
#include <cmath>

namespace ns_2f2d
{
    HeightBand bandForHeight(float height, const PhysicsSettings& settings)
    {
        if (height < settings.low_air_height) return HeightBand::GROUND;
        if (height < settings.high_air_height) return HeightBand::LOW_AIR;
        return HeightBand::HIGH_AIR;
    }

    void updateAltitude(World& world, const PhysicsSettings& settings, float dt)
    {
        if (!(dt > 0.0F)) return;
        world.forEachActor(
            [&](ActorHandle handle, Actor& actor)
            {
                if (actor.frozen) return; // hit-stop pauses the jump timeline too
                if (actor.jump_total == 0)
                {
                    if (!actor.intent.jump) return;
                    actor.jump_total = std::max(1, static_cast<int>(std::lround(actor.jump_duration / dt)));
                    actor.jump_elapsed = 0;
                }

                ++actor.jump_elapsed;
                if (actor.jump_elapsed >= actor.jump_total)
                {
                    actor.jump_elapsed = 0;
                    actor.jump_total = 0;
                    actor.height = 0.0F;
                    actor.band = HeightBand::GROUND;
                    world.events.landed.push(Landed{handle});
                    return;
                }
                const float t = static_cast<float>(actor.jump_elapsed) / static_cast<float>(actor.jump_total);
                actor.height = 4.0F * actor.jump_apex * t * (1.0F - t);
                actor.band = bandForHeight(actor.height, settings);
            });
    }
} // namespace ns_2f2d
