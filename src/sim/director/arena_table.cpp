#include "sim/director/arena_table.hpp"

#include <algorithm>
#include <map>

#include "sim/director/parse_helpers.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr double MAX_COORD = 100000.0;
        constexpr std::int64_t MAX_TICKS = 100000;

        bool inside(const Vec2& p, const ArenaDef& arena)
        {
            return p.x >= arena.bounds_min.x && p.x <= arena.bounds_max.x && p.y >= arena.bounds_min.y &&
                   p.y <= arena.bounds_max.y;
        }

        using SpawnNames = std::map<std::string, int>;

        void parseWave(RecordReader& reader, const SpawnNames& spawn_names, WaveDef& wave)
        {
            wave.budget = static_cast<int>(reader.integer("budget", 1, 1000));
            wave.breather = static_cast<int>(reader.integer("breather", 0, MAX_TICKS, 0));

            std::vector<RecordReader> entries = reader.objectArray("entries");
            if (entries.empty()) reader.fail("entries", "needs at least one entry");
            if (entries.size() > MAX_WAVE_ENTRIES) reader.fail("entries", "too many entries (at most 16)");
            for (RecordReader& entry_reader : entries)
            {
                WaveEntry entry;
                entry.archetype.name = entry_reader.string("archetype");
                entry.max = static_cast<int>(entry_reader.integer("max", 1, 64, 64));
                entry_reader.finish();
                wave.entries.push_back(std::move(entry));
            }

            const std::vector<std::string> names = reader.stringArray("spawn_points");
            if (names.empty()) reader.fail("spawn_points", "needs at least one spawn point");
            for (const std::string& name : names)
            {
                const auto it = spawn_names.find(name);
                if (it == spawn_names.end())
                    reader.fail("spawn_points", "unknown spawn point '" + name + "'");
                else
                    wave.spawn_points.push_back(it->second);
            }

            if (auto delay = reader.object("delay", false))
            {
                wave.delay_min = static_cast<int>(delay->integer("min", 0, MAX_TICKS));
                wave.delay_max = static_cast<int>(delay->integer("max", 0, MAX_TICKS));
                if (wave.delay_min > wave.delay_max) delay->fail("max", "must not be below min");
                delay->finish();
            }
            reader.finish();
        }

        void parseTrigger(RecordReader& reader, TriggerDef& trigger)
        {
            auto t = reader.object("trigger");
            if (!t) return;
            const std::string type = t->string("type");
            if (type == "x")
            {
                trigger.type = TriggerType::X;
            }
            else if (type == "timer")
            {
                trigger.type = TriggerType::TIMER;
                trigger.value = static_cast<int>(t->integer("ticks", 1, MAX_TICKS));
            }
            else if (type == "enemies_left")
            {
                trigger.type = TriggerType::ENEMIES_LEFT;
                trigger.value = static_cast<int>(t->integer("count", 0, 64));
            }
            else if (type == "event")
            {
                trigger.type = TriggerType::EVENT;
                trigger.value = static_cast<int>(t->integer("id", 0, 1000000));
            }
            else
            {
                t->fail("type", "unknown trigger type '" + type + "' (use x, timer, enemies_left or event)");
            }
            t->finish();
        }

        void parseEncounter(RecordReader& reader, const ArenaDef& arena, const SpawnNames& spawn_names,
                            float previous_x, EncounterDef& encounter)
        {
            encounter.x = static_cast<float>(reader.number("x", -MAX_COORD, MAX_COORD));
            if (encounter.x < previous_x) reader.fail("x", "encounters must be sorted by x");
            parseTrigger(reader, encounter.trigger);

            if (auto lock = reader.object("lock"))
            {
                encounter.lock_min_x = static_cast<float>(lock->number("min_x", -MAX_COORD, MAX_COORD));
                encounter.lock_max_x = static_cast<float>(lock->number("max_x", -MAX_COORD, MAX_COORD));
                if (encounter.lock_min_x >= encounter.lock_max_x) lock->fail("max_x", "must be above min_x");
                if (encounter.lock_min_x < arena.bounds_min.x) lock->fail("min_x", "outside the arena bounds");
                if (encounter.lock_max_x > arena.bounds_max.x) lock->fail("max_x", "outside the arena bounds");
                lock->finish();
            }

            std::vector<RecordReader> waves = reader.objectArray("waves");
            if (waves.empty()) reader.fail("waves", "needs at least one wave");
            for (RecordReader& wave_reader : waves)
            {
                WaveDef wave;
                parseWave(wave_reader, spawn_names, wave);
                encounter.waves.push_back(std::move(wave));
            }
            reader.finish();
        }
    } // namespace

    std::optional<ArenaDef> parseArena(RecordReader& reader)
    {
        ArenaDef arena;
        if (auto bounds = reader.object("bounds"))
        {
            arena.bounds_min = readGroundPoint(*bounds, "min", -MAX_COORD, MAX_COORD);
            arena.bounds_max = readGroundPoint(*bounds, "max", -MAX_COORD, MAX_COORD);
            bounds->finish();
            if (!(arena.bounds_min.x < arena.bounds_max.x && arena.bounds_min.y < arena.bounds_max.y))
                reader.fail("bounds", "min must be below max on both axes");
        }
        arena.player_start = readGroundPoint(reader, "player_start", -MAX_COORD, MAX_COORD);
        if (!inside(arena.player_start, arena)) reader.fail("player_start", "outside the arena bounds");

        SpawnNames spawn_names;
        std::vector<RecordReader> points = reader.objectArray("spawn_points");
        if (points.empty()) reader.fail("spawn_points", "needs at least one spawn point");
        for (RecordReader& point_reader : points)
        {
            const std::string name = point_reader.string("name");
            Vec2 point;
            point.x = static_cast<float>(point_reader.number("x", -MAX_COORD, MAX_COORD));
            point.y = static_cast<float>(point_reader.number("z", -MAX_COORD, MAX_COORD));
            point_reader.finish();
            if (!inside(point, arena)) point_reader.fail("x", "spawn point outside the arena bounds");
            if (!spawn_names.emplace(name, static_cast<int>(arena.spawn_points.size())).second)
                point_reader.fail("name", "spawn point '" + name + "' defined twice");
            arena.spawn_points.push_back(point);
        }

        std::vector<RecordReader> encounters = reader.objectArray("encounters");
        if (encounters.empty()) reader.fail("encounters", "needs at least one encounter");
        float previous_x = -MAX_COORD;
        for (RecordReader& encounter_reader : encounters)
        {
            EncounterDef encounter;
            parseEncounter(encounter_reader, arena, spawn_names, previous_x, encounter);
            previous_x = encounter.x;
            arena.encounters.push_back(std::move(encounter));
        }
        reader.finish();
        return arena;
    }

    void linkArenas(IdTable<ArenaTag>& arenas, const LinkContext& context, DataErrors& errors)
    {
        const IdTable<ArchetypeTag>& archetypes = context.table<ArchetypeTag>();
        for (std::size_t i = 0; i < arenas.size(); ++i)
        {
            const auto id = arenas.idAt(i);
            ArenaDef* arena = arenas.getMutable(id);
            const DataLocation where = arenas.locationOf(id);
            for (std::size_t e = 0; e < arena->encounters.size(); ++e)
            {
                for (std::size_t w = 0; w < arena->encounters[e].waves.size(); ++w)
                {
                    WaveDef& wave = arena->encounters[e].waves[w];
                    const std::string wave_path = "/encounters/" + std::to_string(e) + "/waves/" + std::to_string(w);
                    int cheapest = 0;
                    bool all_found = true;
                    for (std::size_t n = 0; n < wave.entries.size(); ++n)
                    {
                        WaveEntry& entry = wave.entries[n];
                        context.resolve(entry.archetype, where,
                                        wave_path + "/entries/" + std::to_string(n) + "/archetype", errors);
                        const ArchetypeDef* def = archetypes.get(entry.archetype.id);
                        if (def == nullptr)
                        {
                            all_found = false;
                            continue;
                        }
                        cheapest = cheapest == 0 ? def->cost : std::min(cheapest, def->cost);
                    }
                    if (all_found && !wave.entries.empty() && wave.budget < cheapest)
                    {
                        errors.add(where.file, where.field + wave_path + "/budget",
                                   "budget " + std::to_string(wave.budget) +
                                       " cannot afford any entry (cheapest costs " + std::to_string(cheapest) + ")");
                    }
                }
            }
        }
    }

    void registerDirectorTables(Catalog& catalog)
    {
        catalog.addTable<ArchetypeTag>("archetypes", parseArchetype, linkArchetypes);
        catalog.addTable<ArenaTag>("arenas", parseArena, linkArenas);
    }
} // namespace ns_2f2d
