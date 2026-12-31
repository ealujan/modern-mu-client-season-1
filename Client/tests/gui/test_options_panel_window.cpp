#include "Gui/OptionsPanelWindow.h"

#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Gui/ClientSettings.h"
#include "Gui/CursorWindow.h"
#include "Gui/GuiHost.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Platform/Resolution.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Ui/BarDragons.h"
#include "Ui/CursorView.h"
#include "support/OptionsPanelHost.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The options panel's window as the scenes hold it, over the GUI host as Main makes it.
namespace Client::GameGui
{
void PrintTo(const SettingChange& change, std::ostream* out)
{
    *out << "[" << change.section << "] " << change.key << " = " << change.value;
}

namespace
{
constexpr Core::PixelSize Screen{640, 480};
constexpr Core::PixelSize Wider{800, 600};

// Counts what reaches the game. With no audio, sounds and music turned on wait for the next start; the window refuses a
// new screen until screenLive.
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
    bool SetModernGraphics(const ModernGraphics& /*graphics*/) override
    {
        ++calls;
        return false;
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
    bool TakesModernGraphicsNow(bool /*on*/) const override
    {
        return false;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return false;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return false;
    }
    ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override
    {
        ++calls;
        screens.push_back(std::format("{} x {}, {}", size.width, size.height, displayMode));
        return screenLive ? ScreenAnswer::Changed : ScreenAnswer::Refused;
    }
    void SetInterfaceSize(int /*percent*/) override
    {
        ++calls;
    }
    void SetLanguage(int /*language*/) override
    {
        ++calls;
    }

    int calls = 0;
    // Each SetScreen, as "width x height, mode".
    std::vector<std::string> screens;
    // What SetScreen answers: false when the window refuses the screen.
    bool screenLive = false;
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
    bool SetModernGraphics(const ModernGraphics& /*graphics*/) override
    {
        return false;
    }
    bool SetSounds(bool /*on*/) override
    {
        return false;
    }
    bool SetMusic(bool /*on*/) override
    {
        return false;
    }
    bool TakesModernGraphicsNow(bool /*on*/) const override
    {
        return false;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return false;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return false;
    }
    ScreenAnswer SetScreen(Platform::Resolution /*size*/, int /*displayMode*/) override
    {
        return ScreenAnswer::Refused;
    }
    void SetInterfaceSize(int /*percent*/) override {}
    void SetLanguage(int /*language*/) override {}
    void Save(const OptionsView& view, std::span<const SettingChange> changes) override
    {
        saves.emplace_back(changes.begin(), changes.end());
        views.push_back(view);
    }

    std::vector<std::vector<SettingChange>> saves;
    // The view each save kept for the next Fill.
    std::vector<OptionsView> views;
};

// The panel's controls at 640 × 480 and 100 %, where a reference unit is a pixel: the panel's top left is (170, 84.4)
// on the Hud canvas (opciones.rcss), and these are the middles of its controls.
struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};
constexpr Point PantallaTab{216.7f, 123.6f};
constexpr Point GraficosTab{276.7f, 123.6f};
constexpr Point SonidoTab{333.3f, 123.6f};
// The item glow's first three segments, 0 to 2, on the graphics tab.
constexpr std::array<Point, 3> GlowSegments{{{340.8f, 198.2f}, {365.0f, 198.2f}, {389.2f, 198.2f}}};
// Efectos' check on Sonido.
constexpr Point SoundsCheck{441.7f, 175.3f};
// Aceptar, the first of the buttons under the rows.
constexpr Point AceptarButton{275.8f, 281.1f};
// The X at the panel's top right, which cancels.
constexpr Point CloseMark{417.5f, 96.1f};
// The resolution's field on Pantalla, which opens its list.
constexpr Point ResolutionField{393.3f, 153.2f};
// The list's first row, 640 x 480.
constexpr Point FirstResolution{393.3f, 170.3f};
// The keep window's buttons (mantener.rcss), centered on the Hud canvas.
constexpr Point MantenerButton{280.0f, 274.2f};
constexpr Point VolverButton{360.0f, 274.2f};

// A step of the scenes at 25 a second.
constexpr Core::Duration StepLength = std::chrono::milliseconds{40};
constexpr std::string_view NewScreen = "640 x 480, 0";
constexpr std::string_view ScreenBefore = "800 x 600, 0";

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
        static_cast<void>(window.Step(Screen, StepLength));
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

