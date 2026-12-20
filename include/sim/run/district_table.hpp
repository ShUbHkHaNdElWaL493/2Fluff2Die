#pragma once

#include <optional>
#include <vector>

#include "data/catalog.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"
#include "sim/director/arena_table.hpp"
#include "sim/run/room_type_table.hpp"

namespace ns_2f2d
{
    inline constexpr int MAX_LAYERS = 8;
    inline constexpr int MAX_WIDTH = 3;

    // One gang's territory: how big its room graph is and which arena templates its rooms use
    struct DistrictDef
    {
            int layers_min = 3;
            int layers_max = 3;
            int width_min = 1;
            int width_max = 1;
            int clear_bonus = 0; // Cat Neckbands the ledger pays for clearing the whole district
            std::vector<Ref<ArenaTag>> arenas;
    };

    struct DistrictTag
    {
            using Record = DistrictDef;
            static constexpr const char* NAME = "district";
    };
    using DistrictId = Id<DistrictTag>;

    std::optional<DistrictDef> parseDistrict(RecordReader& reader);
    void linkDistricts(IdTable<DistrictTag>& districts, const LinkContext& context, DataErrors& errors);

    // Registers room_types and districts. The combat and director tables must be registered too.
    void registerRunTables(Catalog& catalog);
} // namespace ns_2f2d
