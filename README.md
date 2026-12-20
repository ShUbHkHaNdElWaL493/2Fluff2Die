# 2Fluff2Die

A 2.5D action rogue-lite starring Bucky, a one-eyed parrot, fighting his way through the feline syndicates.
Written in C++17 with SDL3 (SDL_GPU) and CMake. It builds and runs natively on Linux and Windows; macOS is supported but not yet covered by CI.

- Design: [docs/GAMEPLAY.md](docs/GAMEPLAY.md), [docs/STORYLINE.md](docs/STORYLINE.md)
- Engine: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

## Prerequisites

Third-party libraries (SDL3, GLM, Dear ImGui, nlohmann/json, GoogleTest) are downloaded and built by CMake on first configure, so only a toolchain is needed.

**Linux (Ubuntu 24.04 / Debian)**

```sh
sudo apt install build-essential cmake ninja-build git pkg-config \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev \
    libxkbcommon-dev libwayland-dev wayland-protocols libegl-dev libdrm-dev libgbm-dev \
    libudev-dev libdbus-1-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libvulkan-dev \
    glslc mesa-vulkan-drivers
```

**Windows 10/11:** Visual Studio 2022 with the "Desktop development with C++" workload (it includes CMake and Ninja). Also install the [Vulkan SDK](https://vulkan.lunarg.com) (it provides `glslc`, the shader compiler) and open a new shell. Run the commands below from an **x64 Native Tools Command Prompt for VS 2022**.

**macOS:** Xcode Command Line Tools, then `brew install cmake ninja shaderc`. The renderer uses Vulkan on every OS, so macOS needs MoltenVK, which is not set up yet.

The renderer needs a Vulkan driver. The log shows which GPU was picked (`GPU: backend=vulkan device=...`); a `llvmpipe`/`lavapipe` device means software rendering and a warning is logged. On Linux machines with an NVIDIA driver the game completes NVIDIA's render offload setup itself at startup (`__NV_PRIME_RENDER_OFFLOAD=1` and `__VK_LAYER_NV_optimus=NVIDIA_only`, only for variables you have not set). Exporting `__NV_PRIME_RENDER_OFFLOAD=1` alone, as many guides suggest for OpenGL, crashes NVIDIA's Vulkan driver, which is why the game adds the missing half. Set `render.nvidia_offload=false` (config or `--render.nvidia_offload=false`) to turn this off, or pick another driver with `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/intel_icd.json`.

CMake 3.24 or newer is required.

## Build, test, run

```sh
cmake --preset debug          # configure (first run downloads and builds SDL3)
cmake --build --preset debug  # build game + tests (also checks module layering)
ctest --preset debug          # run every test in tests/
./build/debug/bin/2Fluff2Die  # run the game (Windows: build\debug\bin\2Fluff2Die.exe); F1 shows/hides the debug overlay
```

Use `release` instead of `debug` for an optimized build. Debug builds on Linux/macOS run with AddressSanitizer and UBSan.

Logs are written to `log/` (`log/latest.jsonl` is the newest). Set `F2D_LOG_LEVEL=debug|info|warn|error` to change verbosity.

## Before pushing

CI (`.github/workflows/ci.yaml`) builds and tests on Linux and Windows and runs the linters. To run the same checks locally (LLVM 18 tools):

```sh
clang-format -i $(git ls-files 'include/*.hpp' 'src/*.cpp' 'src/*.hpp' 'tests/*.cpp' 'tests/*.hpp')
run-clang-tidy -p build/debug -quiet "^$PWD/(src|tests)/"
```

## Project layout

```
cmake/            build helpers (module definition, layering check)
docs/             design and architecture
include/<module>/ public headers of each engine module
src/<module>/     module sources and private headers
src/main.cpp      game entry point
tests/<module>/   GoogleTest tests for each module
```

Each module is its own library. A module may include only the modules it declares as dependencies in `CMakeLists.txt`, and the build fails otherwise.
