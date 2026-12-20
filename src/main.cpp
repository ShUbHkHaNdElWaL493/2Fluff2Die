#include "logger/logger.hpp"

int main()
{
    ns_2f2d::Logger::get().init(ns_2f2d::LogLevel::DEBUG, true);
    ns_2f2d::Logger::installCrashHandlers();

    LOG_INFO("Hello World!");
    LOG_DEBUG("Debug value: " << 42);
    LOG_WARN("Message with a \"quote\" and a\nnewline");
    LOG_ERROR("Error test");

    ns_2f2d::Logger::get().shutdown();
    return 0;
}
