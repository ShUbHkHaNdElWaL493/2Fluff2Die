#include <gtest/gtest.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <random>
#include <string>
#include <system_error>

#include "render/image.hpp"

using ns_2f2d::Image;
using ns_2f2d::loadImage;
using ns_2f2d::makeCheckerImage;
using ns_2f2d::Rgba8;
using ns_2f2d::saveImage;

namespace
{
    const Rgba8 RED{255, 0, 0, 255};
    const Rgba8 BLUE{0, 0, 255, 128};

    // Fresh directory per test, removed afterwards
    class ImageFileTest : public ::testing::Test
    {
        protected:

            void SetUp() override
            {
                static std::atomic<int> counter{0};
                dir = std::filesystem::temp_directory_path() /
                      ("f2d_image_test_" + std::to_string(counter++) + "_" + std::to_string(std::random_device{}()));
                std::filesystem::create_directories(dir);
            }

            void TearDown() override
            {
                std::error_code ec;
                std::filesystem::remove_all(dir, ec);
            }

            std::filesystem::path dir;
    };
} // namespace

TEST(ImageTest, CheckerImageAlternatesByCell)
{
    const Image image = makeCheckerImage(4, 4, 2, RED, BLUE);
    ASSERT_EQ(image.width, 4);
    ASSERT_EQ(image.height, 4);
    ASSERT_EQ(image.pixels.size(), 4U * 4U * 4U);

    EXPECT_EQ(image.pixel(0, 0), RED);
    EXPECT_EQ(image.pixel(1, 1), RED);
    EXPECT_EQ(image.pixel(2, 0), BLUE);
    EXPECT_EQ(image.pixel(0, 2), BLUE);
    EXPECT_EQ(image.pixel(3, 3), RED);
}

TEST(ImageTest, InvalidCheckerSizeGivesAnEmptyImage)
{
    EXPECT_TRUE(makeCheckerImage(0, 8, 2, RED, BLUE).empty());
    EXPECT_TRUE(makeCheckerImage(8, -1, 2, RED, BLUE).empty());
}

TEST(ImageTest, ZeroCellSizeIsTreatedAsOnePixel)
{
    const Image image = makeCheckerImage(2, 1, 0, RED, BLUE);
    EXPECT_EQ(image.pixel(0, 0), RED);
    EXPECT_EQ(image.pixel(1, 0), BLUE);
}

TEST(ImageTest, PixelOutsideTheImageIsTransparentBlack)
{
    const Image image = makeCheckerImage(2, 2, 1, RED, BLUE);
    const Rgba8 nothing{0, 0, 0, 0};
    EXPECT_EQ(image.pixel(-1, 0), nothing);
    EXPECT_EQ(image.pixel(0, 2), nothing);
    EXPECT_EQ(image.pixel(2, 0), nothing);
    EXPECT_EQ(Image{}.pixel(0, 0), nothing);
}

TEST_F(ImageFileTest, SaveThenLoadRoundTripsEveryPixel)
{
    const Image original = makeCheckerImage(5, 3, 1, RED, BLUE);
    const std::filesystem::path file = dir / "checker.png";

    ASSERT_TRUE(saveImage(original, file));
    const Image loaded = loadImage(file);

    ASSERT_EQ(loaded.width, original.width);
    ASSERT_EQ(loaded.height, original.height);
    EXPECT_EQ(loaded.pixels, original.pixels);
}

TEST_F(ImageFileTest, LoadingAMissingFileGivesAnEmptyImage)
{
    EXPECT_TRUE(loadImage(dir / "nope.png").empty());
}

TEST_F(ImageFileTest, LoadingANonPngFileGivesAnEmptyImage)
{
    const std::filesystem::path file = dir / "text.png";
    std::FILE* handle = std::fopen(file.string().c_str(), "wb");
    ASSERT_NE(handle, nullptr);
    std::fputs("this is not a png", handle);
    std::fclose(handle);

    EXPECT_TRUE(loadImage(file).empty());
}

TEST_F(ImageFileTest, SavingAnEmptyImageFails)
{
    EXPECT_FALSE(saveImage(Image{}, dir / "empty.png"));
    EXPECT_FALSE(std::filesystem::exists(dir / "empty.png"));
}
