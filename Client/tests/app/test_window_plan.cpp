#include "Platform/WindowPlan.h"

#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"

#include <gtest/gtest.h>

#include <array>
#include <optional>

// The window Main opens (ADR 0031): a framed window, borderless over the desktop or exclusive fullscreen, at a size
// the anchored layout can draw and no larger than 1920 × 1080.
namespace
{
using Client::Platform::DisplayMode;
using Client::Platform::ParseDisplayMode;
using Client::Platform::Resolution;
using Client::Platform::WindowPlanFor;

constexpr std::array<Resolution, 4> Monitor{{{2560, 1440}, {1920, 1080}, {1280, 720}, {720, 400}}};
constexpr Resolution Desktop{2560, 1440};
constexpr Resolution FullHdDesktop{1920, 1080};

TEST(WindowPlan, WindowedTakesAValidSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Windowed, {1920, 1080}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Windowed);
    EXPECT_EQ(plan.Value().size, (Resolution{1920, 1080}));
    EXPECT_EQ(plan.Value().aboveTheMaximum, std::nullopt);
}

TEST(WindowPlan, BorderlessIgnoresConfigSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Borderless, {800, 600}, FullHdDesktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Borderless);
    EXPECT_EQ(plan.Value().size, FullHdDesktop);
}

TEST(WindowPlan, AboveTheMaximumWindowedTakesTheCappedSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Windowed, {2560, 1440}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Windowed);
    EXPECT_EQ(plan.Value().size, (Resolution{1920, 1080}));
    EXPECT_EQ(plan.Value().aboveTheMaximum, (Resolution{2560, 1440}));
}

TEST(WindowPlan, AboveTheMaximumFullscreenTakesTheCappedSize)
{
    const auto plan = WindowPlanFor(DisplayMode::Fullscreen, {3840, 2160}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Fullscreen);
    EXPECT_EQ(plan.Value().size, (Resolution{1920, 1080}));
}

TEST(WindowPlan, BorderlessOnADesktopAboveTheMaximumGoesFullscreen)
{
    const auto plan = WindowPlanFor(DisplayMode::Borderless, {800, 600}, Desktop, Monitor);
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Fullscreen);
    EXPECT_EQ(plan.Value().size, (Resolution{1920, 1080}));
    EXPECT_EQ(plan.Value().aboveTheMaximum, Desktop);
}

TEST(WindowPlan, BorderlessAtAnOriginalSize)
{
    constexpr Resolution OldDesktop{1280, 1024};
    const auto plan = WindowPlanFor(DisplayMode::Borderless, {800, 600}, OldDesktop, std::array{OldDesktop});
    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().size, OldDesktop);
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
    EXPECT_EQ(plan.Error(), "720 × 400 is not a valid size for windowed: the common ones and the monitor's from "
                            "640 × 480 to 1920 × 1080 (640 × 480, 800 × 600, 1024 × 768, 1280 × 720, 1280 × 800, "
                            "1280 × 1024, 1366 × 768, 1440 × 900, 1600 × 900, 1680 × 1050, 1920 × 1080)");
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
