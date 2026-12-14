#include "Gui/OptionsPanelWindow.h"

#include "Core/PixelSize.h"
#include "Gui/ClientSettings.h"
#include "Gui/GuiHost.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "support/OptionsPanelHost.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

// The options panel's window as the scenes hold it, over the GUI host as Main makes it.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize Screen{640, 480};
constexpr Core::PixelSize Wider{800, 600};

// Counts what reaches the game. With no audio and a window that cannot change, those wait for the next start.
class CountingTarget final : public OptionsTarget
{
public:
    void ApplyOption(const OptionsEvent& /*event*/) override
    {
        ++calls;
    }
    void SetBarDragons(Ui::BarDragons /*dragons*/) override
    {
        ++calls;
    }
    void SetVSync(bool /*on*/) override
    {
        ++calls;
    }
    void SetFpsLimit(int /*fps*/) override
    {
        ++calls;
    }
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override
    {
        ++calls;
    }
    bool SetSounds(bool /*on*/) override
    {
        ++calls;
        return false;
    }
    bool SetMusic(bool /*on*/) override
    {
        ++calls;
        return false;
    }
    bool SetScreen(Platform::Resolution /*size*/, int /*displayMode*/) override
    {
        ++calls;
        return false;
    }
    bool SetInterfaceSize(int /*percent*/) override
    {
        ++calls;
        return false;
    }

    int calls = 0;
};

// Two sizes, the second one the config's; each save written down.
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
    bool SetSounds(bool /*on*/) override
    {
        return false;
    }
    bool SetMusic(bool /*on*/) override
    {
        return false;
    }
    bool SetScreen(Platform::Resolution /*size*/, int /*displayMode*/) override
    {
        return false;
    }
    bool SetInterfaceSize(int /*percent*/) override
    {
        return false;
    }
    void Save(const OptionsView& /*view*/, std::span<const SettingChange> changes) override
    {
        saves.emplace_back(changes.begin(), changes.end());
    }

    std::vector<std::vector<SettingChange>> saves;
};

// The panel's controls at 640 × 480 and 100 %, where a reference unit is a pixel: the panel's top left is (170, 84.4)
// on the Hud canvas (opciones.rcss), and these are the middles of its controls.
struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};
constexpr Point GraficosTab{288.3f, 123.6f};
constexpr Point SonidoTab{351.7f, 123.6f};
// The item glow's first three segments, 0 to 2, on the graphics tab.
constexpr std::array<Point, 3> GlowSegments{{{340.8f, 198.2f}, {365.0f, 198.2f}, {389.2f, 198.2f}}};
// Efectos' check on Sonido.
constexpr Point SoundsCheck{441.7f, 175.3f};
// Cerrar, which the tests' skin makes Aceptar (Tests::AcceptingSkinFiles).
constexpr Point AceptarButton{320.0f, 281.1f};
// The X at the panel's top right, which cancels.
constexpr Point CloseMark{417.5f, 96.1f};
// The resolution's field on Pantalla, which opens its list.
constexpr Point ResolutionField{393.3f, 153.2f};

constexpr std::string_view RestartLine = "[info] opciones: lo guardado se aplica al reiniciar el juego";

OptionsView JuegoView()
{
    OptionsView view;
    view.tab = static_cast<int>(OptionsTab::Juego);
    return view;
}

class OptionsPanelWindowTest : public ::testing::Test
{
protected:
    // A frame of the scenes: the host updated, then the panel's step.
    void Step(OptionsPanelWindow& window)
    {
        m_gui.host->Update();
        static_cast<void>(window.Step(Screen));
    }

    void Offer(const Input::InputEvent& event)
    {
        if (!m_gui.host->Offer(event, m_input))
            m_input.Apply(event);
    }

    // The mouse there for a step, as a player moves it, then a press and a release a step apart.
    void Click(OptionsPanelWindow& window, Point at)
    {
        Step(window);
        Offer({.kind = Input::InputEvent::Kind::Motion, .x = at.x, .y = at.y});
        Step(window);
        Offer({.kind = Input::InputEvent::Kind::ButtonDown, .button = Input::MouseButton::Left});
        Step(window);
        Offer({.kind = Input::InputEvent::Kind::ButtonUp, .button = Input::MouseButton::Left});
        Step(window);
    }

    // The glow set to 0, 1 and 2 in turn, from the 4 a view starts with.
    void ChangeTheGlowThrice(OptionsPanelWindow& window)
    {
        Click(window, GraficosTab);
        for (const Point segment : GlowSegments)
            Click(window, segment);
    }

