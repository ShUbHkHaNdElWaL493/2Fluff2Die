#include "platform/gpu_env.hpp"

#include <cstdlib>
#include <system_error>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        struct EnvVar
        {
                const char* name;
                const char* value;
        };

        constexpr EnvVar OFFLOAD_VARS[] = {
            {"__NV_PRIME_RENDER_OFFLOAD", "1"},
            {"__VK_LAYER_NV_optimus", "NVIDIA_only"},
        };
    } // namespace

#ifdef __linux__
    bool applyNvidiaOffload(bool enabled, const std::filesystem::path& nvidia_proc_dir)
    {
        if (!enabled)
        {
            return false;
        }
        std::error_code ec;
        if (!std::filesystem::exists(nvidia_proc_dir, ec) || ec)
        {
            return false; // no NVIDIA kernel driver: nothing to offload to
        }

        bool changed = false;
        for (const EnvVar& var : OFFLOAD_VARS)
        {
            if (std::getenv(var.name) != nullptr)
            {
                continue; // the user (or a launcher) already decided
            }
            if (setenv(var.name, var.value, 0) == 0)
            {
                LOG_INFO("NVIDIA GPU detected: set " << var.name << "=" << var.value << " (render.nvidia_offload)");
                changed = true;
            }
            else
            {
                LOG_WARN("Cannot set " << var.name);
            }
        }
        return changed;
    }
#else
    bool applyNvidiaOffload(bool /*enabled*/, const std::filesystem::path& /*nvidia_proc_dir*/)
    {
        return false; // only Linux hybrid setups need this
    }
#endif
} // namespace ns_2f2d
