#pragma once

#include "data/id_table.hpp"
#include "sim/combat/move_table.hpp"
#include "sim/world/world.hpp"

namespace ns_2f2d
{
    /**
     * Step b of the tick (ARCHITECTURE 1.5): advances every fighter's state machine before
     * physics, for actors whose combat block is present.
     *
     *  - Hit-stop: while hitstop_ticks > 0 the actor is `frozen` (physics skips it) and its
     *    move frame and hitstun do not advance.
     *  - Locomotion: faces the way it moves; a light or heavy attack edge on the ground starts
     *    that move (frame 0, empty hit list, armor refilled).
     *  - Attack: rooted (move and jump intents are cleared); one frame per tick; back to
     *    locomotion after the last frame, and a new attack may start on that same tick.
     *  - Hitstun: rooted; counts down, then locomotion.
     *
     * A fighter with 0 hp or an unknown move id does nothing. Attack edges are not buffered
     * yet: an edge during hit-stop or an attack is dropped.
     */
    void updateFighters(World& world, const IdTable<MoveTag>& moves);
} // namespace ns_2f2d
