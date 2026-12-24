#include "Platform/VSyncMode.h"
#include "Render/Gpu/PresentMode.h"

#include <SDL3/SDL_gpu.h>
#include <gtest/gtest.h>

namespace Client::Render::Gpu
{
namespace
{
constexpr PresentModeSupport Everything{.mailbox = true, .immediate = true};
constexpr PresentModeSupport OnlyImmediate{.mailbox = false, .immediate = true};
constexpr PresentModeSupport Neither{};
} // namespace

TEST(PresentModeTest, OnIsVSync)
{
    const PresentModeChoice choice = PresentModeFor(Platform::VSyncMode::On, Everything);

    EXPECT_EQ(choice.mode, SDL_GPU_PRESENTMODE_VSYNC);
    EXPECT_TRUE(choice.note.empty());
}

TEST(PresentModeTest, OffPrefersMailbox)
{
    const PresentModeChoice choice = PresentModeFor(Platform::VSyncMode::Off, Everything);

    EXPECT_EQ(choice.mode, SDL_GPU_PRESENTMODE_MAILBOX);
    EXPECT_TRUE(choice.note.empty());
}

TEST(PresentModeTest, OffFallsBackToImmediate)
{
    const PresentModeChoice choice = PresentModeFor(Platform::VSyncMode::Off, OnlyImmediate);

    EXPECT_EQ(choice.mode, SDL_GPU_PRESENTMODE_IMMEDIATE);
    EXPECT_TRUE(choice.note.empty());
}

TEST(PresentModeTest, OffWithNeitherIsVSync)
{
    const PresentModeChoice choice = PresentModeFor(Platform::VSyncMode::Off, Neither);

    EXPECT_EQ(choice.mode, SDL_GPU_PRESENTMODE_VSYNC);
    EXPECT_FALSE(choice.note.empty());
}

TEST(PresentModeTest, AdaptiveIsVSyncWithANote)
{
    const PresentModeChoice choice = PresentModeFor(Platform::VSyncMode::Adaptive, Everything);

    EXPECT_EQ(choice.mode, SDL_GPU_PRESENTMODE_VSYNC);
    EXPECT_FALSE(choice.note.empty());
}
} // namespace Client::Render::Gpu
