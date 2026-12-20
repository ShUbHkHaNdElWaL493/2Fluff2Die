#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/math.hpp"
#include "data/catalog.hpp"
#include "data/id_table.hpp"
#include "data/record_reader.hpp"
#include "sim/director/archetype_table.hpp"

namespace ns_2f2d
{
    enum class TriggerType : std::uint8_t
    {
        X,            // the player's x reached the encounter's x
        TIMER,        // `value` ticks since this encounter became the next one
        ENEMIES_LEFT, // at most `value` live enemies
        EVENT         // a TriggerFired event with id `value`
    };

    struct TriggerDef
    {
            TriggerType type = TriggerType::X;
            int value = 0;
    };

    struct WaveEntry
    {
            Ref<ArchetypeTag> archetype;
            int max = 64; // per-type cap within the wave
    };

    struct WaveDef
    {
            int budget = 1; // difficulty points
            std::vector<WaveEntry> entries;
            std::vector<int> spawn_points; // indices into ArenaDef::spawn_points
            int delay_min = 0;             // ticks after the wave starts, per ticket
            int delay_max = 0;
            int breather = 0; // ticks between this wave's clear and the next wave
    };

    struct EncounterDef
    {
            float x = 0.0F; // sort key; also the threshold of an X trigger
            TriggerDef trigger;
            float lock_min_x = 0.0F; // the player and camera stay in this x range while it runs
            float lock_max_x = 0.0F;
            std::vector<WaveDef> waves;
    };

    // The lists inside an arena are small and fixed at load; the Director indexes into them
    inline constexpr std::size_t MAX_WAVE_ENTRIES = 16;

    struct ArenaDef
    {
            Vec2 bounds_min{0.0F, 0.0F};
            Vec2 bounds_max{0.0F, 0.0F};
            Vec2 player_start{0.0F, 0.0F};
            std::vector<Vec2> spawn_points;
            std::vector<EncounterDef> encounters; // sorted by x
    };

    struct ArenaTag
    {
            using Record = ArenaDef;
            static constexpr const char* NAME = "arena";
    };
    using ArenaId = Id<ArenaTag>;

    std::optional<ArenaDef> parseArena(RecordReader& reader);

    // Resolves archetype refs and checks every wave's budget can afford one of its entries
    void linkArenas(IdTable<ArenaTag>& arenas, const LinkContext& context, DataErrors& errors);

    // Registers the archetypes and arenas folders. The combat tables must be registered too.
    void registerDirectorTables(Catalog& catalog);
} // namespace ns_2f2d
