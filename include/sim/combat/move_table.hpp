#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "core/math.hpp"
#include "data/catalog.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"
#include "sim/world/actor.hpp"

namespace ns_2f2d
{
    // Which height bands a hitbox can hit (ARCHITECTURE 2.1 rule 3): one bit per HeightBand
    using BandMask = std::uint8_t;

    constexpr BandMask bandBit(HeightBand band)
    {
        return static_cast<BandMask>(1U << static_cast<unsigned>(band));
    }

    // Inclusive range of move frames
    struct FrameRange
    {
            int first = 0;
            int last = 0;

            constexpr bool contains(int frame) const
            {
                return frame >= first && frame <= last;
            }
    };

    // A box on the ground plane, relative to its owner (x mirrored by facing), live for some frames
    struct Hitbox
    {
            FrameRange frames;
            Vec2 offset{0.0F, 0.0F}; // x along the owner's facing, z across the lane
            Vec2 half{16.0F, 16.0F}; // half extents: x width, z thickness
            BandMask bands = 0;
    };

    inline constexpr std::size_t MAX_HITBOXES_PER_MOVE = 8;

    /**
     * One frame-counted move (ARCHITECTURE 3.3). Frames are indices from 0: startup comes
     * first, then the active frames, then recovery. Immutable once loaded.
     */
    struct MoveDef
    {
            int startup = 1;
            int active = 1;
            int recovery = 1;

            int damage = 0;
            int hitstun = 0;          // ticks the defender is stunned
            int hitstop_attacker = 0; // ticks both sides freeze, per side
            int hitstop_defender = 0;
            Vec2 knockback{0.0F, 0.0F}; // x along the attacker's facing, z across the lane; ground units/s

            std::vector<Hitbox> hitboxes;

            // Hyper-armor and invulnerability are separate things (ARCHITECTURE 3.4)
            bool has_armor = false;
            FrameRange armor_frames;
            int armor_hits = 0;
            bool has_invuln = false;
            FrameRange invuln_frames;

            int totalFrames() const
            {
                return startup + active + recovery;
            }

            FrameRange activeFrames() const
            {
                return {startup, startup + active - 1};
            }

            bool armoredAt(int frame) const
            {
                return has_armor && armor_frames.contains(frame);
            }

            bool invulnerableAt(int frame) const
            {
                return has_invuln && invuln_frames.contains(frame);
            }
    };

    struct MoveTag
    {
            using Record = MoveDef;
            static constexpr const char* NAME = "move";
    };

    // Reads one move record and checks everything the sim relies on (see tests); nullopt after reporting
    std::optional<MoveDef> parseMove(RecordReader& reader);

    // Adds the combat tables (today: data/moves) to the catalog
    void registerCombatTables(Catalog& catalog);
} // namespace ns_2f2d
