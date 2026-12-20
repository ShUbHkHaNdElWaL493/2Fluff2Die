#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/config.hpp"
#include "core/math.hpp"
#include "platform/platform.hpp"
#include "render/camera.hpp"
#include "render/image.hpp"
#include "render/sprite_batch.hpp"

struct SDL_GPUBuffer;
struct SDL_GPUCommandBuffer;
struct SDL_GPUDevice;
struct SDL_GPUGraphicsPipeline;
struct SDL_GPURenderPass;
struct SDL_GPUSampler;
struct SDL_GPUShader;
struct SDL_GPUTexture;
struct SDL_GPUTransferBuffer;

namespace ns_2f2d
{
    struct RenderSettings
    {
            bool vsync = true;
#ifdef F2D_DEBUG
            bool gpu_debug = true; // Vulkan validation layers, if installed
#else
            bool gpu_debug = false;
#endif

            // Reads render.vsync and render.gpu_debug; anything missing keeps the default above
            static RenderSettings fromConfig(const Config& config);
    };

    // What the GPU layer reported at startup (also logged, on every run)
    struct GpuInfo
    {
            std::string backend; // SDL_GetGPUDeviceDriver, e.g. "vulkan"
            std::string device;  // GPU name as the driver reports it
            std::string driver;  // driver name and version
            bool software = false;
    };

    // True for CPU rasterizers (llvmpipe, lavapipe, SwiftShader, ...): a sign that the real GPU
    // driver is missing or misconfigured (ARCHITECTURE.md 1.3)
    bool isSoftwareGpuName(std::string_view device_name);

    // Something drawn on top of the sprites inside the same frame (the debug UI). Renderer::drawOverlay()
    // calls prepare() outside any render pass (the place to upload buffers), then render() inside one.
    class RenderOverlay
    {
        public:

            virtual ~RenderOverlay() = default;
            virtual void prepare(SDL_GPUCommandBuffer* commands) = 0;
            virtual void render(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass) = 0;
    };

    /**
     * SDL_GPU device, sprite pipeline and frame submission.
     *
     *     auto renderer = Renderer::create(platform->window(), RenderSettings::fromConfig(config));
     *     const TextureId bucky = renderer->createTexture(loadImage("bucky.png"));
     *     ...
     *     if (renderer->beginFrame({0.1F, 0.1F, 0.15F, 1.0F}))        // frame step 7: RENDER
     *     {
     *         camera.setViewport(renderer->targetSize().width, renderer->targetSize().height);
     *         batch.clear();  batch.add(...);
     *         renderer->drawSprites(camera, batch);
     *         renderer->endFrame();
     *     }
     *
     * Vulkan on every OS. All calls must come from the main thread. A frame that cannot start
     * (window minimized) returns false from beginFrame(): skip the frame and do not call endFrame().
     */
    class Renderer
    {
        public:

            // Draws to the window's swapchain. SDL video must be initialized (Platform does it).
            // nullptr, with the reason logged, if there is no usable Vulkan GPU.
            static std::unique_ptr<Renderer> create(SDL_Window* window, const RenderSettings& settings);

            // Draws to an off-screen RGBA8 target instead of a window: tests and screenshots.
            // SDL video must be initialized (any driver, e.g. SDL_VIDEODRIVER=offscreen).
            static std::unique_ptr<Renderer> createOffscreen(int width, int height, const RenderSettings& settings);

            ~Renderer();
            Renderer(const Renderer&) = delete;
            Renderer& operator=(const Renderer&) = delete;
            Renderer(Renderer&&) = delete;
            Renderer& operator=(Renderer&&) = delete;

            // Uploads the image; INVALID_TEXTURE (and a logged error) if it is empty or the upload fails.
            // Textures live until the Renderer is destroyed.
            TextureId createTexture(const Image& image);

            // Starts a frame cleared to clear_color. False if there is nothing to draw to right now.
            bool beginFrame(const Vec4& clear_color);

            // Sorts and draws the batch with the camera. Call any number of times between begin and end;
            // later calls draw over earlier ones.
            void drawSprites(const Camera2D& camera, SpriteBatch& batch);

            // Draws the overlay over everything drawn so far this frame. Call after the last drawSprites.
            void drawOverlay(RenderOverlay& overlay);

            // Submits the frame and presents it
            void endFrame();

            // Size in pixels of what beginFrame() draws to (the swapchain, or the off-screen target)
            WindowSize targetSize() const;

            // Off-screen renderers only: the last finished frame. Empty (and a logged error) otherwise.
            Image readPixels();

            // For libraries that record their own GPU work (the debug UI). Main thread only.
            SDL_GPUDevice* gpuDevice() const;
            unsigned int targetFormat() const; // an SDL_GPUTextureFormat

            const GpuInfo& gpuInfo() const;
            bool isOffscreen() const;

        private:

            Renderer() = default;
            bool init(SDL_Window* window, int offscreen_width, int offscreen_height, const RenderSettings& settings);
            bool createPipeline(unsigned int target_format);
            bool uploadIndexBuffer();
            void logGpuInfo();
            SDL_GPURenderPass* beginRenderPass();
            void runClearPass();
            void shutdown();

            SDL_Window* sdl_window = nullptr;
            SDL_GPUDevice* device = nullptr;
            SDL_GPUShader* vertex_shader = nullptr;
            SDL_GPUShader* fragment_shader = nullptr;
            SDL_GPUGraphicsPipeline* pipeline = nullptr;
            SDL_GPUSampler* sampler = nullptr;
            SDL_GPUBuffer* vertex_buffer = nullptr;
            SDL_GPUBuffer* index_buffer = nullptr;
            SDL_GPUTransferBuffer* upload_buffer = nullptr;
            SDL_GPUTexture* offscreen_target = nullptr;
            std::vector<SDL_GPUTexture*> textures; // TextureId = index + 1

            // Per-frame state
            SDL_GPUCommandBuffer* frame_commands = nullptr;
            SDL_GPUTexture* frame_target = nullptr;
            Vec4 frame_clear{0.0F, 0.0F, 0.0F, 1.0F};
            bool frame_drawn = false;

            GpuInfo info;
            unsigned int target_format = 0;
            int target_width = 0;
            int target_height = 0;
            bool window_claimed = false;
    };
} // namespace ns_2f2d
