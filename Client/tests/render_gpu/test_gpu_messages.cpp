#include "support/GpuTestContext.h"

#include <SDL3/SDL_log.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace Client::Tests
{
TEST(GpuMessagesTest, KeepsTheGpuWarningsAndErrors)
{
    GpuMessages messages;

    SDL_LogWarn(SDL_LOG_CATEGORY_GPU, "a");
    SDL_LogError(SDL_LOG_CATEGORY_GPU, "b");
    SDL_LogInfo(SDL_LOG_CATEGORY_GPU, "c");
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "d");

    EXPECT_EQ(messages.Messages(), (std::vector<std::string>{"a", "b"}));
}

TEST(GpuMessagesTest, IgnoresTheMachinesWarnings)
{
    GpuMessages messages;

    SDL_LogWarn(SDL_LOG_CATEGORY_GPU,
                "WinPixEventRuntime.dll is not available. It is required for SDL_Push/PopGPUDebugGroup");
    SDL_LogWarn(SDL_LOG_CATEGORY_GPU,
                "CheckFeatureSupport for UnrestrictedBufferTextureCopyPitchSupported failed. You may need");
    SDL_LogWarn(SDL_LOG_CATEGORY_GPU, "something else");

    EXPECT_EQ(messages.Messages(), (std::vector<std::string>{"something else"}));
}

TEST(GpuMessagesTest, RestoresSdlsLogSettingsWhenDestroyed)
{
    const SDL_LogPriority priorityBefore = SDL_GetLogPriority(SDL_LOG_CATEGORY_GPU);
    SDL_LogOutputFunction outputBefore = nullptr;
    void* userDataBefore = nullptr;
    SDL_GetLogOutputFunction(&outputBefore, &userDataBefore);

    {
        GpuMessages messages;
    }

    SDL_LogOutputFunction outputAfter = nullptr;
    void* userDataAfter = nullptr;
    SDL_GetLogOutputFunction(&outputAfter, &userDataAfter);
    EXPECT_EQ(SDL_GetLogPriority(SDL_LOG_CATEGORY_GPU), priorityBefore);
    EXPECT_EQ(outputAfter, outputBefore);
    EXPECT_EQ(userDataAfter, userDataBefore);
}
} // namespace Client::Tests
