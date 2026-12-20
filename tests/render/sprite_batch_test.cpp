#include <gtest/gtest.h>

#include "render/sprite_batch.hpp"

using ns_2f2d::BatchRange;
using ns_2f2d::SpriteBatch;
using ns_2f2d::SpriteDraw;
using ns_2f2d::SpriteVertex;
using ns_2f2d::TextureId;

namespace
{
    SpriteDraw spriteAt(float x, float depth, TextureId texture = 1)
    {
        SpriteDraw sprite;
        sprite.texture = texture;
        sprite.position = {x, 0.0F};
        sprite.depth = depth;
        return sprite;
    }

    // The sprite a quad belongs to, identified by its position (each test uses distinct x values)
    float quadX(const SpriteBatch& batch, std::size_t sprite_index)
    {
        // Origin default is bottom-center and size 1, so the quad's x range is [x - 0.5, x + 0.5]
        const SpriteVertex& bottom_left = batch.vertices()[sprite_index * SpriteBatch::VERTICES_PER_SPRITE];
        return bottom_left.x + 0.5F;
    }
} // namespace

TEST(SpriteBatchTest, EmptyBatchBuildsNothing)
{
    SpriteBatch batch;
    batch.build();
    EXPECT_EQ(batch.size(), 0U);
    EXPECT_TRUE(batch.vertices().empty());
    EXPECT_TRUE(batch.ranges().empty());
}

TEST(SpriteBatchTest, SortsFarSpritesFirst)
{
    SpriteBatch batch;
    batch.add(spriteAt(1.0F, 0.0F));  // nearest
    batch.add(spriteAt(2.0F, 90.0F)); // farthest
    batch.add(spriteAt(3.0F, 40.0F));
    batch.build();

    ASSERT_EQ(batch.vertices().size(), 3 * SpriteBatch::VERTICES_PER_SPRITE);
    EXPECT_FLOAT_EQ(quadX(batch, 0), 2.0F);
    EXPECT_FLOAT_EQ(quadX(batch, 1), 3.0F);
    EXPECT_FLOAT_EQ(quadX(batch, 2), 1.0F);
}

TEST(SpriteBatchTest, EqualDepthKeepsSubmissionOrder)
{
    SpriteBatch batch;
    for (int i = 0; i < 6; ++i)
    {
        batch.add(spriteAt(static_cast<float>(i), 5.0F));
    }
    batch.build();

    for (std::size_t i = 0; i < 6; ++i)
    {
        EXPECT_FLOAT_EQ(quadX(batch, i), static_cast<float>(i));
    }
}

TEST(SpriteBatchTest, BuildingTwiceGivesTheSameResult)
{
    SpriteBatch batch;
    batch.add(spriteAt(1.0F, 3.0F));
    batch.add(spriteAt(2.0F, 8.0F));
    batch.build();
    const std::vector<SpriteVertex> first = batch.vertices();
    batch.build();

    ASSERT_EQ(batch.vertices().size(), first.size());
    for (std::size_t i = 0; i < first.size(); ++i)
    {
        EXPECT_FLOAT_EQ(batch.vertices()[i].x, first[i].x);
    }
    EXPECT_EQ(batch.ranges().size(), 1U);
}

TEST(SpriteBatchTest, AltitudeNeverChangesDrawOrder)
{
    SpriteBatch batch;
    SpriteDraw jumper = spriteAt(1.0F, 10.0F); // in front of the other sprite...
    jumper.position.y = 500.0F;                // ...and high in the air (position.y includes the height)
    batch.add(jumper);
    batch.add(spriteAt(2.0F, 20.0F));
    batch.build();

    EXPECT_FLOAT_EQ(quadX(batch, 0), 2.0F); // the farther one is still drawn first
    EXPECT_FLOAT_EQ(quadX(batch, 1), 1.0F);
}

TEST(SpriteBatchTest, RangesSplitOnTextureChange)
{
    SpriteBatch batch;
    batch.add(spriteAt(1.0F, 4.0F, 7));
    batch.add(spriteAt(2.0F, 3.0F, 7));
    batch.add(spriteAt(3.0F, 2.0F, 9));
    batch.add(spriteAt(4.0F, 1.0F, 7));
    batch.build();

    ASSERT_EQ(batch.ranges().size(), 3U);
    EXPECT_EQ(batch.ranges()[0].texture, 7U);
    EXPECT_EQ(batch.ranges()[0].first_sprite, 0U);
    EXPECT_EQ(batch.ranges()[0].sprite_count, 2U);
    EXPECT_EQ(batch.ranges()[1].texture, 9U);
    EXPECT_EQ(batch.ranges()[1].first_sprite, 2U);
    EXPECT_EQ(batch.ranges()[1].sprite_count, 1U);
    EXPECT_EQ(batch.ranges()[2].texture, 7U);
    EXPECT_EQ(batch.ranges()[2].first_sprite, 3U);
    EXPECT_EQ(batch.ranges()[2].sprite_count, 1U);
}

