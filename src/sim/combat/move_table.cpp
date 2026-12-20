#include "sim/combat/move_table.hpp"

#include <string>

namespace ns_2f2d
{
    namespace
    {
        constexpr std::int64_t MAX_FRAMES = 600;
        constexpr std::int64_t MAX_DAMAGE = 100000;
        constexpr double MAX_EXTENT = 2000.0;
        constexpr double MAX_KNOCKBACK = 5000.0;

        Vec2 readVec2(RecordReader& parent, std::string_view key, double min, double max, bool required, Vec2 fallback)
        {
            auto reader = parent.object(key, required);
            if (!reader) return fallback;
            Vec2 result;
            result.x =
                static_cast<float>(required ? reader->number("x", min, max) : reader->number("x", min, max, 0.0));
            result.y =
                static_cast<float>(required ? reader->number("z", min, max) : reader->number("z", min, max, 0.0));
            reader->finish();
            return result;
        }

        // {"first": a, "last": b}, both within [lo, hi] and ordered
        std::optional<FrameRange> readRange(RecordReader& reader, int lo, int hi)
        {
            FrameRange range;
            range.first = static_cast<int>(reader.integer("first", lo, hi));
            range.last = static_cast<int>(reader.integer("last", lo, hi));
            if (range.first > range.last)
            {
                reader.fail("last", "must not be before first");
                return std::nullopt;
            }
            return range;
        }

        BandMask readBands(RecordReader& reader)
        {
            BandMask mask = 0;
            const std::vector<std::string> names = reader.stringArray("bands");
            if (names.empty())
            {
                reader.fail("bands", "needs at least one band");
                return 0;
            }
            for (const std::string& name : names)
            {
                HeightBand band = HeightBand::GROUND;
                if (name == "ground")
                    band = HeightBand::GROUND;
                else if (name == "low_air")
                    band = HeightBand::LOW_AIR;
                else if (name == "high_air")
                    band = HeightBand::HIGH_AIR;
                else
                {
                    reader.fail("bands", "unknown band '" + name + "' (use ground, low_air or high_air)");
                    continue;
                }
                if ((mask & bandBit(band)) != 0) reader.fail("bands", "band '" + name + "' listed twice");
                mask = static_cast<BandMask>(mask | bandBit(band));
            }
            return mask;
        }
    } // namespace

    std::optional<MoveDef> parseMove(RecordReader& reader)
    {
        MoveDef move;
        move.startup = static_cast<int>(reader.integer("startup", 1, MAX_FRAMES));
        move.active = static_cast<int>(reader.integer("active", 1, MAX_FRAMES));
        move.recovery = static_cast<int>(reader.integer("recovery", 1, MAX_FRAMES));
        move.damage = static_cast<int>(reader.integer("damage", 0, MAX_DAMAGE));
        move.hitstun = static_cast<int>(reader.integer("hitstun", 0, MAX_FRAMES));
        move.hitstop_attacker = static_cast<int>(reader.integer("hitstop_attacker", 0, MAX_FRAMES, 0));
        move.hitstop_defender = static_cast<int>(reader.integer("hitstop_defender", 0, MAX_FRAMES, 0));
        move.knockback = readVec2(reader, "knockback", -MAX_KNOCKBACK, MAX_KNOCKBACK, false, {0.0F, 0.0F});

        const FrameRange active = move.activeFrames();
        const int total = move.totalFrames();

        std::vector<RecordReader> boxes = reader.objectArray("hitboxes");
        if (boxes.empty()) reader.fail("hitboxes", "needs at least one hitbox");
        if (boxes.size() > MAX_HITBOXES_PER_MOVE) reader.fail("hitboxes", "too many hitboxes (at most 8)");
        for (RecordReader& box_reader : boxes)
        {
            Hitbox box;
            if (auto frames = readRange(box_reader, active.first, active.last)) box.frames = *frames;
            box.offset = readVec2(box_reader, "offset", -MAX_EXTENT, MAX_EXTENT, true, {0.0F, 0.0F});
            box.half = readVec2(box_reader, "half", 0.01, MAX_EXTENT, true, {1.0F, 1.0F});
            box.bands = readBands(box_reader);
            box_reader.finish();
            move.hitboxes.push_back(box);
        }

        if (auto armor = reader.object("armor", false))
        {
            if (auto range = readRange(*armor, 0, total - 1)) move.armor_frames = *range;
            move.armor_hits = static_cast<int>(armor->integer("hits", 1, 100));
            armor->finish();
            move.has_armor = true;
        }
        if (auto invuln = reader.object("invuln", false))
        {
            if (auto range = readRange(*invuln, 0, total - 1)) move.invuln_frames = *range;
            invuln->finish();
            move.has_invuln = true;
        }

        reader.finish();
        return move;
    }

    void registerCombatTables(Catalog& catalog)
    {
        catalog.addTable<MoveTag>("moves", parseMove);
    }
} // namespace ns_2f2d
