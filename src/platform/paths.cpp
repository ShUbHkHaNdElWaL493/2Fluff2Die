#include "platform/paths.hpp"

#include <string>
#include <system_error>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr const char* ORGANIZATION = "2Fluff2Die";
        constexpr const char* APPLICATION = "2Fluff2Die";
    } // namespace

    std::filesystem::path userDataDir()
    {
        char* raw = SDL_GetPrefPath(ORGANIZATION, APPLICATION);
        if (raw != nullptr)
        {
            std::filesystem::path path(raw);
            SDL_free(raw);
            return path;
        }

        LOG_WARN("SDL_GetPrefPath failed (" << SDL_GetError() << "), saving to ./saves/ instead");
        std::filesystem::path fallback = std::filesystem::path("saves") / "";
        ensureDirectory(fallback);
        return fallback;
    }

    std::filesystem::path savePath(std::string_view file_name)
    {
        return userDataDir() / std::filesystem::path(std::string(file_name));
    }

    bool ensureDirectory(const std::filesystem::path& directory)
    {
        std::error_code ec;
        std::filesystem::create_directories(directory, ec);
        if (ec)
        {
            LOG_WARN("Cannot create directory '" << directory.string() << "': " << ec.message());
            return false;
        }
        return true;
    }
} // namespace ns_2f2d