    // 640 x 480 chosen in place of the settings' 800 x 600, and Aceptar.
    void AcceptANewResolution(OptionsPanelWindow& window)
    {
        Click(window, PantallaTab);
        Click(window, ResolutionField);
        Click(window, FirstResolution);
        Click(window, AceptarButton);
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

// The cursor is drawn over the panel, and its art is always under the mouse.
TEST_F(OptionsPanelWindowTest, APressUnderTheCursorReachesThePanel)
{
    // Before the windows: a window closes before the list it last drew into goes.
    Render::GuiDrawList list;
    auto cursor = OpenTheCursorWindow(*m_gui.host);
    ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(JuegoView(), m_target, Screen);
    window.Render(list, Screen);
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    // On 640 x 480 a reference unit is a pixel.
    cursor.Value()->Show(Ui::CursorView{.left = PantallaTab.x - 2.0f, .top = PantallaTab.y - 2.0f, .width = 24.0f}, on);
    cursor.Value()->Draw(on, list);

    Click(window, PantallaTab);

    ASSERT_NE(window.View(), nullptr);
    EXPECT_EQ(window.View()->tab, static_cast<int>(OptionsTab::Pantalla));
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

    EXPECT_FALSE(window.Step(Screen, StepLength));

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

    EXPECT_FALSE(window.Step(Wider, StepLength));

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

    static_cast<void>(window.Step(Wider, StepLength));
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

// The window takes the new screen now, so the panel asks whether to keep it.
class OptionsPanelWindowKeepTest : public OptionsPanelWindowTest
{
protected:
    OptionsPanelWindowKeepTest()
    {
        m_target.screenLive = true;
    }

    // The panel opened and 640 x 480 accepted: the question is open, none of its time gone.
    void Ask(OptionsPanelWindow& window)
    {
        window.Open(OptionsView{}, m_target, Screen);
        AcceptANewResolution(window);
    }

    [[nodiscard]] static std::vector<std::vector<SettingChange>> NewScreenSaved()
    {
        return {{{"Video", "Width", "640"}, {"Video", "Height", "480"}, {"Video", "DisplayMode", "windowed"}}};
    }

    [[nodiscard]] static std::vector<std::string> WentBack()
    {
        return {std::string(NewScreen), std::string(ScreenBefore)};
    }
};

TEST_F(OptionsPanelWindowKeepTest, AnAcceptedNewScreenAsksToKeepIt)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    Ask(window);

    EXPECT_TRUE(window.IsAsking());
}

TEST_F(OptionsPanelWindowKeepTest, TheQuestionOpensItsDocument)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    Ask(window);

    EXPECT_TRUE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, ThePanelGoesWhenItAsks)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    Ask(window);

    EXPECT_FALSE(m_gui.PanelOpen());
}

// The scenes hold their input and their Esc while it is open, as for the panel.
TEST_F(OptionsPanelWindowKeepTest, WhileItAsksItIsOpen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    Ask(window);

    EXPECT_TRUE(window.IsOpen());
}

// Review Focus 1: a screen the window refused has nothing to keep.
TEST_F(OptionsPanelWindowKeepTest, ARefusedScreenAsksNothing)
{
    m_target.screenLive = false;
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    AcceptANewResolution(window);

    EXPECT_FALSE(window.IsOpen());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, ARefusedScreenLogsNoRestart)
{
    m_target.screenLive = false;
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    AcceptANewResolution(window);

    EXPECT_EQ(RestartLines(), 0);
}

TEST_F(OptionsPanelWindowKeepTest, ARefusedScreenSavesTheRest)
{
    m_target.screenLive = false;
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    AcceptANewResolution(window);

    EXPECT_EQ(m_settings.saves, (std::vector<std::vector<SettingChange>>{{{"Video", "ItemGlow", "2"}}}));
}

// The next panel shows the screen the window kept.
TEST_F(OptionsPanelWindowKeepTest, ARefusedScreenLeavesTheSettingsOnTheScreenBefore)
{
    m_target.screenLive = false;
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    AcceptANewResolution(window);

    ASSERT_FALSE(m_settings.views.empty());
    EXPECT_EQ(m_settings.views.back().resolution, 1);
}

TEST_F(OptionsPanelWindowKeepTest, AcceptWithoutANewScreenAsksNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    Click(window, AceptarButton);

    EXPECT_FALSE(window.IsOpen());
}

TEST_F(OptionsPanelWindowKeepTest, AcceptSavesNothingOfTheNewScreen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    Ask(window);

    EXPECT_TRUE(m_settings.saves.empty());
}

TEST_F(OptionsPanelWindowKeepTest, AcceptSavesTheRestAtOnce)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    AcceptANewResolution(window);

    EXPECT_EQ(m_settings.saves, (std::vector<std::vector<SettingChange>>{{{"Video", "ItemGlow", "2"}}}));
}

// Until it is kept, the next panel shows the screen before.
TEST_F(OptionsPanelWindowKeepTest, TheSettingsKeepTheScreenBeforeUntilItIsKept)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);
    ChangeTheGlowThrice(window);

    AcceptANewResolution(window);

    ASSERT_EQ(m_settings.views.size(), 1u);
    EXPECT_EQ(m_settings.views.back().resolution, 1);
}

TEST_F(OptionsPanelWindowKeepTest, MantenerSavesTheNewScreen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, MantenerButton);

    EXPECT_EQ(m_settings.saves, NewScreenSaved());
}

TEST_F(OptionsPanelWindowKeepTest, MantenerKeepsTheNewScreenForTheNextPanel)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, MantenerButton);

    ASSERT_EQ(m_settings.views.size(), 1u);
    EXPECT_EQ(m_settings.views.back().resolution, 0);
}

