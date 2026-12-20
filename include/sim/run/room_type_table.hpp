#pragma once

#include <optional>
#include <string>

#include "data/catalog.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"

namespace ns_2f2d
{
    // What a room does (ARCHITECTURE 4.2 "room modes"). Room types are data; the mode picks the systems that run.
    enum class RoomMode : std::uint8_t
    {
        STANDARD_ARENA,
        MINI_BOSS,
        DUEL,
        MARKET,
        ROOST
    };

    struct RoomTypeDef
    {
            RoomMode mode = RoomMode::STANDARD_ARENA;
            int weight = 0;        // chance of being picked for a random slot; 0 = only placed by a rule
            int max_per_layer = 3; // most rooms of this type in one layer
            int neckbands = 0;     // Cat Neckbands the ledger pays for clearing a room of this type
            std::string reward;    // preview label for the routing marker ("scraps", "heal", ...)
    };

    struct RoomTypeTag
    {
            using Record = RoomTypeDef;
            static constexpr const char* NAME = "room type";
    };
    using RoomTypeId = Id<RoomTypeTag>;

    std::optional<RoomTypeDef> parseRoomType(RecordReader& reader);

    // The generator needs a Standard (weight above 0), a Market and a Duel type
    void linkRoomTypes(IdTable<RoomTypeTag>& types, const LinkContext& context, DataErrors& errors);

    // First type with the given mode, or an invalid id
    RoomTypeId findRoomTypeByMode(const IdTable<RoomTypeTag>& types, RoomMode mode);
} // namespace ns_2f2d
