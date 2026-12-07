#include "Platform/WindowPlan.h"

#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Render/ScreenLayout.h"

#include <gtest/gtest.h>

#include <array>
#include <optional>

// The window Main opens (ADR 0031): a framed window, borderless over the desktop or exclusive fullscreen, at a size
// the anchored layout can draw.
namespace
{
using Client::Platform::DisplayMode;
using Client::Platform::ParseDisplayMode;
using Client::Platform::Resolution;
using Client::Platform::WindowPlanFor;

constexpr std::array<Resolution, 4> Monitor{{{2560, 1440}, {1920, 1080}, {1280, 720}, {720, 400}}};
constexpr Resolution Desktop{2560, 1440};

TEST(WindowPlan, WindowedTakesAValidSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Windowed, {1920, 1080}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Windowed);
    EXPECT_EQ(plan.Value().size, (Resolution{1920, 1080}));
}

TEST(WindowPlan, BorderlessIgnoresConfigSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Borderless, {800, 600}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().size, Desktop);
}

TEST(WindowPlan, BorderlessAtAnOriginalSize)
{
    constexpr Resolution OldDesktop{1280, 1024};
    const auto plan = WindowPlanFor(DisplayMode::Borderless, {800, 600}, OldDesktop, std::array{OldDesktop});
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().size, OldDesktop);
    EXPECT_EQ(Client::Render::ScreenLayout::For({OldDesktop.width, OldDesktop.height}).Kind(),
              Client::Render::LayoutKind::Original);
}

TEST(WindowPlan, BorderlessNeedsTheDesktop)
{
    EXPECT_FALSE(WindowPlanFor(DisplayMode::Borderless, {800, 600}, std::nullopt, Monitor).HasValue());
}

TEST(WindowPlan, FullscreenTakesAValidSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Fullscreen, {1920, 1080}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Fullscreen);
    EXPECT_EQ(plan.Value().size, (Resolution{1920, 1080}));
}

TEST(WindowPlan, RefusesBelowReference)
{
    const auto plan = WindowPlanFor(DisplayMode::Windowed, {720, 400}, Desktop, Monitor);
    ASSERT_FALSE(plan.HasValue());
    EXPECT_EQ(plan.Error(), "720 × 400 is not a valid size for windowed: the original's and the monitor's from "
                            "640 × 480 (640 × 480, 800 × 600, 1024 × 768, 1280 × 720, 1280 × 1024, 1600 × 1200, "
                            "1920 × 1080, 2560 × 1440)");
}

TEST(WindowPlan, RefusesADesktopBelowReference)
{
    EXPECT_FALSE(WindowPlanFor(DisplayMode::Borderless, {800, 600}, Resolution{720, 400}, Monitor).HasValue());
}

TEST(WindowPlan, RefusesAnInvalidSize)
{
    EXPECT_FALSE(WindowPlanFor(DisplayMode::Windowed, {1000, 700}, Desktop, Monitor).HasValue());
    EXPECT_FALSE(WindowPlanFor(DisplayMode::Fullscreen, {1000, 700}, Desktop, Monitor).HasValue());
}

TEST(DisplayModeTest, ParsesTheThreeInAnyCase)
{
    EXPECT_EQ(ParseDisplayMode("windowed"), DisplayMode::Windowed);
    EXPECT_EQ(ParseDisplayMode("Borderless"), DisplayMode::Borderless);
    EXPECT_EQ(ParseDisplayMode("FULLSCREEN"), DisplayMode::Fullscreen);
    EXPECT_EQ(ParseDisplayMode("window"), std::nullopt);
    EXPECT_EQ(ParseDisplayMode(""), std::nullopt);
}

TEST(DisplayModeTest, NamesRoundTrip)
{
    for (const DisplayMode mode : {DisplayMode::Windowed, DisplayMode::Borderless, DisplayMode::Fullscreen})
        EXPECT_EQ(ParseDisplayMode(Client::Platform::DisplayModeName(mode)), mode);
}
} // namespace
