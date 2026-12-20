#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <system_error>

#include "platform/gpu_env.hpp"

// The offload variables are only set on Linux, so these tests only exist there
#ifdef __linux__

using ns_2f2d::applyNvidiaOffload;

namespace
{
    constexpr const char* PRIME_VAR = "__NV_PRIME_RENDER_OFFLOAD";
    constexpr const char* LAYER_VAR = "__VK_LAYER_NV_optimus";

    std::optional<std::string> readEnv(const char* name)
    {
        const char* value = std::getenv(name);
        return value != nullptr ? std::optional<std::string>(value) : std::nullopt;
    }

    void restoreEnv(const char* name, const std::optional<std::string>& value)
    {
        if (value.has_value())
        {
            setenv(name, value->c_str(), 1);
        }
        else
        {
            unsetenv(name);
        }
    }

    // Starts every test with both variables unset and puts the real values back afterwards;
    // a temp directory stands in for /proc/driver/nvidia
    class GpuEnvTest : public ::testing::Test
    {
        protected:

            void SetUp() override
            {
                saved_prime = readEnv(PRIME_VAR);
                saved_layer = readEnv(LAYER_VAR);
                unsetenv(PRIME_VAR);
                unsetenv(LAYER_VAR);
                fake_nvidia_dir = std::filesystem::temp_directory_path() /
                                  ("f2d_gpu_env_test_" + std::to_string(std::random_device{}()));
                std::filesystem::create_directories(fake_nvidia_dir);
            }

            void TearDown() override
            {
                restoreEnv(PRIME_VAR, saved_prime);
                restoreEnv(LAYER_VAR, saved_layer);
                std::error_code ec;
                std::filesystem::remove_all(fake_nvidia_dir, ec);
            }

            std::filesystem::path missingDir() const
            {
                return fake_nvidia_dir / "does_not_exist";
            }

            std::filesystem::path fake_nvidia_dir;
            std::optional<std::string> saved_prime;
            std::optional<std::string> saved_layer;
    };
} // namespace

TEST_F(GpuEnvTest, SetsBothVariablesWhenAnNvidiaDriverIsLoaded)
{
    EXPECT_TRUE(applyNvidiaOffload(true, fake_nvidia_dir));

    EXPECT_EQ(readEnv(PRIME_VAR), "1");
    EXPECT_EQ(readEnv(LAYER_VAR), "NVIDIA_only");
}

TEST_F(GpuEnvTest, DoesNothingWithoutAnNvidiaDriver)
{
    EXPECT_FALSE(applyNvidiaOffload(true, missingDir()));

    EXPECT_FALSE(readEnv(PRIME_VAR).has_value());
    EXPECT_FALSE(readEnv(LAYER_VAR).has_value());
}

TEST_F(GpuEnvTest, DoesNothingWhenDisabledInTheConfig)
{
    EXPECT_FALSE(applyNvidiaOffload(false, fake_nvidia_dir));

    EXPECT_FALSE(readEnv(PRIME_VAR).has_value());
    EXPECT_FALSE(readEnv(LAYER_VAR).has_value());
}

TEST_F(GpuEnvTest, NeverOverridesAValueTheUserSet)
{
    setenv(PRIME_VAR, "0", 1); // the user explicitly turned offload off

    EXPECT_TRUE(applyNvidiaOffload(true, fake_nvidia_dir)); // the other variable was still free
    EXPECT_EQ(readEnv(PRIME_VAR), "0");
    EXPECT_EQ(readEnv(LAYER_VAR), "NVIDIA_only");
}

TEST_F(GpuEnvTest, ReportsNoChangeWhenEverythingIsAlreadySet)
{
    setenv(PRIME_VAR, "1", 1);
    setenv(LAYER_VAR, "custom", 1);

    EXPECT_FALSE(applyNvidiaOffload(true, fake_nvidia_dir));
    EXPECT_EQ(readEnv(LAYER_VAR), "custom");
}

TEST_F(GpuEnvTest, CallingItTwiceChangesNothingTheSecondTime)
{
    EXPECT_TRUE(applyNvidiaOffload(true, fake_nvidia_dir));
    EXPECT_FALSE(applyNvidiaOffload(true, fake_nvidia_dir));
}

#endif // __linux__
