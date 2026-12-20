#include "sim/physics/ground_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace ns_2f2d
{
    namespace
    {
        constexpr int RELAX_PASSES = 2;
        constexpr float EPSILON = 1.0e-6F;

        using Bodies = std::array<Actor*, MAX_ACTORS>;

        // v moved toward target by at most max_delta, without overshooting
        Vec2 moveToward(const Vec2& v, const Vec2& target, float max_delta)
        {
            const Vec2 diff = target - v;
            const float distance = glm::length(diff);
            if (distance <= max_delta || distance < EPSILON) return target;
            return v + diff * (max_delta / distance);
        }

        void updateVelocity(Actor& actor, const PhysicsSettings& settings, float dt)
        {
            Vec2 move = actor.intent.move;
            const float length = glm::length(move);
            if (length > 1.0F) move /= length;
            const bool has_input = length > EPSILON;
            const Vec2 target =
                has_input ? Vec2{move.x * actor.move_speed, move.y * actor.move_speed * settings.lane_speed_ratio}
                          : Vec2{0.0F, 0.0F};
            actor.velocity = moveToward(actor.velocity, target, (has_input ? settings.accel : settings.friction) * dt);
        }

        // Push two overlapping solid circles apart, split by inverse mass
        void separate(Actor& a, Actor& b)
        {
            const float inv_a = a.mass > 0.0F ? 1.0F / a.mass : 0.0F;
            const float inv_b = b.mass > 0.0F ? 1.0F / b.mass : 0.0F;
            const float inv_sum = inv_a + inv_b;
            if (inv_sum <= 0.0F) return; // both immovable

            const Vec2 delta = b.ground - a.ground;
            const float distance = glm::length(delta);
            const float min_distance = a.radius + b.radius;
            if (distance >= min_distance) return;

            // Coincident centers have no direction: use +x, so the result is deterministic
            const Vec2 normal = distance > EPSILON ? delta / distance : Vec2{1.0F, 0.0F};
            const float overlap = min_distance - distance;
            a.ground -= normal * (overlap * inv_a / inv_sum);
            b.ground += normal * (overlap * inv_b / inv_sum);
        }

        // Keeps the circle inside the bounds; the velocity going into a wall is lost, the rest slides
        void clampToBounds(Actor& actor, const GroundBounds& bounds)
        {
            for (int axis = 0; axis < 2; ++axis)
            {
                float lo = bounds.min[axis] + actor.radius;
                float hi = bounds.max[axis] - actor.radius;
                if (hi < lo) lo = hi = 0.5F * (bounds.min[axis] + bounds.max[axis]); // arena smaller than the actor
                if (actor.ground[axis] < lo)
                {
                    actor.ground[axis] = lo;
                    actor.velocity[axis] = std::max(actor.velocity[axis], 0.0F);
                }
                else if (actor.ground[axis] > hi)
                {
                    actor.ground[axis] = hi;
                    actor.velocity[axis] = std::min(actor.velocity[axis], 0.0F);
                }
            }
        }
    } // namespace

    void updateGroundPhysics(World& world, const PhysicsSettings& settings, float dt)
    {
        if (!(dt > 0.0F)) return;

        // Pool storage never moves, so these pointers stay valid for the whole call
        Bodies bodies{};
        std::size_t count = 0;
        float fastest = 0.0F;
        world.forEachActor(
            [&](ActorHandle, Actor& actor)
            {
                if (!actor.frozen)
                {
                    updateVelocity(actor, settings, dt);
                    fastest = std::max(fastest, glm::length(actor.velocity));
                }
                bodies[count++] = &actor;
            });

        const float distance = fastest * dt;
        const int wanted = static_cast<int>(std::ceil(distance / std::max(settings.max_substep, EPSILON)));
        const int substeps = std::clamp(wanted, 1, std::max(settings.max_substeps, 1));
        const float sub_dt = dt / static_cast<float>(substeps);

        for (int step = 0; step < substeps; ++step)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                if (!bodies[i]->frozen) bodies[i]->ground += bodies[i]->velocity * sub_dt;
            }
            for (int pass = 0; pass < RELAX_PASSES; ++pass)
            {
                for (std::size_t i = 0; i < count; ++i)
                {
                    if (!bodies[i]->solid) continue;
                    for (std::size_t j = i + 1; j < count; ++j)
                    {
                        if (bodies[j]->solid) separate(*bodies[i], *bodies[j]);
                    }
                }
                for (std::size_t i = 0; i < count; ++i)
                {
                    clampToBounds(*bodies[i], world.bounds);
                }
            }
        }
    }
} // namespace ns_2f2d
