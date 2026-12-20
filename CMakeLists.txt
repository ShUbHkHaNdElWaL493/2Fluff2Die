cmake_minimum_required(VERSION 3.24)
project(2Fluff2Die VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# Put the executable in the build tree, never in the source tree
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(F2D_SANITIZERS "Enable AddressSanitizer + UBSan in Debug builds (GCC/Clang)" ON)
option(F2D_WARNINGS_AS_ERRORS "Treat compiler warnings in f2d code as errors (CI turns this on)" OFF)

# ---------------------------------------------------------------------------
# Dependencies: fetched and pinned, so Linux, Windows and macOS build the same
# ---------------------------------------------------------------------------
include(FetchContent)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON  CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)   # optional X11 extension; one less system dependency
FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-3.4.22
    GIT_SHALLOW    TRUE
    SYSTEM
)

set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.3
    GIT_SHALLOW    TRUE
    SYSTEM
)

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)   # MSVC: match the dynamic CRT of our targets
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.17.0
    GIT_SHALLOW    TRUE
    SYSTEM
)

# Dear ImGui has no CMakeLists of its own: only the sources are fetched, imgui is built below
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.1
    GIT_SHALLOW    TRUE
    SYSTEM
)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
    SYSTEM
)

FetchContent_MakeAvailable(SDL3 glm googletest imgui nlohmann_json)

# imgui: core + the SDL3 platform and SDL_GPU renderer backends. A SYSTEM target, so its
# warnings never reach -Werror; it does not link f2d_options.
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

# ---------------------------------------------------------------------------
# Shared build settings for every f2d target
# ---------------------------------------------------------------------------
add_library(f2d_options INTERFACE)

target_compile_definitions(f2d_options INTERFACE
    F2D_VERSION="${PROJECT_VERSION}"
    $<$<CONFIG:Debug>:F2D_DEBUG=1>
)

if(MSVC)
    target_compile_options(f2d_options INTERFACE /W4 /permissive- /utf-8
        $<$<BOOL:${F2D_WARNINGS_AS_ERRORS}>:/WX>)
    # getenv/strerror/fopen are fine here; silence MSVC's "use the _s variant" warnings
    target_compile_definitions(f2d_options INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(f2d_options INTERFACE -Wall -Wextra -Wpedantic
        $<$<BOOL:${F2D_WARNINGS_AS_ERRORS}>:-Werror>)
    if(F2D_SANITIZERS)
        target_compile_options(f2d_options INTERFACE
            $<$<CONFIG:Debug>:-fsanitize=address,undefined -fno-omit-frame-pointer>)
        target_link_options(f2d_options INTERFACE
            $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
    endif()
endif()

# Export symbols so crash backtraces show function names (Linux/glibc)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(f2d_options INTERFACE -rdynamic)
endif()

# ---------------------------------------------------------------------------
# Engine modules, bottom-up. A module may only include headers from its DEPS
# (see docs/ARCHITECTURE.md "Module layering"); f2d_check_layers enforces it.
#
#   logger
#   core      -> logger
#   platform  -> core          (SDL3)
#   data      -> core
#   sim       -> core, data    (no SDL, no GPU)
#   meta      -> sim           (profile, ledger commit, save files; no SDL)
#   render    -> core, platform   (draws SpriteDraws; the game layer translates the sim's RenderSnapshot)
#   debug_ui  -> render        (Dear ImGui overlay)
#   audio                      (leaf)
#   game      -> everything    (executable)
# ---------------------------------------------------------------------------
include(cmake/F2DModules.cmake)
include(cmake/Shaders.cmake)

f2d_add_module(logger)
f2d_add_module(core DEPS logger LIBS glm::glm)
f2d_add_module(data DEPS core LIBS nlohmann_json::nlohmann_json)
f2d_add_module(sim DEPS data)
f2d_add_module(meta DEPS sim LIBS nlohmann_json::nlohmann_json)
f2d_add_module(platform DEPS core LIBS SDL3::SDL3)
f2d_add_module(render DEPS platform LIBS SDL3::SDL3)
f2d_compile_shaders(f2d_render sprite.vert sprite.frag)
f2d_add_module(debug_ui DEPS render LIBS imgui)

f2d_add_layer_check()

# ---------------------------------------------------------------------------
# Game executable
# ---------------------------------------------------------------------------
add_executable(${PROJECT_NAME} src/main.cpp)
# Where the JSON data tables are read from by default (config key data.root overrides it)
target_compile_definitions(${PROJECT_NAME} PRIVATE F2D_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
target_link_libraries(${PROJECT_NAME} PRIVATE f2d::logger f2d::core f2d::sim f2d::meta f2d::platform f2d::render f2d::debug_ui SDL3::SDL3 glm::glm)

# Third-party leaks that LeakSanitizer would otherwise report (see the file); sanitizer builds only
if(NOT MSVC AND F2D_SANITIZERS)
    set(F2D_LSAN_SUPPRESSIONS $<$<CONFIG:Debug>:${CMAKE_SOURCE_DIR}/sanitizers/lsan_suppressions.cpp>)
    target_sources(${PROJECT_NAME} PRIVATE ${F2D_LSAN_SUPPRESSIONS})
endif()

# ---------------------------------------------------------------------------
# Tests: window and GPU tests skip themselves when none is available.  ctest --preset debug
# ---------------------------------------------------------------------------
enable_testing()
file(GLOB_RECURSE F2D_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tests/*.cpp")
add_executable(f2d_tests ${F2D_TEST_SOURCES})
target_link_libraries(f2d_tests PRIVATE f2d::logger f2d::core f2d::data f2d::sim f2d::meta f2d::platform f2d::render f2d::debug_ui GTest::gtest_main)
target_compile_definitions(f2d_tests PRIVATE F2D_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
if(NOT MSVC AND F2D_SANITIZERS)
    target_sources(f2d_tests PRIVATE ${F2D_LSAN_SUPPRESSIONS})
endif()
# Register every GoogleTest TEST as its own ctest test
include(GoogleTest)
gtest_discover_tests(f2d_tests WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
