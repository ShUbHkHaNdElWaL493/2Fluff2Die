// Built into the game and the test binary in sanitizer builds (Debug, GCC/Clang).
//
// LeakSanitizer reports memory that third-party code never frees on exit: SDL's X11 video
// init, the NVIDIA driver's libdbus use, and the Vulkan driver's own allocations made while SDL
// asks it for the physical devices (lavapipe on CI runners: 128-byte blocks plus what hangs off
// them, all inside the driver). Each entry matches a stack that goes through
// that code, so a leak in our own code, or in anything we create after SDL is up, is still
// reported and still fails the run.
extern "C" __attribute__((used, visibility("default"))) const char* __lsan_default_suppressions()
{
    return "leak:SDL_InitSubSystem\n"
           "leak:libdbus-1.so\n"
           "leak:VULKAN_INTERNAL_DeterminePhysicalDevice\n";
}
