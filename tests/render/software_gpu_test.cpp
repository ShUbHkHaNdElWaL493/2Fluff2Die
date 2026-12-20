#include <gtest/gtest.h>

#include "core/config.hpp"
#include "render/renderer.hpp"

using ns_2f2d::Config;
using ns_2f2d::isSoftwareGpuName;
using ns_2f2d::RenderSettings;

TEST(SoftwareGpuTest, CpuRasterizersAreRecognized)
{
    EXPECT_TRUE(isSoftwareGpuName("llvmpipe (LLVM 20.1.2, 256 bits)"));
    EXPECT_TRUE(isSoftwareGpuName("Mesa Lavapipe"));
    EXPECT_TRUE(isSoftwareGpuName("SwiftShader Device (Subzero)"));
    EXPECT_TRUE(isSoftwareGpuName("Microsoft Basic Render Driver"));
    EXPECT_TRUE(isSoftwareGpuName("LLVMPIPE")); // case does not matter
}

TEST(SoftwareGpuTest, RealGpusAreNotFlagged)
{
    EXPECT_FALSE(isSoftwareGpuName("NVIDIA GeForce RTX 4070 Laptop GPU"));
    EXPECT_FALSE(isSoftwareGpuName("Intel(R) Graphics (RPL-S)"));
    EXPECT_FALSE(isSoftwareGpuName("AMD Radeon RX 7800 XT (RADV NAVI32)"));
    EXPECT_FALSE(isSoftwareGpuName("Apple M2"));
    EXPECT_FALSE(isSoftwareGpuName(""));
}

TEST(RenderSettingsTest, FromConfigUsesValuesAndFallsBack)
{
    Config config;
    config.loadString("[render]\n"
                      "vsync = false\n"
                      "gpu_debug = true\n");
    const RenderSettings settings = RenderSettings::fromConfig(config);
    EXPECT_FALSE(settings.vsync);
    EXPECT_TRUE(settings.gpu_debug);

    const RenderSettings defaults = RenderSettings::fromConfig(Config{});
    EXPECT_TRUE(defaults.vsync);
}
