#pragma once

#include <memory>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include "core/config.hpp"
#include "debug_ui/frame_stats.hpp"
#include "render/renderer.hpp"

struct ImGuiContext;

namespace ns_2f2d
{
    struct DebugUiSettings
    {
            bool visible = true; // F1 toggles it at runtime

            // Reads debug_ui.visible; anything missing keeps the default above
            static DebugUiSettings fromConfig(const Config& config);
    };

    /**
     * Dear ImGui overlay: the frame-time panel now, the frame-data viewer and spawn debugger later.
     *
     *     auto ui = DebugUi::create(platform->window(), *renderer, DebugUiSettings::fromConfig(config));
     *     platform->setEventObserver([&](const SDL_Event& e) { return ui->processEvent(e); });
     *     ...
     *     ui->beginFrame();                          // frame step 7, after the sprites
     *     ui->drawFrameStatsPanel(stats, renderer->gpuInfo());
     *     // any other ImGui:: calls go here
     *     ui->endFrame();
     *     renderer->drawOverlay(*ui);
     *
     * While hidden, beginFrame/endFrame/drawFrameStatsPanel do nothing and the overlay draws nothing.
     * Only one DebugUi can exist at a time (the ImGui backends keep global state); main thread only.
     */
    class DebugUi final : public RenderOverlay
    {
        public:

            // nullptr, with the reason logged, if another DebugUi exists or a backend fails to start
            static std::unique_ptr<DebugUi> create(SDL_Window* window, Renderer& renderer,
                                                   const DebugUiSettings& settings);

            ~DebugUi() override;
            DebugUi(const DebugUi&) = delete;
            DebugUi& operator=(const DebugUi&) = delete;
            DebugUi(DebugUi&&) = delete;
            DebugUi& operator=(DebugUi&&) = delete;

            // Feeds ImGui and handles the F1 toggle. True when ImGui wants the keyboard (a text box has
            // focus), which is the shape Platform::setEventObserver expects. Always false while hidden.
            bool processEvent(const SDL_Event& event);

            void beginFrame();
            void drawFrameStatsPanel(const FrameStats& stats, const GpuInfo& gpu);
            void endFrame();

            bool visible() const;
            void setVisible(bool visible);

            // RenderOverlay: called by Renderer::drawOverlay()
            void prepare(SDL_GPUCommandBuffer* commands) override;
            void render(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass) override;

        private:

            DebugUi() = default;
            bool init(SDL_Window* window, Renderer& renderer, const DebugUiSettings& settings);
            void shutdown();

            ImGuiContext* context = nullptr;
            bool sdl_backend_ready = false;
            bool gpu_backend_ready = false;
            bool is_visible = true;
            bool frame_open = false;    // between beginFrame and endFrame
            bool has_draw_data = false; // endFrame produced something for the overlay to draw
    };
} // namespace ns_2f2d
