#include "sim/director/director.hpp"

#include <algorithm>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    std::size_t composeWave(const WaveDef& wave, const IdTable<ArchetypeTag>& archetypes, Pcg32& rng,
                            std::array<SpawnTicket, MAX_TICKETS>& out)
    {
        std::array<int, MAX_WAVE_ENTRIES> counts{};
        std::array<std::size_t, MAX_WAVE_ENTRIES> options{};
        int remaining = wave.budget;
        std::size_t count = 0;
        const std::size_t entry_count = std::min(wave.entries.size(), MAX_WAVE_ENTRIES);
        while (count < out.size())
        {
            std::size_t option_count = 0;
            for (std::size_t i = 0; i < entry_count; ++i)
            {
                const ArchetypeDef* def = archetypes.get(wave.entries[i].archetype.id);
                if (def != nullptr && def->cost <= remaining && counts[i] < wave.entries[i].max)
                    options[option_count++] = i;
            }
            if (option_count == 0) break;
            const std::size_t pick = options[rng.index(option_count)];
            const ArchetypeDef* def = archetypes.get(wave.entries[pick].archetype.id);
            remaining -= def->cost;
            ++counts[pick];

            SpawnTicket& ticket = out[count++];
            ticket.archetype = wave.entries[pick].archetype.id;
            ticket.spawn_point = wave.spawn_points.empty() ? 0 : wave.spawn_points[rng.index(wave.spawn_points.size())];
            ticket.delay =
                wave.delay_min >= wave.delay_max ? wave.delay_min : rng.range(wave.delay_min, wave.delay_max);
        }
        if (count == out.size() && remaining > 0) LOG_WARN("Director: wave hit the ticket limit; budget left over");
        return count;
    }

    namespace
    {
        const ArenaDef* arenaOf(const Director& director, const DirectorTables& tables)
        {
            return tables.arenas.get(director.arena);
        }

        int countLiveEnemies(const World& world)
        {
            int live = 0;
            world.forEachActor(
                [&live](ActorHandle, const Actor& actor)
                {
                    if (actor.team == Team::ENEMY && actor.combat.present && actor.combat.hp > 0) ++live;
                });
            return live;
        }

        bool triggerFired(const World& world, const EncounterDef& encounter, const Director& director, int live)
        {
            switch (encounter.trigger.type)
            {
                case TriggerType::X:
                {
                    const Actor* player = world.get(world.player);
                    return player != nullptr && player->ground.x >= encounter.x;
                }
                case TriggerType::TIMER: return director.phase_ticks >= encounter.trigger.value;
                case TriggerType::ENEMIES_LEFT: return live <= encounter.trigger.value;
                case TriggerType::EVENT:
                    for (const TriggerFired& event : world.events.triggers)
                    {
                        if (static_cast<int>(event.id) == encounter.trigger.value) return true;
                    }
                    return false;
            }
            return false;
        }

        void beginWave(World& world, Director& director, const DirectorTables& tables, const EncounterDef& encounter)
        {
            director.phase = DirectorPhase::FIGHTING;
            director.ticket_count =
                composeWave(encounter.waves[director.wave], tables.archetypes, world.rng, director.tickets);
            world.events.waves_started.push(
                WaveStarted{static_cast<std::uint32_t>(director.cursor), static_cast<std::uint32_t>(director.wave)});
        }

        void finishEncounter(World& world, Director& director, const ArenaDef& arena)
        {
            world.bounds.min.x = arena.bounds_min.x;
            world.bounds.max.x = arena.bounds_max.x;
            director.gates_closed = false;
            director.camera_lock.active = false;
            world.events.encounters_cleared.push(EncounterCleared{static_cast<std::uint32_t>(director.cursor)});
            ++director.cursor;
            director.phase_ticks = 0;
            if (director.cursor >= arena.encounters.size())
            {
                director.phase = DirectorPhase::DONE;
                world.events.arenas_cleared.push(ArenaCleared{});
            }
            else
            {
                director.phase = DirectorPhase::WAITING;
            }
        }

        void drainTickets(World& world, Director& director, const DirectorTables& tables,
                          const DirectorSettings& settings, const ArenaDef& arena, int live)
        {
            int spawned = 0;
            std::size_t kept = 0;
            bool blocked = false;
            for (std::size_t i = 0; i < director.ticket_count; ++i)
            {
                SpawnTicket ticket = director.tickets[i];
                if (!blocked && ticket.delay <= 0 && spawned < settings.spawn_cap_per_tick && live < settings.live_cap)
                {
                    const ArchetypeDef* def = tables.archetypes.get(ticket.archetype);
                    const std::size_t point = static_cast<std::size_t>(ticket.spawn_point);
                    if (def != nullptr && point < arena.spawn_points.size())
                    {
                        if (world.spawn(makeEnemy(*def, arena.spawn_points[point])).valid())
                        {
                            ++spawned;
                            ++live;
                            continue; // spawned: the ticket is used up
                        }
                        blocked = true; // the actor pool is full: everything waits
                    }
                    else
                    {
                        continue; // a ticket that cannot be built is dropped
                    }
                }
                if (ticket.delay > 0) --ticket.delay;
                director.tickets[kept++] = ticket;
            }
            director.ticket_count = kept;
        }
    } // namespace

    void startArena(World& world, Director& director, const DirectorTables& tables, ArenaId arena)
    {
        director = Director{};
        director.arena = arena;
        const ArenaDef* def = tables.arenas.get(arena);
        if (def == nullptr) return;
        world.bounds = {def->bounds_min, def->bounds_max};
        director.phase = def->encounters.empty() ? DirectorPhase::DONE : DirectorPhase::WAITING;
    }

    void updateDirector(World& world, Director& director, const DirectorTables& tables,
                        const DirectorSettings& settings)
    {
        for (const Defeated& event : world.events.defeated)
        {
            const Actor* actor = world.get(event.actor);
            if (actor != nullptr && actor->team == Team::ENEMY) world.despawn(event.actor);
        }

        const ArenaDef* arena = arenaOf(director, tables);
        if (arena == nullptr || director.phase == DirectorPhase::DONE) return;
        const EncounterDef& encounter = arena->encounters[director.cursor];
        const int live = countLiveEnemies(world);

        switch (director.phase)
        {
            case DirectorPhase::WAITING:
                ++director.phase_ticks;
                if (triggerFired(world, encounter, director, live))
                {
                    world.bounds.min.x = encounter.lock_min_x;
                    world.bounds.max.x = encounter.lock_max_x;
                    director.gates_closed = true;
                    director.camera_lock = {true, encounter.lock_min_x, encounter.lock_max_x};
                    director.wave = 0;
                    world.events.encounters_started.push(EncounterStarted{static_cast<std::uint32_t>(director.cursor)});
                    beginWave(world, director, tables, encounter);
                }
                break;
            case DirectorPhase::FIGHTING:
                if (director.ticket_count == 0 && live == 0)
                {
                    const int breather = encounter.waves[director.wave].breather;
                    if (director.wave + 1 >= encounter.waves.size())
                    {
                        finishEncounter(world, director, *arena);
                    }
                    else if (breather <= 0)
                    {
                        ++director.wave;
                        beginWave(world, director, tables, encounter);
                    }
                    else
                    {
                        director.phase = DirectorPhase::BREATHER;
                        director.phase_ticks = breather;
                    }
                }
                break;
            case DirectorPhase::BREATHER:
                if (--director.phase_ticks <= 0)
                {
                    ++director.wave;
                    beginWave(world, director, tables, encounter);
                }
                break;
            case DirectorPhase::DONE: break;
        }

        if (director.phase == DirectorPhase::FIGHTING)
        {
            drainTickets(world, director, tables, settings, *arena, live);
        }
    }
} // namespace ns_2f2d