TEST_F(OptionsPanelWindowKeepTest, MantenerLeavesTheNewScreen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, MantenerButton);

    EXPECT_EQ(m_target.screens, std::vector<std::string>{std::string(NewScreen)});
}

TEST_F(OptionsPanelWindowKeepTest, MantenerClosesTheQuestion)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, MantenerButton);

    EXPECT_FALSE(window.IsOpen());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, EnterKeepsTheNewScreen)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    EXPECT_TRUE(window.Enter());

    EXPECT_EQ(m_settings.saves, NewScreenSaved());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, EnterWithoutAQuestionDoesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    window.Open(OptionsView{}, m_target, Screen);

    EXPECT_FALSE(window.Enter());

    EXPECT_TRUE(m_gui.PanelOpen());
}

TEST_F(OptionsPanelWindowKeepTest, VolverGoesBackToTheScreenBefore)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, VolverButton);

    EXPECT_EQ(m_target.screens, WentBack());
}

TEST_F(OptionsPanelWindowKeepTest, VolverSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, VolverButton);

    EXPECT_TRUE(m_settings.saves.empty());
}

TEST_F(OptionsPanelWindowKeepTest, VolverClosesTheQuestion)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    Click(window, VolverButton);

    EXPECT_FALSE(window.IsOpen());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, EscGoesBackToTheScreenBefore)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    EXPECT_TRUE(window.Escape());

    EXPECT_EQ(m_target.screens, WentBack());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, EscSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    ASSERT_TRUE(window.Escape());

    EXPECT_TRUE(m_settings.saves.empty());
}

TEST_F(OptionsPanelWindowKeepTest, ItWaitsWithinItsTime)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    static_cast<void>(window.Step(Screen, KeepScreenWait - StepLength));

    EXPECT_TRUE(window.IsAsking());
    EXPECT_EQ(m_target.screens, std::vector<std::string>{std::string(NewScreen)});
}

TEST_F(OptionsPanelWindowKeepTest, RunningOutGoesBackToTheScreenBefore)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    static_cast<void>(window.Step(Screen, KeepScreenWait));

    EXPECT_EQ(m_target.screens, WentBack());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, RunningOutSavesNothing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    static_cast<void>(window.Step(Screen, KeepScreenWait));

    EXPECT_TRUE(m_settings.saves.empty());
}

// Nobody pressed a button: the scenes play no click for it.
TEST_F(OptionsPanelWindowKeepTest, RunningOutIsNoPress)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    EXPECT_FALSE(window.Step(Screen, KeepScreenWait));
}

// Review Focus 3: its scene going away goes back first and saves nothing.
TEST_F(OptionsPanelWindowKeepTest, ClosingItFromTheSceneGoesBack)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    window.Close();

    EXPECT_EQ(m_target.screens, WentBack());
    EXPECT_TRUE(m_settings.saves.empty());
    EXPECT_FALSE(m_gui.KeepScreenOpen());
}

TEST_F(OptionsPanelWindowKeepTest, GoingAwayWhileItAsksGoesBack)
{
    {
        OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
        Ask(window);
    }

    EXPECT_EQ(m_target.screens, WentBack());
    EXPECT_TRUE(m_settings.saves.empty());
}

// Review Focus 2: one question at a time.
TEST_F(OptionsPanelWindowKeepTest, ThePanelDoesNotOpenWhileItAsks)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    window.Open(OptionsView{}, m_target, Screen);

    EXPECT_FALSE(m_gui.PanelOpen());
    EXPECT_TRUE(window.IsAsking());
}

// The screen it asks about arrives on the next step.
TEST_F(OptionsPanelWindowKeepTest, ANewScreenSizeKeepsTheQuestion)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    static_cast<void>(window.Step(Wider, StepLength));

    EXPECT_TRUE(window.IsAsking());
    EXPECT_TRUE(m_gui.KeepScreenOpen());
}

// The new size moves the question, not its clock: 14 s after the first second it is still there, 15 s in it is gone.
TEST_F(OptionsPanelWindowKeepTest, ANewScreenSizeKeepsTheCountdownGoing)
{
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);
    Ask(window);

    static_cast<void>(window.Step(Wider, std::chrono::seconds{1}));
    static_cast<void>(window.Step(Wider, std::chrono::seconds{13}));
    ASSERT_TRUE(window.IsAsking());
    static_cast<void>(window.Step(Wider, std::chrono::seconds{1}));

    EXPECT_FALSE(window.IsAsking());
}

// The window already has the new screen: without the question to answer, it goes back as when nobody answers.
TEST_F(OptionsPanelWindowKeepTest, AQuestionThatCannotOpenGoesBack)
{
    m_gui.skins.missing = "skins/season1/mantener.rml";
    OptionsPanelWindow window(m_gui.host.get(), &m_settings, m_gui.log);

    Ask(window);

    EXPECT_FALSE(window.IsOpen());
    EXPECT_EQ(m_target.screens, WentBack());
    EXPECT_TRUE(m_settings.saves.empty());
}
} // namespace
} // namespace Client::GameGui