    [[nodiscard]] std::ptrdiff_t RestartLines() const
    {
        return std::ranges::count(m_gui.sink.lines, RestartLine);
    }

    Input::InputState m_input;
    Tests::OptionsPanelHost m_gui{Screen};
    CountingTarget m_target;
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

// Esc in the scenes: an open list goes first, and the panel stays.
TEST_F(OptionsPanelWindowTest, EscWithAListOpenClosesTheList)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    Click(window, ResolutionField);
    ASSERT_EQ(window.View()->dropdown, "resolution");

    static_cast<void>(window.Escape());

    ASSERT_NE(window.View(), nullptr);
    EXPECT_EQ(window.View()->dropdown, "");
}

TEST_F(OptionsPanelWindowTest, EscWithAListOpenKeepsThePanel)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    Click(window, ResolutionField);

    EXPECT_FALSE(window.Escape());

    EXPECT_TRUE(m_gui.PanelOpen());
}

TEST_F(OptionsPanelWindowTest, EscWithoutAListClosesThePanel)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    EXPECT_TRUE(window.Escape());

    EXPECT_FALSE(window.IsOpen());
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

// Built again on the new size, the panel still holds what waits for its accept().
TEST_F(OptionsPanelWindowTest, WhatWaitsForAcceptOutlivesANewScreenSize)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    static_cast<void>(window.Step(Wider));
    Click(window, AceptarButton);

    EXPECT_EQ(m_settings.saves, (std::vector<std::vector<SettingChange>>{{{"Video", "ItemGlow", "2"}}}));
}

// A slider dragged sets its field every step: nothing is applied or written until Aceptar.
TEST_F(OptionsPanelWindowTest, NothingIsSavedWhileItIsOpen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    ChangeTheGlowThrice(window);

    ASSERT_TRUE(window.IsOpen());
    EXPECT_EQ(window.View()->itemGlow, 2);
    EXPECT_TRUE(m_settings.saves.empty());
    EXPECT_EQ(m_target.calls, 0);
}

TEST_F(OptionsPanelWindowTest, AcceptSavesTheLastValueOfEachKeyOnce)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    Click(window, AceptarButton);

    ASSERT_FALSE(window.IsOpen());
    EXPECT_EQ(m_settings.saves, (std::vector<std::vector<SettingChange>>{{{"Video", "ItemGlow", "2"}}}));
}

TEST_F(OptionsPanelWindowTest, AcceptWithoutChangesSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    Click(window, AceptarButton);

    ASSERT_FALSE(window.IsOpen());
    EXPECT_TRUE(m_settings.saves.empty());
}

TEST_F(OptionsPanelWindowTest, CancelSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    Click(window, CloseMark);

    ASSERT_FALSE(window.IsOpen());
    EXPECT_TRUE(m_settings.saves.empty());
}

// Esc in the scenes, with no list open: Cancelar.
TEST_F(OptionsPanelWindowTest, EscWithoutAListSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    ASSERT_TRUE(window.Escape());

    EXPECT_TRUE(m_settings.saves.empty());
}

TEST_F(OptionsPanelWindowTest, EscWithoutAListAppliesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    ASSERT_TRUE(window.Escape());

    EXPECT_EQ(m_target.calls, 0);
}

// Its scene going away with it open: as Cancelar.
TEST_F(OptionsPanelWindowTest, ClosingItFromTheSceneSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    window.Close();

    EXPECT_TRUE(m_settings.saves.empty());
    EXPECT_EQ(m_target.calls, 0);
}

TEST_F(OptionsPanelWindowTest, GoingAwayOpenSavesNothing)
{
    {
        OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
        window.Open(OptionsView{}, m_target, Screen);
        ChangeTheGlowThrice(window);
    }

    EXPECT_TRUE(m_settings.saves.empty());
}

// R30: Efectos waits for a restart here (no audio). The log says so once, when the panel is accepted.
TEST_F(OptionsPanelWindowTest, TheRestartIsLoggedOnceOnAccept)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    Click(window, SonidoTab);
    Click(window, SoundsCheck);
    ASSERT_EQ(RestartLines(), 0);

    Click(window, AceptarButton);

    EXPECT_EQ(RestartLines(), 1);
}

TEST_F(OptionsPanelWindowTest, ACancelLogsNoRestart)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    Click(window, SonidoTab);
    Click(window, SoundsCheck);

    ASSERT_TRUE(window.Escape());

    EXPECT_EQ(RestartLines(), 0);
}
} // namespace
} // namespace Client::GameGui
