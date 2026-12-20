#include "render/renderer.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <glm/gtc/type_ptr.hpp>

#include "logger/logger.hpp"
#include "shaders/sprite_frag_spv.hpp"
#include "shaders/sprite_vert_spv.hpp"

namespace ns_2f2d
{
    namespace
    {
        constexpr SDL_GPUTextureFormat OFFSCREEN_FORMAT = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        constexpr Uint32 BYTES_PER_PIXEL = 4;
        constexpr std::size_t MAX_VERTEX_BYTES =
            SpriteBatch::MAX_SPRITES * SpriteBatch::VERTICES_PER_SPRITE * sizeof(SpriteVertex);
        constexpr std::size_t MAX_INDEX_BYTES =
            SpriteBatch::MAX_SPRITES * SpriteBatch::INDICES_PER_SPRITE * sizeof(std::uint16_t);

        std::string lowerCase(std::string_view text)
        {
            std::string result(text);
            std::transform(result.begin(), result.end(), result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }

        const char* presentModeName(SDL_GPUPresentMode mode)
        {
            switch (mode)
            {
                case SDL_GPU_PRESENTMODE_VSYNC: return "vsync";
                case SDL_GPU_PRESENTMODE_IMMEDIATE: return "immediate";
                case SDL_GPU_PRESENTMODE_MAILBOX: return "mailbox";
            }
            return "unknown";
        }

        SDL_GPUShader* createShader(SDL_GPUDevice* device, const unsigned char* code, std::size_t size,
                                    SDL_GPUShaderStage stage, Uint32 samplers, Uint32 uniform_buffers)
        {
            SDL_GPUShaderCreateInfo info = {};
            info.code = code;
            info.code_size = size;
            info.entrypoint = "main";
            info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            info.stage = stage;
            info.num_samplers = samplers;
            info.num_uniform_buffers = uniform_buffers;
            return SDL_CreateGPUShader(device, &info);
        }
    } // namespace

    RenderSettings RenderSettings::fromConfig(const Config& config)
    {
        RenderSettings settings;
        settings.vsync = config.getBool("render.vsync", settings.vsync);
        settings.gpu_debug = config.getBool("render.gpu_debug", settings.gpu_debug);
        return settings;
    }

    bool isSoftwareGpuName(std::string_view device_name)
    {
        const std::string name = lowerCase(device_name);
        for (const char* marker : {"llvmpipe", "lavapipe", "swiftshader", "software", "basic render"})
        {
            if (name.find(marker) != std::string::npos)
            {
                return true;
            }
        }
        return false;
    }

    std::unique_ptr<Renderer> Renderer::create(SDL_Window* window, const RenderSettings& settings)
    {
        if (window == nullptr)
        {
            LOG_ERROR("Renderer::create needs a window");
            return nullptr;
        }
        std::unique_ptr<Renderer> renderer(new Renderer());
        if (!renderer->init(window, 0, 0, settings))
        {
            return nullptr;
        }
        return renderer;
    }

    std::unique_ptr<Renderer> Renderer::createOffscreen(int width, int height, const RenderSettings& settings)
    {
        if (width <= 0 || height <= 0)
        {
            LOG_ERROR("Off-screen renderer needs a positive size, got " << width << "x" << height);
            return nullptr;
        }
        std::unique_ptr<Renderer> renderer(new Renderer());
        if (!renderer->init(nullptr, width, height, settings))
        {
            return nullptr;
        }
        return renderer;
    }

    Renderer::~Renderer()
    {
        shutdown();
    }

    bool Renderer::init(SDL_Window* window, int offscreen_width, int offscreen_height, const RenderSettings& settings)
    {
        sdl_window = window;

        device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, settings.gpu_debug, "vulkan");
        if (device == nullptr)
        {
            LOG_ERROR("No usable Vulkan GPU device: " << SDL_GetError());
            return false;
        }
        logGpuInfo();

