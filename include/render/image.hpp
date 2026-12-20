#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace ns_2f2d
{
    using Rgba8 = std::array<std::uint8_t, 4>;

    // CPU-side picture: tightly packed RGBA, 8 bits per channel, first row on top
    struct Image
    {
            int width = 0;
            int height = 0;
            std::vector<std::uint8_t> pixels;

            bool empty() const;

            // Pixel at (x, y); transparent black if out of range
            Rgba8 pixel(int x, int y) const;
    };

    // Reads a PNG. On failure logs the reason and returns an empty Image. Needs no SDL_Init.
    Image loadImage(const std::filesystem::path& path);

    // Writes a PNG (debug dumps, tests). Returns false and logs on failure.
    bool saveImage(const Image& image, const std::filesystem::path& path);

    // Two-color checkerboard; cell is the square size in pixels. A placeholder until art exists.
    Image makeCheckerImage(int width, int height, int cell, const Rgba8& color_a, const Rgba8& color_b);
} // namespace ns_2f2d
