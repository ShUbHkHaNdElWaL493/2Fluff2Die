#include "sim/run/room_type_table.hpp"

namespace ns_2f2d
{
    std::optional<RoomTypeDef> parseRoomType(RecordReader& reader)
    {
        RoomTypeDef def;
        const std::string mode = reader.string("mode");
        if (mode == "standard_arena")
            def.mode = RoomMode::STANDARD_ARENA;
        else if (mode == "mini_boss")
            def.mode = RoomMode::MINI_BOSS;
        else if (mode == "duel")
            def.mode = RoomMode::DUEL;
        else if (mode == "market")
            def.mode = RoomMode::MARKET;
        else if (mode == "roost")
            def.mode = RoomMode::ROOST;
        else
            reader.fail("mode", "unknown mode '" + mode + "' (use standard_arena, mini_boss, duel, market or roost)");
        def.weight = static_cast<int>(reader.integer("weight", 0, 1000));
        def.max_per_layer = static_cast<int>(reader.integer("max_per_layer", 1, 3, 3));
        def.neckbands = static_cast<int>(reader.integer("neckbands", 0, 1000, 0));
        def.reward = reader.string("reward", "");
        reader.finish();
        return def;
    }

    RoomTypeId findRoomTypeByMode(const IdTable<RoomTypeTag>& types, RoomMode mode)
    {
        for (std::size_t i = 0; i < types.size(); ++i)
        {
            const RoomTypeId id = types.idAt(i);
            if (types.get(id)->mode == mode) return id;
        }
        return RoomTypeId{};
    }

    void linkRoomTypes(IdTable<RoomTypeTag>& types, const LinkContext&, DataErrors& errors)
    {
        const std::string file = types.empty() ? "room_types" : types.locationOf(types.idAt(0)).file;
        const auto need = [&](RoomMode mode, const char* name)
        {
            if (!findRoomTypeByMode(types, mode).valid())
                errors.add(file, "",
                           std::string("no room type with mode ") + name + " (the district generator needs one)");
        };
        need(RoomMode::MARKET, "market");
        need(RoomMode::DUEL, "duel");
        const RoomTypeId standard = findRoomTypeByMode(types, RoomMode::STANDARD_ARENA);
        if (!standard.valid())
            errors.add(file, "", "no room type with mode standard_arena (the district generator needs one)");
        else if (types.get(standard)->weight <= 0)
            errors.add(file, types.locationOf(standard).field + "/weight", "the standard_arena weight must be above 0");
    }
} // namespace ns_2f2d
