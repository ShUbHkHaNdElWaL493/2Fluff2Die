#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/math.hpp"

namespace ns_2f2d
{
    // Handle to a texture owned by the Renderer; 0 is never valid
    using TextureId = std::uint32_t;
    inline constexpr TextureId INVALID_TEXTURE = 0;

    struct SpriteDraw
    {
            TextureId texture = INVALID_TEXTURE;
            Vec2 position{0.0F, 0.0F};       // world position of the sprite's origin point
            Vec2 size{1.0F, 1.0F};           // world units
            Vec2 origin{0.5F, 0.0F};         // 0..1 within the sprite, (0,0) = bottom-left; default = feet, centered
            Vec4 uv{0.0F, 0.0F, 1.0F, 1.0F}; // u0, v0 (top edge), u1, v1 (bottom edge)
            Vec4 tint{1.0F, 1.0F, 1.0F, 1.0F};
            bool flip_x = false;
            float depth = 0.0F; // ground Z: larger = further away = drawn first. Never altitude.
    };

    // One corner of a sprite quad, in the layout the sprite shader reads
    struct SpriteVertex
    {
            float x = 0.0F;
            float y = 0.0F;
            float u = 0.0F;
            float v = 0.0F;
            float r = 1.0F;
            float g = 1.0F;
            float b = 1.0F;
            float a = 1.0F;
    };

    // Consecutive sprites (in sorted order) that share a texture: one draw call
    struct BatchRange
    {
            TextureId texture = INVALID_TEXTURE;
            std::uint32_t first_sprite = 0;
            std::uint32_t sprite_count = 0;
    };

    /**
     * Collects the sprites of a frame and turns them into vertices ready to upload.
     *
     *     batch.clear();
     *     batch.add(sprite);              // any order
     *     batch.build();                  // sort far-to-near, emit 4 vertices per sprite
     *     batch.vertices(), batch.ranges()
     *
     * Sorting is stable and uses SpriteDraw::depth only (ground Z), so a jumping actor never
     * changes draw order and equal-depth sprites keep the order they were added in.
     * Pure CPU code, no GPU needed.
     */
    class SpriteBatch
    {
        public:

            // Vertices are 16-bit indexed, so a batch holds at most 16384 quads; this stays well below
            static constexpr std::size_t MAX_SPRITES = 8192;
            static constexpr std::size_t VERTICES_PER_SPRITE = 4;
            static constexpr std::size_t INDICES_PER_SPRITE = 6;

            // Beyond MAX_SPRITES the sprite is dropped and one warning is logged per frame
            void add(const SpriteDraw& sprite);
            void clear();

            // Sorts and fills vertices() and ranges(); safe to call more than once
            void build();

            std::size_t size() const;
            std::size_t droppedCount() const;

            const std::vector<SpriteVertex>& vertices() const;
            const std::vector<BatchRange>& ranges() const;

        private:

            std::vector<SpriteDraw> sprites;
            std::vector<SpriteVertex> vertex_data;
            std::vector<BatchRange> batch_ranges;
            std::size_t dropped = 0;
    };
} // namespace ns_2f2d
