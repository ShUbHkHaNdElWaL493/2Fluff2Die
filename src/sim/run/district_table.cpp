#include "sim/run/district_table.hpp"

namespace ns_2f2d
{
    namespace
    {
        void readRange(RecordReader& parent, std::string_view key, std::int64_t lo, std::int64_t hi, int& out_min,
                       int& out_max)
        {
            auto reader = parent.object(key);
            if (!reader) return;
            out_min = static_cast<int>(reader->integer("min", lo, hi));
            out_max = static_cast<int>(reader->integer("max", lo, hi));
            if (out_min > out_max) reader->fail("max", "must not be below min");
            reader->finish();
        }
    } // namespace

    std::optional<DistrictDef> parseDistrict(RecordReader& reader)
    {
        DistrictDef def;
        readRange(reader, "layers", 3, MAX_LAYERS, def.layers_min, def.layers_max);
        readRange(reader, "width", 1, MAX_WIDTH, def.width_min, def.width_max);
        def.clear_bonus = static_cast<int>(reader.integer("clear_bonus", 0, 1000, 0));
        const std::vector<std::string> names = reader.stringArray("arenas");
        if (names.empty()) reader.fail("arenas", "needs at least one arena");
        for (const std::string& name : names)
        {
            Ref<ArenaTag> ref;
            ref.name = name;
            def.arenas.push_back(std::move(ref));
        }
        reader.finish();
        return def;
    }

    void linkDistricts(IdTable<DistrictTag>& districts, const LinkContext& context, DataErrors& errors)
    {
        for (std::size_t i = 0; i < districts.size(); ++i)
        {
            const auto id = districts.idAt(i);
            DistrictDef* def = districts.getMutable(id);
            const DataLocation where = districts.locationOf(id);
            for (std::size_t n = 0; n < def->arenas.size(); ++n)
            {
                context.resolve(def->arenas[n], where, "/arenas/" + std::to_string(n), errors);
            }
        }
    }

    void registerRunTables(Catalog& catalog)
    {
        catalog.addTable<RoomTypeTag>("room_types", parseRoomType, linkRoomTypes);
        catalog.addTable<DistrictTag>("districts", parseDistrict, linkDistricts);
    }
} // namespace ns_2f2d