        SDL_GPUTextureFormat target_format = OFFSCREEN_FORMAT;
        if (sdl_window != nullptr)
        {
            if (!SDL_ClaimWindowForGPUDevice(device, sdl_window))
            {
                LOG_ERROR("Cannot claim the window for the GPU: " << SDL_GetError());
                return false;
            }
            window_claimed = true;

            SDL_GPUPresentMode present_mode = SDL_GPU_PRESENTMODE_VSYNC;
            if (!settings.vsync)
            {
                if (SDL_WindowSupportsGPUPresentMode(device, sdl_window, SDL_GPU_PRESENTMODE_MAILBOX))
                {
                    present_mode = SDL_GPU_PRESENTMODE_MAILBOX;
                }
                else if (SDL_WindowSupportsGPUPresentMode(device, sdl_window, SDL_GPU_PRESENTMODE_IMMEDIATE))
                {
                    present_mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
                }
            }
            if (!SDL_SetGPUSwapchainParameters(device, sdl_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, present_mode))
            {
                LOG_WARN("Cannot set the swapchain parameters: " << SDL_GetError());
            }
            LOG_INFO("Present mode: " << presentModeName(present_mode));

            target_format = SDL_GetGPUSwapchainTextureFormat(device, sdl_window);
            int pixel_width = 0;
            int pixel_height = 0;
            SDL_GetWindowSizeInPixels(sdl_window, &pixel_width, &pixel_height);
            target_width = pixel_width;
            target_height = pixel_height;
        }
        else
        {
            SDL_GPUTextureCreateInfo texture_info = {};
            texture_info.type = SDL_GPU_TEXTURETYPE_2D;
            texture_info.format = OFFSCREEN_FORMAT;
            texture_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            texture_info.width = static_cast<Uint32>(offscreen_width);
            texture_info.height = static_cast<Uint32>(offscreen_height);
            texture_info.layer_count_or_depth = 1;
            texture_info.num_levels = 1;
            texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
            offscreen_target = SDL_CreateGPUTexture(device, &texture_info);
            if (offscreen_target == nullptr)
            {
                LOG_ERROR("Cannot create the off-screen render target: " << SDL_GetError());
                return false;
            }
            target_width = offscreen_width;
            target_height = offscreen_height;
        }

        this->target_format = static_cast<unsigned int>(target_format);
        if (!createPipeline(this->target_format))
        {
            return false;
        }

        SDL_GPUSamplerCreateInfo sampler_info = {};
        sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
        sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler = SDL_CreateGPUSampler(device, &sampler_info);
        if (sampler == nullptr)
        {
            LOG_ERROR("Cannot create the sprite sampler: " << SDL_GetError());
            return false;
        }

        SDL_GPUBufferCreateInfo vertex_info = {};
        vertex_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        vertex_info.size = static_cast<Uint32>(MAX_VERTEX_BYTES);
        vertex_buffer = SDL_CreateGPUBuffer(device, &vertex_info);

        SDL_GPUBufferCreateInfo index_info = {};
        index_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        index_info.size = static_cast<Uint32>(MAX_INDEX_BYTES);
        index_buffer = SDL_CreateGPUBuffer(device, &index_info);

        SDL_GPUTransferBufferCreateInfo transfer_info = {};
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_info.size = static_cast<Uint32>(MAX_VERTEX_BYTES);
        upload_buffer = SDL_CreateGPUTransferBuffer(device, &transfer_info);

        if (vertex_buffer == nullptr || index_buffer == nullptr || upload_buffer == nullptr)
        {
            LOG_ERROR("Cannot create the sprite buffers: " << SDL_GetError());
            return false;
        }
        return uploadIndexBuffer();
    }

