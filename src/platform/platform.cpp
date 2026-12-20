#include "platform/platform.hpp"

#include <SDL3/SDL.h>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    PlatformSettings PlatformSettings::fromConfig(const Config& config)
    {
        PlatformSettings settings;
        settings.title = config.getString("window.title", settings.title);
        settings.width = config.getInt("window.width", settings.width);
        settings.height = config.getInt("window.height", settings.height);
        settings.fullscreen = config.getBool("window.fullscreen", settings.fullscreen);
        settings.resizable = config.getBool("window.resizable", settings.resizable);
        settings.video_driver = config.getString("window.video_driver", settings.video_driver);
        if (settings.width < 1 || settings.height < 1)
        {
            LOG_WARN("Config window size " << settings.width << "x" << settings.height
                                           << " is invalid, using 1280x720");
            settings.width = 1280;
            settings.height = 720;
        }
        return settings;
    }

    std::unique_ptr<Platform> Platform::create(const PlatformSettings& settings, InputMap input_map)
    {
        std::unique_ptr<Platform> platform(new Platform());
        if (!platform->init(settings, std::move(input_map))) return nullptr;
        return platform;
    }

    bool Platform::init(const PlatformSettings& settings, InputMap input_map)
    {
        mapper.setMap(std::move(input_map));

        if (!settings.video_driver.empty())
        {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, settings.video_driver.c_str());
        }
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        {
            LOG_ERROR("SDL video init failed: " << SDL_GetError());
            return false;
        }
        video_started = true;

        // Gamepads are optional: the game stays playable on keyboard without them
        if (SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        {
            gamepad_started = true;
        }
        else
        {
            LOG_WARN("SDL gamepad init failed, keyboard only: " << SDL_GetError());
        }

        SDL_WindowFlags flags = 0;
        if (settings.resizable) flags |= SDL_WINDOW_RESIZABLE;
        if (settings.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
        sdl_window = SDL_CreateWindow(settings.title.c_str(), settings.width, settings.height, flags);
        if (sdl_window == nullptr)
        {
            LOG_ERROR("Cannot create " << settings.width << "x" << settings.height << " window: " << SDL_GetError());
            return false; // the destructor releases what was started
        }

        const WindowSize pixels = pixelSize();
        const int version = SDL_GetVersion();
        const char* driver = SDL_GetCurrentVideoDriver();
        LOG_INFO("Window " << settings.width << "x" << settings.height << " (" << pixels.width << "x" << pixels.height
                           << " px), SDL " << SDL_VERSIONNUM_MAJOR(version) << "." << SDL_VERSIONNUM_MINOR(version)
                           << "." << SDL_VERSIONNUM_MICRO(version) << ", video driver '"
                           << (driver != nullptr ? driver : "?") << "'");
        return true;
    }

    Platform::~Platform()
    {
        // Reverse order of creation
        for (auto& entry : gamepads)
        {
            SDL_CloseGamepad(entry.second);
        }
        gamepads.clear();
        if (sdl_window != nullptr) SDL_DestroyWindow(sdl_window);
        if (gamepad_started) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        if (video_started) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    void Platform::openGamepad(SDL_JoystickID id)
    {
        if (gamepads.count(id) != 0) return;
        SDL_Gamepad* pad = SDL_OpenGamepad(id);
        if (pad == nullptr)
        {
            LOG_WARN("Cannot open gamepad " << id << ": " << SDL_GetError());
            return;
        }
        gamepads[id] = pad;
        const char* name = SDL_GetGamepadName(pad);
        LOG_INFO("Gamepad connected: " << (name != nullptr ? name : "unknown"));
    }

    void Platform::closeGamepad(SDL_JoystickID id)
    {
        const auto it = gamepads.find(id);
        if (it == gamepads.end()) return;
        SDL_CloseGamepad(it->second);
        gamepads.erase(it);
        mapper.onGamepadReset();
        LOG_INFO("Gamepad disconnected (" << gamepads.size() << " left)");
    }

    FrameEvents Platform::pumpEvents()
    {
        FrameEvents result;
        SDL_Event event{};
        while (SDL_PollEvent(&event))
        {
            const bool observer_wants_keyboard = event_observer && event_observer(event);
            switch (event.type)
            {
                case SDL_EVENT_QUIT:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED: result.quit = true; break;
                case SDL_EVENT_KEY_DOWN:
                case SDL_EVENT_KEY_UP:
                    if (!event.key.repeat && (!observer_wants_keyboard || !event.key.down))
                    {
                        mapper.onKey(event.key.scancode, event.key.down);
                    }
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    mapper.onGamepadButton(static_cast<SDL_GamepadButton>(event.gbutton.button), event.gbutton.down);
                    break;
                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    mapper.onGamepadAxis(static_cast<SDL_GamepadAxis>(event.gaxis.axis), event.gaxis.value);
                    break;
                case SDL_EVENT_GAMEPAD_ADDED: openGamepad(event.gdevice.which); break;
                case SDL_EVENT_GAMEPAD_REMOVED: closeGamepad(event.gdevice.which); break;
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    mapper.onFocusLost();
                    result.focus_lost = true;
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: result.resized = true; break;
                default: break;
            }
        }
        return result;
    }

    ActionFrame Platform::sampleInput()
    {
        return mapper.endFrame();
    }

    void Platform::setInputMap(InputMap input_map)
    {
        mapper.setMap(std::move(input_map));
    }

    void Platform::setEventObserver(EventObserver observer)
    {
        event_observer = std::move(observer);
    }

    SDL_Window* Platform::window() const
    {
        return sdl_window;
    }

    WindowSize Platform::windowSize() const
    {
        WindowSize size;
        if (sdl_window != nullptr) SDL_GetWindowSize(sdl_window, &size.width, &size.height);
        return size;
    }

    WindowSize Platform::pixelSize() const
    {
        WindowSize size;
        if (sdl_window != nullptr) SDL_GetWindowSizeInPixels(sdl_window, &size.width, &size.height);
        return size;
    }

    std::size_t Platform::gamepadCount() const
    {
        return gamepads.size();
    }
} // namespace ns_2f2d
