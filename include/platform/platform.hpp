#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include "core/config.hpp"
#include "platform/action.hpp"
#include "platform/input_mapper.hpp"

struct SDL_Gamepad;

namespace ns_2f2d
{
    struct PlatformSettings
    {
            std::string title = "2Fluff2Die";
            int width = 1280;
            int height = 720;
            bool fullscreen = false;
            bool resizable = true;
            // Empty = let SDL choose. "dummy" gives a window with no display at all (tests, CI).
            std::string video_driver;

            // Reads window.title, window.width, window.height, window.fullscreen, window.resizable,
            // window.video_driver; anything missing or invalid keeps the default above.
            static PlatformSettings fromConfig(const Config& config);
    };

    // What happened in the OS event queue since the last pumpEvents()
    struct FrameEvents
    {
            bool quit = false;       // window closed or the OS asked the app to quit
            bool resized = false;    // window or pixel size changed
            bool focus_lost = false; // input was reset; useful for auto-pause
    };

    struct WindowSize
    {
            int width = 0;
            int height = 0;
    };

    // Sees every SDL event before the platform handles it (the debug UI uses it). Return true to say
    // "I want the keyboard": key-down events are then not mapped to actions. Key-up events always are,
    // so no action stays held after the observer takes over.
    using EventObserver = std::function<bool(const SDL_Event&)>;

    /**
     * The OS side of the game: SDL, one window, gamepads, and the input mapper.
     *
     * The window is created without any graphics API; `render` claims it for SDL_GPU later
     * through window(). Everything here must run on the main thread.
     *
     *     auto platform = Platform::create(PlatformSettings::fromConfig(config));
     *     if (!platform) return 1;
     *     while (running) {
     *         if (platform->pumpEvents().quit) running = false;   // frame step 2: EVENTS
     *         const ActionFrame input = platform->sampleInput();  // frame step 3: INPUT
     *         ...
     *     }
     */
    class Platform
    {
        public:

            // nullptr (with the reason logged) if SDL or the window cannot be created
            static std::unique_ptr<Platform> create(const PlatformSettings& settings,
                                                    InputMap input_map = InputMap::defaults());

            ~Platform();
            Platform(const Platform&) = delete;
            Platform& operator=(const Platform&) = delete;
            Platform(Platform&&) = delete;
            Platform& operator=(Platform&&) = delete;

            // Drains the OS event queue: feeds the input mapper, opens/closes gamepads on hotplug
            FrameEvents pumpEvents();

            // Closes the current input frame (see InputMapper::endFrame)
            ActionFrame sampleInput();

            void setInputMap(InputMap input_map);

            // An empty function removes the observer
            void setEventObserver(EventObserver observer);

            SDL_Window* window() const;
            WindowSize windowSize() const;
            WindowSize pixelSize() const;
            std::size_t gamepadCount() const;

        private:

            Platform() = default;
            bool init(const PlatformSettings& settings, InputMap input_map);
            void openGamepad(SDL_JoystickID id);
            void closeGamepad(SDL_JoystickID id);

            SDL_Window* sdl_window = nullptr;
            bool video_started = false;
            bool gamepad_started = false;
            std::unordered_map<SDL_JoystickID, SDL_Gamepad*> gamepads;
            InputMapper mapper;
            EventObserver event_observer;
    };
} // namespace ns_2f2d