    bool Renderer::createPipeline(unsigned int target_format)
    {
        vertex_shader = createShader(device, f2d_shaders::SPRITE_VERT_SPV, f2d_shaders::SPRITE_VERT_SPV_SIZE,
                                     SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
        fragment_shader = createShader(device, f2d_shaders::SPRITE_FRAG_SPV, f2d_shaders::SPRITE_FRAG_SPV_SIZE,
                                       SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        if (vertex_shader == nullptr || fragment_shader == nullptr)
        {
            LOG_ERROR("Cannot create the sprite shaders: " << SDL_GetError());
            return false;
        }

        SDL_GPUVertexBufferDescription buffer_description = {};
        buffer_description.slot = 0;
        buffer_description.pitch = sizeof(SpriteVertex);
        buffer_description.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

        SDL_GPUVertexAttribute attributes[3] = {};
        attributes[0].location = 0;
        attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
        attributes[0].offset = offsetof(SpriteVertex, x);
        attributes[1].location = 1;
        attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
        attributes[1].offset = offsetof(SpriteVertex, u);
        attributes[2].location = 2;
        attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        attributes[2].offset = offsetof(SpriteVertex, r);

        SDL_GPUColorTargetDescription color_target = {};
        color_target.format = static_cast<SDL_GPUTextureFormat>(target_format);
        color_target.blend_state.enable_blend = true;
        color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        color_target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

        SDL_GPUGraphicsPipelineCreateInfo pipeline_info = {};
        pipeline_info.vertex_shader = vertex_shader;
        pipeline_info.fragment_shader = fragment_shader;
        pipeline_info.vertex_input_state.vertex_buffer_descriptions = &buffer_description;
        pipeline_info.vertex_input_state.num_vertex_buffers = 1;
        pipeline_info.vertex_input_state.vertex_attributes = attributes;
        pipeline_info.vertex_input_state.num_vertex_attributes = 3;
        pipeline_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pipeline_info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        pipeline_info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        pipeline_info.target_info.color_target_descriptions = &color_target;
        pipeline_info.target_info.num_color_targets = 1;

        pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipeline_info);
        if (pipeline == nullptr)
        {
            LOG_ERROR("Cannot create the sprite pipeline: " << SDL_GetError());
            return false;
        }
        return true;
    }

    bool Renderer::uploadIndexBuffer()
    {
        // Two triangles per quad: 0 1 2, 2 3 0 (matches the vertex order in SpriteBatch::build)
        auto* indices = static_cast<std::uint16_t*>(SDL_MapGPUTransferBuffer(device, upload_buffer, true));
        if (indices == nullptr)
        {
            LOG_ERROR("Cannot map the upload buffer: " << SDL_GetError());
            return false;
        }
        for (std::size_t sprite = 0; sprite < SpriteBatch::MAX_SPRITES; ++sprite)
        {
            const auto base = static_cast<std::uint16_t>(sprite * SpriteBatch::VERTICES_PER_SPRITE);
            std::uint16_t* quad = indices + (sprite * SpriteBatch::INDICES_PER_SPRITE);
            quad[0] = base;
            quad[1] = static_cast<std::uint16_t>(base + 1);
            quad[2] = static_cast<std::uint16_t>(base + 2);
            quad[3] = static_cast<std::uint16_t>(base + 2);
            quad[4] = static_cast<std::uint16_t>(base + 3);
            quad[5] = base;
        }
        SDL_UnmapGPUTransferBuffer(device, upload_buffer);

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
        if (commands == nullptr)
        {
            LOG_ERROR("Cannot acquire a command buffer: " << SDL_GetError());
            return false;
        }
        SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(commands);
        const SDL_GPUTransferBufferLocation source = {upload_buffer, 0};
        const SDL_GPUBufferRegion destination = {index_buffer, 0, static_cast<Uint32>(MAX_INDEX_BYTES)};
        SDL_UploadToGPUBuffer(copy_pass, &source, &destination, false);
        SDL_EndGPUCopyPass(copy_pass);
        if (!SDL_SubmitGPUCommandBuffer(commands))
        {
            LOG_ERROR("Cannot submit the index upload: " << SDL_GetError());
            return false;
        }
        return true;
    }

    void Renderer::logGpuInfo()
    {
        const SDL_PropertiesID props = SDL_GetGPUDeviceProperties(device);
        info.backend = SDL_GetGPUDeviceDriver(device) != nullptr ? SDL_GetGPUDeviceDriver(device) : "unknown";
        info.device = SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown");
        info.driver = std::string(SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, "unknown")) +
                      " " + SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, "");
        info.software = isSoftwareGpuName(info.device);

