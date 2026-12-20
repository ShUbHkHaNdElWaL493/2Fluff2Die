#include "sim/director/archetype_table.hpp"

#include "sim/director/parse_helpers.hpp"

namespace ns_2f2d
{
    std::optional<ArchetypeDef> parseArchetype(RecordReader& reader)
    {
        ArchetypeDef def;
        def.hp = static_cast<int>(reader.integer("hp", 1, 100000));
        def.radius = static_cast<float>(reader.number("radius", 1.0, 500.0));
        def.mass = static_cast<float>(reader.number("mass", 0.0, 1000.0, 1.0));
        def.move_speed = static_cast<float>(reader.number("move_speed", 0.0, 2000.0, 0.0));
        if (auto hurt = reader.object("hurt", false))
        {
            def.hurt_half.x = static_cast<float>(hurt->number("x", 1.0, 500.0));
            def.hurt_half.y = static_cast<float>(hurt->number("z", 1.0, 500.0));
            hurt->finish();
        }
        def.cost = static_cast<int>(reader.integer("cost", 1, 1000));
        def.sprite = static_cast<SpriteKey>(reader.integer("sprite", 0, 1000000));
        def.light_move.name = reader.string("light_move", "");
        def.heavy_move.name = reader.string("heavy_move", "");
        reader.finish();
        return def;
    }

    void linkArchetypes(IdTable<ArchetypeTag>& archetypes, const LinkContext& context, DataErrors& errors)
    {
        for (std::size_t i = 0; i < archetypes.size(); ++i)
        {
            const auto id = archetypes.idAt(i);
            ArchetypeDef* def = archetypes.getMutable(id);
            const DataLocation where = archetypes.locationOf(id);
            if (!def->light_move.name.empty()) context.resolve(def->light_move, where, "/light_move", errors);
            if (!def->heavy_move.name.empty()) context.resolve(def->heavy_move, where, "/heavy_move", errors);
        }
    }

    Actor makeEnemy(const ArchetypeDef& def, const Vec2& ground)
    {
        Actor enemy;
        enemy.team = Team::ENEMY;
        enemy.sprite = def.sprite;
        enemy.ground = ground;
        enemy.facing = Facing::LEFT;
        enemy.radius = def.radius;
        enemy.mass = def.mass;
        enemy.move_speed = def.move_speed;
        enemy.combat.present = true;
        enemy.combat.hp = def.hp;
        enemy.combat.max_hp = def.hp;
        enemy.combat.hurt_half = def.hurt_half;
        enemy.combat.light_move = def.light_move.id;
        enemy.combat.heavy_move = def.heavy_move.id;
        return enemy;
    }
} // namespace ns_2f2d
