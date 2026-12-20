#include "debug_ui/debug_ui.hpp"

#include <algorithm>
#include <atomic>

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_keyboard.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        // The ImGui backends keep global state, so two DebugUi objects cannot coexist
        std::atomic<bool> instance_alive{false};

        constexpr float PANEL_MARGIN = 10.0F;
        constexpr float PLOT_WIDTH = 280.0F;
        constexpr float PLOT_HEIGHT = 64.0F;
        constexpr float PLOT_MIN_SCALE_MS = 33.3F; // always room for the 60 fps line
        constexpr float TARGET_FRAME_MS = 1000.0F / 60.0F;
        constexpr float PLOT_HEADROOM = 1.1F;
        constexpr float PANEL_BACKGROUND_ALPHA = 0.85F;
    } // namespace

    DebugUiSettings DebugUiSettings::fromConfig(const Config& config)
    {
        DebugUiSettings settings;
        settings.visible = config.getBool("debug_ui.visible", settings.visible);
        return settings;
    }

    std::unique_ptr<DebugUi> DebugUi::create(SDL_Window* window, Renderer& renderer, const DebugUiSettings& settings)
    {
        if (window == nullptr)
        {
            LOG_ERROR("DebugUi::create needs a window");
            return nullptr;
        }
        if (instance_alive.exchange(true))
        {
            LOG_ERROR("DebugUi::create: another DebugUi already exists");
            return nullptr;
        }
        std::unique_ptr<DebugUi> ui(new DebugUi());
        if (!ui->init(window, renderer, settings))
        {
            ui.reset(); // shutdown() releases whatever started and clears instance_alive
            return nullptr;
        }
        return ui;
    }

    DebugUi::~DebugUi()
    {
        shutdown();
    }

    bool DebugUi::init(SDL_Window* window, Renderer& renderer, const DebugUiSettings& settings)
    {
        IMGUI_CHECKVERSION();
        context = ImGui::CreateContext();
        if (context == nullptr)
        {
            LOG_ERROR("Cannot create the ImGui context");
            return false;
        }
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr; // no imgui.ini next to the executable
        io.LogFilename = nullptr;
        ImGui::StyleColorsDark();

        if (!ImGui_ImplSDL3_InitForSDLGPU(window))
        {
            LOG_ERROR("Cannot start the ImGui SDL3 backend");
            return false;
        }
        sdl_backend_ready = true;

        ImGui_ImplSDLGPU3_InitInfo gpu_info = {};
        gpu_info.Device = renderer.gpuDevice();
        gpu_info.ColorTargetFormat = static_cast<SDL_GPUTextureFormat>(renderer.targetFormat());
        gpu_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
        if (!ImGui_ImplSDLGPU3_Init(&gpu_info))
        {
            LOG_ERROR("Cannot start the ImGui SDL_GPU backend");
            return false;
        }
        gpu_backend_ready = true;

        is_visible = settings.visible;
        return true;
    }

    void DebugUi::shutdown()
    {
        // Reverse order of creation: renderer backend, platform backend, context
        if (gpu_backend_ready)
        {
            ImGui_ImplSDLGPU3_Shutdown();
            gpu_backend_ready = false;
        }
        if (sdl_backend_ready)
        {
            ImGui_ImplSDL3_Shutdown();
            sdl_backend_ready = false;
        }
        if (context != nullptr)
        {
            ImGui::DestroyContext(context);
            context = nullptr;
        }
        instance_alive = false;
    }

    bool DebugUi::processEvent(const SDL_Event& event)
    {
        if (context == nullptr)
        {
            return false;
        }
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_F1 && !event.key.repeat)
        {
            is_visible = !is_visible;
        }
        ImGui_ImplSDL3_ProcessEvent(&event);
        return is_visible && ImGui::GetIO().WantCaptureKeyboard;
    }

    void DebugUi::beginFrame()
    {
        has_draw_data = false;
        if (!is_visible || context == nullptr || frame_open)
        {
            return;
        }
        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        frame_open = true;
    }

    void DebugUi::drawFrameStatsPanel(const FrameStats& stats, const GpuInfo& gpu)
    {
        if (!frame_open)
        {
            return;
        }
        ImGui::SetNextWindowPos(ImVec2(PANEL_MARGIN, PANEL_MARGIN), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowBgAlpha(PANEL_BACKGROUND_ALPHA);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("Performance", nullptr, flags))
        {
            ImGui::Text("Frame time  %.2f ms   %.1f FPS", stats.averageMs(), stats.fps());
            ImGui::Text("min %.2f   max %.2f   p99 %.2f ms", stats.minMs(), stats.maxMs(), stats.p99Ms());

            const std::vector<float> history = stats.historyMs();
            const float scale_max = std::max(PLOT_MIN_SCALE_MS, static_cast<float>(stats.maxMs()) * PLOT_HEADROOM);
            const ImVec2 plot_size(PLOT_WIDTH, PLOT_HEIGHT);
            const ImVec2 plot_origin = ImGui::GetCursorScreenPos();
            ImGui::PlotLines("##frame_ms", history.data(), static_cast<int>(history.size()), 0, nullptr, 0.0F,
                             scale_max, plot_size);
            // Reference line at the 60 fps budget
            const float line_y = plot_origin.y + (plot_size.y * (1.0F - (TARGET_FRAME_MS / scale_max)));
            ImGui::GetWindowDrawList()->AddLine(ImVec2(plot_origin.x, line_y),
                                                ImVec2(plot_origin.x + plot_size.x, line_y),
                                                IM_COL32(120, 200, 120, 160));

            ImGui::Separator();
            ImGui::Text("GPU  %s / %s", gpu.backend.c_str(), gpu.device.c_str());
            if (gpu.software)
            {
                ImGui::TextColored(ImVec4(1.0F, 0.35F, 0.3F, 1.0F), "Software rendering: GPU driver missing?");
            }
            ImGui::TextDisabled("F1 hides this panel");
        }
        ImGui::End();
    }

    void DebugUi::endFrame()
    {
        if (!frame_open)
        {
            return;
        }
        ImGui::Render();
        frame_open = false;
        has_draw_data = true;
    }

    bool DebugUi::visible() const
    {
        return is_visible;
    }

    void DebugUi::setVisible(bool visible)
    {
        is_visible = visible;
    }

    void DebugUi::prepare(SDL_GPUCommandBuffer* commands)
    {
        if (has_draw_data)
        {
            ImGui_ImplSDLGPU3_PrepareDrawData(ImGui::GetDrawData(), commands);
        }
    }

    void DebugUi::render(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass)
    {
        if (has_draw_data)
        {
            ImGui_ImplSDLGPU3_RenderDrawData(ImGui::GetDrawData(), commands, pass);
        }
    }
} // namespace ns_2f2d