        // Logged on every startup, forever (ARCHITECTURE.md 1.3)
        LOG_INFO("GPU: backend=" << info.backend << " device=" << info.device << " driver=" << info.driver);
        if (info.software)
        {
            LOG_WARN("Software rendering via '"
                     << info.device << "': the real GPU driver (or its Vulkan ICD) is missing or misconfigured");
        }
    }

    TextureId Renderer::createTexture(const Image& image)
    {
        if (device == nullptr || image.empty())
        {
            LOG_ERROR("createTexture needs a live renderer and a non-empty image");
            return INVALID_TEXTURE;
        }

        SDL_GPUTextureCreateInfo texture_info = {};
        texture_info.type = SDL_GPU_TEXTURETYPE_2D;
        texture_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        texture_info.width = static_cast<Uint32>(image.width);
        texture_info.height = static_cast<Uint32>(image.height);
        texture_info.layer_count_or_depth = 1;
        texture_info.num_levels = 1;
        texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device, &texture_info);
        if (texture == nullptr)
        {
            LOG_ERROR("Cannot create a " << image.width << "x" << image.height << " texture: " << SDL_GetError());
            return INVALID_TEXTURE;
        }

        const auto byte_count = static_cast<Uint32>(image.pixels.size());
        SDL_GPUTransferBufferCreateInfo transfer_info = {};
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_info.size = byte_count;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
        void* mapped = transfer != nullptr ? SDL_MapGPUTransferBuffer(device, transfer, false) : nullptr;
        SDL_GPUCommandBuffer* commands = mapped != nullptr ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
        if (commands == nullptr)
        {
            LOG_ERROR("Cannot upload a texture: " << SDL_GetError());
            if (transfer != nullptr)
            {
                SDL_ReleaseGPUTransferBuffer(device, transfer);
            }
            SDL_ReleaseGPUTexture(device, texture);
            return INVALID_TEXTURE;
        }
        std::memcpy(mapped, image.pixels.data(), byte_count);
        SDL_UnmapGPUTransferBuffer(device, transfer);

        SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureTransferInfo source = {};
        source.transfer_buffer = transfer;
        SDL_GPUTextureRegion destination = {};
        destination.texture = texture;
        destination.w = static_cast<Uint32>(image.width);
        destination.h = static_cast<Uint32>(image.height);
        destination.d = 1;
        SDL_UploadToGPUTexture(copy_pass, &source, &destination, false);
        SDL_EndGPUCopyPass(copy_pass);
        const bool submitted = SDL_SubmitGPUCommandBuffer(commands);
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        if (!submitted)
        {
            LOG_ERROR("Cannot submit a texture upload: " << SDL_GetError());
            SDL_ReleaseGPUTexture(device, texture);
            return INVALID_TEXTURE;
        }

        textures.push_back(texture);
        return static_cast<TextureId>(textures.size());
    }

    bool Renderer::beginFrame(const Vec4& clear_color)
    {
        if (device == nullptr || frame_commands != nullptr)
        {
            LOG_ERROR("beginFrame called without a live renderer, or twice without endFrame");
            return false;
        }

        SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
        if (commands == nullptr)
        {
            LOG_ERROR("Cannot acquire a command buffer: " << SDL_GetError());
            return false;
        }

        SDL_GPUTexture* target = offscreen_target;
        if (sdl_window != nullptr)
        {
            Uint32 width = 0;
            Uint32 height = 0;
            if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, sdl_window, &target, &width, &height))
            {
                LOG_ERROR("Cannot acquire the swapchain texture: " << SDL_GetError());
                SDL_CancelGPUCommandBuffer(commands);
                return false;
            }
            if (target == nullptr)
            {
                // Minimized or otherwise not presentable right now: nothing to draw this frame
                SDL_SubmitGPUCommandBuffer(commands);
                return false;
            }
            target_width = static_cast<int>(width);
            target_height = static_cast<int>(height);
        }

        frame_commands = commands;
        frame_target = target;
        frame_clear = clear_color;
        frame_drawn = false;
        return true;
    }

    void Renderer::drawSprites(const Camera2D& camera, SpriteBatch& batch)
    {
        if (frame_commands == nullptr)
        {
            LOG_ERROR("drawSprites called outside beginFrame/endFrame");
            return;
        }
        batch.build();
        if (batch.vertices().empty())
        {
            return;
        }

        const auto vertex_bytes = static_cast<Uint32>(batch.vertices().size() * sizeof(SpriteVertex));
        void* mapped = SDL_MapGPUTransferBuffer(device, upload_buffer, true);
        if (mapped == nullptr)
        {
            LOG_ERROR("Cannot map the upload buffer: " << SDL_GetError());
            return;
        }
        std::memcpy(mapped, batch.vertices().data(), vertex_bytes);
        SDL_UnmapGPUTransferBuffer(device, upload_buffer);

        // Cycling keeps the data of earlier drawSprites calls in this frame intact
        SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(frame_commands);
        const SDL_GPUTransferBufferLocation source = {upload_buffer, 0};
        const SDL_GPUBufferRegion destination = {vertex_buffer, 0, vertex_bytes};
        SDL_UploadToGPUBuffer(copy_pass, &source, &destination, true);
        SDL_EndGPUCopyPass(copy_pass);

        SDL_GPURenderPass* pass = beginRenderPass();

        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        const SDL_GPUBufferBinding vertex_binding = {vertex_buffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vertex_binding, 1);
        const SDL_GPUBufferBinding index_binding = {index_buffer, 0};
        SDL_BindGPUIndexBuffer(pass, &index_binding, SDL_GPU_INDEXELEMENTSIZE_16BIT);

        const Mat4 view_projection = camera.viewProjection();
        SDL_PushGPUVertexUniformData(frame_commands, 0, glm::value_ptr(view_projection), sizeof(Mat4));

        for (const BatchRange& range : batch.ranges())
        {
            if (range.texture == INVALID_TEXTURE || range.texture > textures.size())
            {
                LOG_WARN("Skipping " << range.sprite_count << " sprites with an unknown texture id " << range.texture);
                continue;
            }
            const SDL_GPUTextureSamplerBinding texture_binding = {textures[range.texture - 1], sampler};
            SDL_BindGPUFragmentSamplers(pass, 0, &texture_binding, 1);
            SDL_DrawGPUIndexedPrimitives(pass, range.sprite_count * SpriteBatch::INDICES_PER_SPRITE, 1,
                                         range.first_sprite * SpriteBatch::INDICES_PER_SPRITE, 0, 0);
        }
        SDL_EndGPURenderPass(pass);
    }

    // Starts a pass over the frame's target: the first one of a frame clears it, later ones keep it
    SDL_GPURenderPass* Renderer::beginRenderPass()
    {
        SDL_GPUColorTargetInfo color_target = {};
        color_target.texture = frame_target;
        color_target.clear_color = {frame_clear.r, frame_clear.g, frame_clear.b, frame_clear.a};
        color_target.load_op = frame_drawn ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
        color_target.store_op = SDL_GPU_STOREOP_STORE;
        frame_drawn = true;
        return SDL_BeginGPURenderPass(frame_commands, &color_target, 1, nullptr);
    }

    void Renderer::runClearPass()
    {
        SDL_EndGPURenderPass(beginRenderPass());
    }

    void Renderer::drawOverlay(RenderOverlay& overlay)
    {
        if (frame_commands == nullptr)
        {
            LOG_ERROR("drawOverlay called outside beginFrame/endFrame");
            return;
        }
        overlay.prepare(frame_commands);
        SDL_GPURenderPass* pass = beginRenderPass();
        overlay.render(frame_commands, pass);
        SDL_EndGPURenderPass(pass);
    }

    void Renderer::endFrame()
    {
        if (frame_commands == nullptr)
        {
            LOG_ERROR("endFrame called without a successful beginFrame");
            return;
        }
        if (!frame_drawn)
        {
            runClearPass();
        }
        if (!SDL_SubmitGPUCommandBuffer(frame_commands))
        {
            LOG_ERROR("Cannot submit the frame: " << SDL_GetError());
        }
        if (sdl_window == nullptr)
        {
            SDL_WaitForGPUIdle(device);
        }
        frame_commands = nullptr;
        frame_target = nullptr;
    }

    WindowSize Renderer::targetSize() const
    {
        return {target_width, target_height};
    }

    Image Renderer::readPixels()
    {
        if (offscreen_target == nullptr || frame_commands != nullptr)
        {
            LOG_ERROR("readPixels works only on an off-screen renderer, between frames");
            return {};
        }

        const Uint32 width = static_cast<Uint32>(target_width);
        const Uint32 height = static_cast<Uint32>(target_height);
        const Uint32 byte_count = width * height * BYTES_PER_PIXEL;

        SDL_GPUTransferBufferCreateInfo transfer_info = {};
        transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        transfer_info.size = byte_count;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
        SDL_GPUCommandBuffer* commands = transfer != nullptr ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
        if (commands == nullptr)
        {
            LOG_ERROR("Cannot read back the frame: " << SDL_GetError());
            if (transfer != nullptr)
            {
                SDL_ReleaseGPUTransferBuffer(device, transfer);
            }
            return {};
        }

        SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(commands);
        SDL_GPUTextureRegion source = {};
        source.texture = offscreen_target;
        source.w = width;
        source.h = height;
        source.d = 1;
        SDL_GPUTextureTransferInfo destination = {};
        destination.transfer_buffer = transfer;
        destination.pixels_per_row = width;
        destination.rows_per_layer = height;
        SDL_DownloadFromGPUTexture(copy_pass, &source, &destination);
        SDL_EndGPUCopyPass(copy_pass);

        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
        if (fence == nullptr)
        {
            LOG_ERROR("Cannot submit the read-back: " << SDL_GetError());
            SDL_ReleaseGPUTransferBuffer(device, transfer);
            return {};
        }
        SDL_WaitForGPUFences(device, true, &fence, 1);
        SDL_ReleaseGPUFence(device, fence);

        Image image;
        const void* mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
        if (mapped != nullptr)
        {
            image.width = target_width;
            image.height = target_height;
            image.pixels.resize(byte_count);
            std::memcpy(image.pixels.data(), mapped, byte_count);
            SDL_UnmapGPUTransferBuffer(device, transfer);
        }
        else
        {
            LOG_ERROR("Cannot map the read-back buffer: " << SDL_GetError());
        }
        SDL_ReleaseGPUTransferBuffer(device, transfer);
        return image;
    }

    SDL_GPUDevice* Renderer::gpuDevice() const
    {
        return device;
    }

    unsigned int Renderer::targetFormat() const
    {
        return target_format;
    }

    const GpuInfo& Renderer::gpuInfo() const
    {
        return info;
    }

    bool Renderer::isOffscreen() const
    {
        return sdl_window == nullptr;
    }

    void Renderer::shutdown()
    {
        if (device == nullptr)
        {
            return;
        }
        if (frame_commands != nullptr)
        {
            SDL_SubmitGPUCommandBuffer(frame_commands);
            frame_commands = nullptr;
        }
        SDL_WaitForGPUIdle(device);

        // Reverse order of creation
        for (SDL_GPUTexture* texture : textures)
        {
            SDL_ReleaseGPUTexture(device, texture);
        }
        textures.clear();
        if (upload_buffer != nullptr)
        {
            SDL_ReleaseGPUTransferBuffer(device, upload_buffer);
        }
        if (index_buffer != nullptr)
        {
            SDL_ReleaseGPUBuffer(device, index_buffer);
        }
        if (vertex_buffer != nullptr)
        {
            SDL_ReleaseGPUBuffer(device, vertex_buffer);
        }
        if (sampler != nullptr)
        {
            SDL_ReleaseGPUSampler(device, sampler);
        }
        if (pipeline != nullptr)
        {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        }
        if (fragment_shader != nullptr)
        {
            SDL_ReleaseGPUShader(device, fragment_shader);
        }
        if (vertex_shader != nullptr)
        {
            SDL_ReleaseGPUShader(device, vertex_shader);
        }
        if (offscreen_target != nullptr)
        {
            SDL_ReleaseGPUTexture(device, offscreen_target);
        }
        if (window_claimed)
        {
            SDL_ReleaseWindowFromGPUDevice(device, sdl_window);
        }
        SDL_DestroyGPUDevice(device);

        upload_buffer = nullptr;
        index_buffer = nullptr;
        vertex_buffer = nullptr;
        sampler = nullptr;
        pipeline = nullptr;
        fragment_shader = nullptr;
        vertex_shader = nullptr;
        offscreen_target = nullptr;
        window_claimed = false;
        device = nullptr;
    }
} // namespace ns_2f2d
