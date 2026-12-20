#include "render/sprite_batch.hpp"

#include <algorithm>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    void SpriteBatch::add(const SpriteDraw& sprite)
    {
        if (sprites.size() >= MAX_SPRITES)
        {
            if (dropped == 0)
            {
                LOG_WARN("SpriteBatch is full (" << MAX_SPRITES << " sprites); dropping the rest of this frame");
            }
            ++dropped;
            return;
        }
        sprites.push_back(sprite);
    }

    void SpriteBatch::clear()
    {
        sprites.clear();
        vertex_data.clear();
        batch_ranges.clear();
        dropped = 0;
    }

    void SpriteBatch::build()
    {
        vertex_data.clear();
        batch_ranges.clear();

        // Far (large depth) first; stable so equal depths keep submission order
        std::stable_sort(sprites.begin(), sprites.end(),
                         [](const SpriteDraw& a, const SpriteDraw& b) { return a.depth > b.depth; });

        vertex_data.reserve(sprites.size() * VERTICES_PER_SPRITE);
        for (const SpriteDraw& sprite : sprites)
        {
            const float left = sprite.position.x - (sprite.origin.x * sprite.size.x);
            const float bottom = sprite.position.y - (sprite.origin.y * sprite.size.y);
            const float right = left + sprite.size.x;
            const float top = bottom + sprite.size.y;

            const float u_left = sprite.flip_x ? sprite.uv.z : sprite.uv.x;
            const float u_right = sprite.flip_x ? sprite.uv.x : sprite.uv.z;
            const float v_top = sprite.uv.y;
            const float v_bottom = sprite.uv.w;

            const Vec4& c = sprite.tint;
            // Bottom-left, bottom-right, top-right, top-left
            vertex_data.push_back({left, bottom, u_left, v_bottom, c.r, c.g, c.b, c.a});
            vertex_data.push_back({right, bottom, u_right, v_bottom, c.r, c.g, c.b, c.a});
            vertex_data.push_back({right, top, u_right, v_top, c.r, c.g, c.b, c.a});
            vertex_data.push_back({left, top, u_left, v_top, c.r, c.g, c.b, c.a});

            const auto index = static_cast<std::uint32_t>(vertex_data.size() / VERTICES_PER_SPRITE) - 1;
            if (!batch_ranges.empty() && batch_ranges.back().texture == sprite.texture)
            {
                ++batch_ranges.back().sprite_count;
            }
            else
            {
                batch_ranges.push_back({sprite.texture, index, 1});
            }
        }
    }

    std::size_t SpriteBatch::size() const
    {
        return sprites.size();
    }

    std::size_t SpriteBatch::droppedCount() const
    {
        return dropped;
    }

    const std::vector<SpriteVertex>& SpriteBatch::vertices() const
    {
        return vertex_data;
    }

    const std::vector<BatchRange>& SpriteBatch::ranges() const
    {
        return batch_ranges;
    }
} // namespace ns_2f2d
