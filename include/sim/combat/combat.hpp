#pragma once

// The combat system's entry points, in tick order (ARCHITECTURE 1.5):
//   updateFighters(world, moves)               step b, before physics
//   stepPhysics(world, settings, dt)           steps c and d (sim/physics)
//   resolveCombat(world, moves, settings)      step e, after physics
#include "sim/combat/combat_settings.hpp"
#include "sim/combat/fighter_fsm.hpp"
#include "sim/combat/hit_resolution.hpp"
#include "sim/combat/move_table.hpp"