TEST(SpriteBatchTest, VerticesFollowPositionSizeAndOrigin)
{
    SpriteBatch batch;
    SpriteDraw sprite;
    sprite.texture = 1;
    sprite.position = {100.0F, 50.0F};
    sprite.size = {20.0F, 40.0F};
    sprite.origin = {0.5F, 0.0F}; // feet, centered
    batch.add(sprite);
    batch.build();

    ASSERT_EQ(batch.vertices().size(), 4U);
    const auto& v = batch.vertices();
    // Bottom-left, bottom-right, top-right, top-left
    EXPECT_FLOAT_EQ(v[0].x, 90.0F);
    EXPECT_FLOAT_EQ(v[0].y, 50.0F);
    EXPECT_FLOAT_EQ(v[1].x, 110.0F);
    EXPECT_FLOAT_EQ(v[1].y, 50.0F);
    EXPECT_FLOAT_EQ(v[2].x, 110.0F);
    EXPECT_FLOAT_EQ(v[2].y, 90.0F);
    EXPECT_FLOAT_EQ(v[3].x, 90.0F);
    EXPECT_FLOAT_EQ(v[3].y, 90.0F);
}

TEST(SpriteBatchTest, TopOfTheSpriteSamplesTheTopOfTheTexture)
{
    SpriteBatch batch;
    SpriteDraw sprite = spriteAt(0.0F, 0.0F);
    sprite.uv = {0.1F, 0.2F, 0.9F, 0.8F}; // u0, v0 (top), u1, v1 (bottom)
    batch.add(sprite);
    batch.build();

    const auto& v = batch.vertices();
    EXPECT_FLOAT_EQ(v[0].u, 0.1F); // bottom-left
    EXPECT_FLOAT_EQ(v[0].v, 0.8F);
    EXPECT_FLOAT_EQ(v[2].u, 0.9F); // top-right
    EXPECT_FLOAT_EQ(v[2].v, 0.2F);
}

TEST(SpriteBatchTest, FlipXSwapsTheHorizontalUvRange)
{
    SpriteBatch batch;
    SpriteDraw sprite = spriteAt(0.0F, 0.0F);
    sprite.uv = {0.25F, 0.0F, 0.75F, 1.0F};
    sprite.flip_x = true;
    batch.add(sprite);
    batch.build();

    const auto& v = batch.vertices();
    EXPECT_FLOAT_EQ(v[0].u, 0.75F); // bottom-left now shows the right edge of the texture
    EXPECT_FLOAT_EQ(v[1].u, 0.25F);
    EXPECT_FLOAT_EQ(v[2].u, 0.25F);
    EXPECT_FLOAT_EQ(v[3].u, 0.75F);
}

TEST(SpriteBatchTest, TintIsCopiedToEveryVertex)
{
    SpriteBatch batch;
    SpriteDraw sprite = spriteAt(0.0F, 0.0F);
    sprite.tint = {0.1F, 0.2F, 0.3F, 0.4F};
    batch.add(sprite);
    batch.build();

    for (const SpriteVertex& vertex : batch.vertices())
    {
        EXPECT_FLOAT_EQ(vertex.r, 0.1F);
        EXPECT_FLOAT_EQ(vertex.g, 0.2F);
        EXPECT_FLOAT_EQ(vertex.b, 0.3F);
        EXPECT_FLOAT_EQ(vertex.a, 0.4F);
    }
}

TEST(SpriteBatchTest, SpritesBeyondTheCapAreDroppedAndCounted)
{
    SpriteBatch batch;
    for (std::size_t i = 0; i < SpriteBatch::MAX_SPRITES + 5; ++i)
    {
        batch.add(spriteAt(0.0F, 0.0F));
    }
    EXPECT_EQ(batch.size(), SpriteBatch::MAX_SPRITES);
    EXPECT_EQ(batch.droppedCount(), 5U);

    batch.build();
    EXPECT_EQ(batch.vertices().size(), SpriteBatch::MAX_SPRITES * SpriteBatch::VERTICES_PER_SPRITE);

    batch.clear();
    EXPECT_EQ(batch.size(), 0U);
    EXPECT_EQ(batch.droppedCount(), 0U);
}

TEST(SpriteBatchTest, ClearEmptiesEverythingForTheNextFrame)
{
    SpriteBatch batch;
    batch.add(spriteAt(1.0F, 0.0F));
    batch.build();
    batch.clear();

    EXPECT_EQ(batch.size(), 0U);
    EXPECT_TRUE(batch.vertices().empty());
    EXPECT_TRUE(batch.ranges().empty());
}
