#include "Gui/OptionsPanelWindow.h"

#include "Core/PixelSize.h"
#include "Gui/ClientSettings.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "support/OptionsPanelHost.h"

#include <gtest/gtest.h>

#include <span>
#include <vector>

// The options panel's window as the scenes hold it, over the GUI host as Main makes it.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize Screen{640, 480};
constexpr Core::PixelSize Wider{800, 600};

class NoTarget final : public OptionsTarget
{
public:
    void ApplyOption(const OptionsEvent& /*event*/) override {}
    void SetBarDragons(Ui::BarDragons /*dragons*/) override {}
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override {}
};

// Two sizes, the second one the config's.
class FakeSettings final : public IClientSettings
{
public:
    [[nodiscard]] std::vector<Platform::Resolution> Sizes() const override
    {
        return {{640, 480}, {800, 600}};
    }
    void Fill(OptionsView& view) const override
    {
        view.resolution = 1;
    }
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override {}
    void Save(const OptionsView& /*view*/, std::span<const SettingChange> /*changes*/) override {}
};

OptionsView JuegoView()
{
    OptionsView view;
    view.tab = static_cast<int>(OptionsTab::Juego);
    return view;
}

class OptionsPanelWindowTest : public ::testing::Test
{
protected:
    Tests::OptionsPanelHost m_gui{Screen};
    NoTarget m_target;
    FakeSettings m_settings;
};

TEST_F(OptionsPanelWindowTest, OpensTheOptionsDocument)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    window.Open(OptionsView{}, m_target, Screen);

    EXPECT_TRUE(window.IsOpen());
    EXPECT_TRUE(m_gui.PanelOpen());
}

TEST_F(OptionsPanelWindowTest, TheSettingsFillTheClientsOptions)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    window.Open(OptionsView{}, m_target, Screen);

    ASSERT_NE(window.View(), nullptr);
    EXPECT_EQ(window.View()->resolution, 1);
}

TEST_F(OptionsPanelWindowTest, WithoutSettingsItOffersOnlyTheScreensSize)
{
    OptionsPanelWindow window(m_gui.host.get(), nullptr, m_gui.log);

    window.Open(OptionsView{}, m_target, Screen);

    ASSERT_NE(window.View(), nullptr);
    EXPECT_EQ(window.View()->resolutions.size(), 1u);
    EXPECT_EQ(window.View()->resolution, 0);
}

TEST_F(OptionsPanelWindowTest, WithoutAHostItNeverOpens)
{
    OptionsPanelWindow window(nullptr, &m_settings, m_gui.log);

    window.Open(OptionsView{}, m_target, Screen);

    EXPECT_FALSE(window.IsOpen());
    EXPECT_EQ(window.View(), nullptr);
}

TEST_F(OptionsPanelWindowTest, ASecondOpenKeepsTheFirst)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(JuegoView(), m_target, Screen);

    window.Open(OptionsView{}, m_target, Screen);

    ASSERT_NE(window.View(), nullptr);
    EXPECT_EQ(window.View()->tab, static_cast<int>(OptionsTab::Juego));
}

TEST_F(OptionsPanelWindowTest, AStepWithoutActionsKeepsItOpen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    EXPECT_FALSE(window.Step(Screen));

    EXPECT_TRUE(window.IsOpen());
}

TEST_F(OptionsPanelWindowTest, CloseClosesItsHostWindow)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    window.Close();

    EXPECT_FALSE(window.IsOpen());
    EXPECT_FALSE(m_gui.PanelOpen());
}

// R29: the host's window goes before the model and the panel it reads.
TEST_F(OptionsPanelWindowTest, ItsHostWindowClosesWithIt)
{
    {
        OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
        window.Open(OptionsView{}, m_target, Screen);
    }

    EXPECT_FALSE(m_gui.PanelOpen());
}

// R29: a new screen size while it is open builds it again on that size, on the tab it showed.
TEST_F(OptionsPanelWindowTest, ANewScreenSizeKeepsTheTab)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(JuegoView(), m_target, Screen);

    EXPECT_FALSE(window.Step(Wider));

    ASSERT_NE(window.View(), nullptr);
    EXPECT_EQ(window.View()->tab, static_cast<int>(OptionsTab::Juego));
    EXPECT_TRUE(m_gui.PanelOpen());
}
} // namespace
} // namespace Client::GameGui
