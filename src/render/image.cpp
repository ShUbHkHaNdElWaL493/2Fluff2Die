#include "render/image.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_surface.h>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr int CHANNELS = 4;

        struct SurfaceDeleter
        {
                void operator()(SDL_Surface* surface) const
                {
                    SDL_DestroySurface(surface);
                }
        };
        using SurfacePtr = std::unique_ptr<SDL_Surface, SurfaceDeleter>;
    } // namespace

    bool Image::empty() const
    {
        return width <= 0 || height <= 0 || pixels.empty();
    }

    Rgba8 Image::pixel(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= width || y >= height)
        {
            return {0, 0, 0, 0};
        }
        const std::size_t offset =
            ((static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) + static_cast<std::size_t>(x)) * CHANNELS;
        if (offset + CHANNELS > pixels.size())
        {
            return {0, 0, 0, 0};
        }
        return {pixels[offset], pixels[offset + 1], pixels[offset + 2], pixels[offset + 3]};
    }

    Image loadImage(const std::filesystem::path& path)
    {
        const std::string file = path.string();
        SurfacePtr loaded(SDL_LoadPNG(file.c_str()));
        if (!loaded)
        {
            LOG_ERROR("Cannot load image '" << file << "': " << SDL_GetError());
            return {};
        }

        SurfacePtr rgba(SDL_ConvertSurface(loaded.get(), SDL_PIXELFORMAT_RGBA32));
        if (!rgba)
        {
            LOG_ERROR("Cannot convert image '" << file << "' to RGBA: " << SDL_GetError());
            return {};
        }

        Image image;
        image.width = rgba->w;
        image.height = rgba->h;
        const auto row_bytes = static_cast<std::size_t>(rgba->w) * CHANNELS;
        image.pixels.resize(row_bytes * static_cast<std::size_t>(rgba->h));
        const auto* source = static_cast<const std::uint8_t*>(rgba->pixels);
        for (int row = 0; row < rgba->h; ++row)
        {
            std::memcpy(image.pixels.data() + (static_cast<std::size_t>(row) * row_bytes),
                        source + (static_cast<std::size_t>(row) * static_cast<std::size_t>(rgba->pitch)), row_bytes);
        }
        return image;
    }

    bool saveImage(const Image& image, const std::filesystem::path& path)
    {
        if (image.empty())
        {
            LOG_ERROR("Cannot save an empty image to '" << path.string() << "'");
            return false;
        }

        // The surface only borrows the pixels; SDL_SavePNG does not modify them
        SurfacePtr surface(SDL_CreateSurfaceFrom(image.width, image.height, SDL_PIXELFORMAT_RGBA32,
                                                 const_cast<std::uint8_t*>(image.pixels.data()),
                                                 image.width * CHANNELS));
        if (!surface || !SDL_SavePNG(surface.get(), path.string().c_str()))
        {
            LOG_ERROR("Cannot save image to '" << path.string() << "': " << SDL_GetError());
            return false;
        }
        return true;
    }

    Image makeCheckerImage(int width, int height, int cell, const Rgba8& color_a, const Rgba8& color_b)
    {
        if (width <= 0 || height <= 0)
        {
            return {};
        }
        const int cell_size = std::max(cell, 1);

        Image image;
        image.width = width;
        image.height = height;
        image.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * CHANNELS);
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const Rgba8& color = (((x / cell_size) + (y / cell_size)) % 2 == 0) ? color_a : color_b;
                const std::size_t offset =
                    ((static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) + static_cast<std::size_t>(x)) *
                    CHANNELS;
                std::copy(color.begin(), color.end(), image.pixels.begin() + static_cast<std::ptrdiff_t>(offset));
            }
        }
        return image;
    }
} // namespace ns_2f2d
