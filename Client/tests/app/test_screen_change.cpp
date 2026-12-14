#include "App/ScreenChange.h"

#include "App/IScreen.h"
#include "Core/Expected.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/WindowPlan.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

// The options' resolution and display mode while the game runs: planned with the start's rules on what the display
// offers, then handed to the window.
namespace
{
using Client::App::ChangeTheScreen;
using Client::App::DisplayOffer;
using Client::App::IScreen;
using Client::Core::Status;
using Client::Platform::DisplayMode;
using Client::Platform::Resolution;
using Client::Platform::WindowPlan;

constexpr Resolution FullHd{1920, 1080};

class FakeScreen final : public IScreen
{
public:
    explicit FakeScreen(DisplayOffer offer) : m_offer(std::move(offer)) {}

    [[nodiscard]] DisplayOffer ReadDisplay() const override
    {
        return m_offer;
    }

    [[nodiscard]] Status ChangeScreen(const WindowPlan& plan) override
    {
        m_changes.push_back(plan);
        return m_answer;
    }

    void Refuse(const std::string& error)
    {
        m_answer = Client::Core::Unexpected(error);
    }

    [[nodiscard]] const std::vector<WindowPlan>& Changes() const
    {
        return m_changes;
    }

private:
    DisplayOffer m_offer;
    Status m_answer;
    std::vector<WindowPlan> m_changes;
};

FakeScreen FullHdMonitor()
{
    return FakeScreen(DisplayOffer{.monitorModes = {FullHd, {1280, 720}}, .desktop = FullHd});
}

TEST(ScreenChangeTest, AValidSizeGoesToTheWindow)
{
    FakeScreen screen = FullHdMonitor();

    const auto plan = ChangeTheScreen(screen, {1600, 900}, DisplayMode::Windowed);

    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Windowed);
    EXPECT_EQ(plan.Value().size, (Resolution{1600, 900}));
    ASSERT_EQ(screen.Changes().size(), 1U);
    EXPECT_EQ(screen.Changes().front().size, (Resolution{1600, 900}));
}

TEST(ScreenChangeTest, ASizeAboveTheMaximumTakesTheCappedSize)
{
    constexpr Resolution Wide{2560, 1440};
    FakeScreen screen(DisplayOffer{.monitorModes = {Wide, FullHd}, .desktop = Wide});

    const auto plan = ChangeTheScreen(screen, Wide, DisplayMode::Windowed);

    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().size, FullHd);
    EXPECT_EQ(plan.Value().aboveTheMaximum, Wide);
    ASSERT_EQ(screen.Changes().size(), 1U);
    EXPECT_EQ(screen.Changes().front().size, FullHd);
}

TEST(ScreenChangeTest, BorderlessTakesTheDesktopsSize)
{
    FakeScreen screen = FullHdMonitor();

    const auto plan = ChangeTheScreen(screen, {800, 600}, DisplayMode::Borderless);

    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().mode, DisplayMode::Borderless);
    EXPECT_EQ(plan.Value().size, FullHd);
}

TEST(ScreenChangeTest, AnInvalidSizeIsNamedAndNeverReachesTheWindow)
{
    FakeScreen screen = FullHdMonitor();

    const auto plan = ChangeTheScreen(screen, {1000, 700}, DisplayMode::Windowed);

    ASSERT_FALSE(plan.HasValue());
    EXPECT_NE(plan.Error().find("1000 × 700 is not a valid size for windowed"), std::string::npos) << plan.Error();
    EXPECT_TRUE(screen.Changes().empty());
}

TEST(ScreenChangeTest, ReturnsTheWindowsRefusal)
{
    FakeScreen screen = FullHdMonitor();
    screen.Refuse("the display has no mode for fullscreen");

    const auto plan = ChangeTheScreen(screen, FullHd, DisplayMode::Fullscreen);

    ASSERT_FALSE(plan.HasValue());
    EXPECT_EQ(plan.Error(), "the display has no mode for fullscreen");
}

TEST(ScreenChangeTest, TheMonitorsOwnModeIsValid)
{
    constexpr Resolution OwnMode{1600, 1024};
    FakeScreen screen(DisplayOffer{.monitorModes = {FullHd, OwnMode}, .desktop = FullHd});

    const auto plan = ChangeTheScreen(screen, OwnMode, DisplayMode::Windowed);

    ASSERT_TRUE(plan.HasValue()) << plan.Error();
    EXPECT_EQ(plan.Value().size, OwnMode);
}
} // namespace
