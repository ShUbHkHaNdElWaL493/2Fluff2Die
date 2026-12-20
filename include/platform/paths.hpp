#pragma once

#include <filesystem>
#include <string_view>

namespace ns_2f2d
{
    /**
     * Per-user writable folder for saves and settings (SDL_GetPrefPath), e.g.
     *   Linux    ~/.local/share/2Fluff2Die/2Fluff2Die/
     *   Windows  %APPDATA%\2Fluff2Die\2Fluff2Die\
     * The folder exists when this returns and the path always ends with a separator.
     * If SDL cannot provide one, falls back to ./saves/ and logs a warning.
     * Needs no SDL_Init.
     */
    std::filesystem::path userDataDir();

    // userDataDir() / file_name
    std::filesystem::path savePath(std::string_view file_name);

    // Creates the directory (and parents) if missing. False, with a warning logged, if that fails.
    bool ensureDirectory(const std::filesystem::path& directory);
} // namespace ns_2f2d
