#pragma once

#include <optional>

#include "core/math.hpp"
#include "data/catalog.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"
#include "sim/combat/move_table.hpp"
#include "sim/world/actor.hpp"

namespace ns_2f2d
{
    /**
     * An enemy stat block (ARCHITECTURE 2.3: "archetypes are shared, immutable data"). An
     * enemy instance (an Actor) holds only the mutable deltas; this stays in the table.
     */
    struct ArchetypeDef
    {
            int hp = 1;
            float radius = 16.0F;
            float mass = 1.0F;
            float move_speed = 0.0F;
            Vec2 hurt_half{14.0F, 14.0F};
            int cost = 1; // difficulty points a wave spends on one of these
            SpriteKey sprite = NO_SPRITE;
            Ref<MoveTag> light_move; // optional: empty name = none
            Ref<MoveTag> heavy_move;
    };

    struct ArchetypeTag
    {
            using Record = ArchetypeDef;
            static constexpr const char* NAME = "archetype";
    };
    using ArchetypeId = Id<ArchetypeTag>;

    std::optional<ArchetypeDef> parseArchetype(RecordReader& reader);

    // Resolves the move refs (needs the combat tables registered in the same catalog)
    void linkArchetypes(IdTable<ArchetypeTag>& archetypes, const LinkContext& context, DataErrors& errors);

    // A fresh enemy at `ground`: ENEMY team, full hp, a present combat block, facing left
    Actor makeEnemy(const ArchetypeDef& def, const Vec2& ground);
} // namespace ns_2f2d
