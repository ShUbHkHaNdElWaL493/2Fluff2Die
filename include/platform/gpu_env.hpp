#pragma once

#include <filesystem>

namespace ns_2f2d
{
    /**
     * NVIDIA's Vulkan driver crashes inside the driver (an X "BadMatch" from NV-GLX, or a segfault) when
     * NVIDIA render offload is only half configured. The common way to get there is exporting just
     *
     *     __NV_PRIME_RENDER_OFFLOAD=1          (and __GLX_VENDOR_LIBRARY_NAME=nvidia, for OpenGL)
     *
     * in a shell profile. Vulkan also needs the layer variable, and offload is the documented way to
     * present from an NVIDIA GPU on a hybrid laptop whose desktop runs on the other GPU:
     *
     *     __VK_LAYER_NV_optimus=NVIDIA_only
     *
     * Both are read by the Vulkan loader when the GPU device is created.
     *
     * Call this once at startup, before Platform::create() and Renderer::create(). It does nothing unless
     * `enabled` is true, the OS is Linux, and the NVIDIA kernel driver is loaded (nvidia_proc_dir exists).
     * A variable that is already set is never changed, so the user can always override it.
     *
     * Returns true if it set at least one variable (and logs which).
     */
    bool applyNvidiaOffload(bool enabled, const std::filesystem::path& nvidia_proc_dir = "/proc/driver/nvidia");
} // namespace ns_2f2d
