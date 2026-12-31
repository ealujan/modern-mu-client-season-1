#include "Gui/CastleDocuments.h"
#include "Gui/CrywolfModel.h"
#include "Gui/CrywolfWindows.h"
#include "Gui/DamageWindow.h"
#include "Gui/SiegeDocuments.h"
#include "Gui/EventNotices.h"
#include "Gui/ChatWindows.h"
#include "Gui/DialogPanelFields.h"
#include "Gui/DialogWindows.h"
#include "Gui/EventWindows.h"
#include "Gui/MoveFields.h"
#include "Gui/OptionsPanel.h"
#include "Gui/ModernGraphics.h"
#include "Render/SceneEffects.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Gui/CharacterWindows.h"
#include "Gui/ChaosBoxWindows.h"
#include "Gui/CommandsWindows.h"
#include "Gui/Contracts.h"
#include "Gui/CursorWindow.h"
#include "Gui/WorldLabelWindows.h"
#include "Gui/MapBannerWindow.h"
#include "Gui/DuelWindows.h"
#include "Gui/GuildWindows.h"
#include "Gui/BubbleWindows.h"
#include "Gui/HeroNoticeWindows.h"
#include "Gui/LoadingWindows.h"
#include "Gui/KeypadWindows.h"
#include "Gui/LoginWindows.h"
#include "Gui/MessageWindows.h"
#include "Gui/OldWindowDocuments.h"
#include "Gui/SelectionWindows.h"
#include "Gui/TooltipWindows.h"
#include "Gui/TradeWindows.h"
#include "Gui/PersonalShopWindows.h"
#include "Gui/GuiModel.h"
#include "Gui/GridNumbersWindows.h"
#include "Gui/InventoryWindows.h"
#include "Gui/AgreementWindows.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/VaultWindows.h"
#include "Gui/TrainerWindows.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Gui/PartyWindows.h"
#include "Gui/PetWindows.h"
#include "Gui/QuestWindows.h"
#include "Gui/CastleModel.h"
#include "Gui/SiegeModel.h"
#include "Kernel/LoopTiming.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "gui/support/ManySizes.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include "support/SkinDocuments.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
void PrintTo(const SettingChange& change, std::ostream* out)
{
    *out << "[" << change.section << "] " << change.key << " = " << change.value;
}

void PrintTo(const ScreenChange& screen, std::ostream* out)
{
    *out << screen.before.width << " x " << screen.before.height << " mode " << screen.beforeMode << " to "
         << screen.after.width << " x " << screen.after.height << " mode " << screen.afterMode;
}

namespace
{
constexpr std::array<Platform::Resolution, 3> Sizes{{{1280, 720}, {1600, 900}, {1920, 1080}}};
constexpr int FullHd = 2;
constexpr Core::PixelSize FullHdScreen{1920, 1080};

OptionsView FullHdView()
{
    OptionsView view;
    view.resolution = FullHd;
    return view;
}

std::string_view KindName(OptionsEvent::Kind kind)
{
    using Kind = OptionsEvent::Kind;
    switch (kind)
    {
    case Kind::AutoAttack:
        return "AutoAttack";
    case Kind::NoticeSound:
        return "NoticeSound";
    case Kind::SlidesOn:
        return "SlidesOn";
    case Kind::Volume:
        return "Volume";
    case Kind::GlowDetail:
        break;
    }
    return "GlowDetail";
}

std::string_view DragonsName(Ui::BarDragons dragons)
{
    switch (dragons)
    {
    case Ui::BarDragons::Auto:
        return "Auto";
    case Ui::BarDragons::Shown:
        return "Shown";
    case Ui::BarDragons::Hidden:
        break;
    }
    return "Hidden";
}

// Writes down each call, and keeps what ApplyOption changes as the old windows' globals do.
class FakeOptionsTarget final : public OptionsTarget
{
public:
    void ApplyOption(const OptionsEvent& event) override
    {
        calls.push_back(std::format("ApplyOption({}, {})", KindName(event.kind), event.value));
        GameGui::ApplyOption(settings, event);
    }
    void SetBarDragons(Ui::BarDragons dragons) override
    {
        calls.push_back(std::format("SetBarDragons({})", DragonsName(dragons)));
    }
    void SetVSync(bool on) override
    {
        calls.push_back(std::format("SetVSync({})", on));
    }
    void SetFpsLimit(int fps) override
    {
        calls.push_back(std::format("SetFpsLimit({})", fps));
    }
    void SetSceneScale(int renderScale, int sharpness) override
    {
        calls.push_back(std::format("SetSceneScale({}, {})", renderScale, sharpness));
    }
    bool SetModernGraphics(const ModernGraphics& chosen) override
    {
        calls.push_back(std::format("SetModernGraphics({})", chosen.on));
        graphics = chosen;
        return graphicsLive || !chosen.on;
    }
    bool SetSounds(bool on) override
    {
        calls.push_back(std::format("SetSounds({})", on));
        return audioLive;
    }
    bool SetMusic(bool on) override
    {
        calls.push_back(std::format("SetMusic({})", on));
        return audioLive;
    }
    // Turning off is always taken now, as the real targets answer.
    bool TakesModernGraphicsNow(bool on) const override
    {
        return !on || graphicsLive;
    }
    bool TakesSoundsNow(bool on) const override
    {
        return !on || soundsLive;
    }
    bool TakesMusicNow(bool on) const override
    {
        return !on || musicLive;
    }
    ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override
    {
        calls.push_back(std::format("SetScreen({} x {}, {})", size.width, size.height, displayMode));
        return screenAnswer;
    }
    void SetInterfaceSize(int percent) override
    {
        calls.push_back(std::format("SetInterfaceSize({})", percent));
    }
    void SetLanguage(int language) override
    {
        calls.push_back(std::format("SetLanguage({})", language));
    }

    OptionsSettings settings;
    std::vector<std::string> calls;
    // What SetSounds and SetMusic answer: false when the audio started without them.
    bool audioLive = true;
    // What the queries answer for turning them on, each from its own state.
    bool soundsLive = true;
    bool musicLive = true;
    // Whether the renderer draws the experimental graphics, and the last ones it got.
    bool graphicsLive = true;
    ModernGraphics graphics;
    // What SetScreen answers.
    ScreenAnswer screenAnswer = ScreenAnswer::Changed;
};

// What the documents show: the variable bound to `field`.
template <typename T> T FieldOf(const Gui::GuiModel& model, std::string_view field)
{
    const auto binding = std::ranges::find(model.Bindings(), field, &Gui::GuiBinding::field);
    if (binding == model.Bindings().end())
    {
        ADD_FAILURE() << field << " is not bound";
        return T{};
    }
    return *std::get<T*>(binding->pointer);
}

class OptionsPanelTest : public ::testing::Test
{
protected:
    OptionsOutcome Send(std::string action, std::vector<Gui::GuiValue> arguments)
    {
        m_model.Queue(Gui::GuiAction{.name = std::move(action), .arguments = std::move(arguments)});
        return m_panel.Step();
    }

    OptionsOutcome Set(std::string field, Gui::GuiValue value)
    {
        return Send("set", {std::move(field), std::move(value)});
    }

    OptionsOutcome Accept()
    {
        return Send("accept", {});
    }

    OptionsOutcome Cancel()
    {
        return Send("cancel", {});
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    FakeOptionsTarget m_target;
    Gui::GuiModel m_model{std::string(OptionsModelName)};
    OptionsPanel m_panel{m_model, FullHdView(), FullHdView(), Sizes, FullHdScreen, m_target, m_log};
};

TEST_F(OptionsPanelTest, TheViewStartsFromTheCurrentSettings)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsView start;
    start.resolution = 1;
    start.displayMode = 2;
    start.vsync = false;
    start.fpsLimit = 60;
    start.volume = 3;
    start.helpBar = false;
    start.barDragons = 1;
    start.language = 1;
    const OptionsPanel panel{model, start, start, Sizes, FullHdScreen, m_target, m_log};

    EXPECT_EQ(FieldOf<int>(model, "resolution"), 1);
    EXPECT_EQ(FieldOf<int>(model, "displayMode"), 2);
    EXPECT_FALSE(FieldOf<bool>(model, "vsync"));
    EXPECT_EQ(FieldOf<int>(model, "fpsLimit"), 60);
    EXPECT_EQ(FieldOf<int>(model, "volume"), 3);
    EXPECT_FALSE(FieldOf<bool>(model, "helpBar"));
    EXPECT_EQ(FieldOf<int>(model, "barDragons"), 1);
    EXPECT_EQ(FieldOf<int>(model, "language"), 1);
}

TEST_F(OptionsPanelTest, TheLanguagesAreWrittenInThemselves)
{
    EXPECT_EQ(FieldOf<std::vector<std::string>>(m_model, "languages"),
              (std::vector<std::string>{"English", "Español"}));
}

TEST_F(OptionsPanelTest, ALanguageTheClientDoesNotHaveIsRefused)
{
    (void)Set("language", 1);
    ASSERT_EQ(FieldOf<int>(m_model, "language"), 1);

    (void)Set("language", 2);

    EXPECT_EQ(FieldOf<int>(m_model, "language"), 1);
    EXPECT_FALSE(m_sink.lines.empty());
}

TEST_F(OptionsPanelTest, CancelLeavesTheLanguageAsItWas)
{
    (void)Set("language", 1);
    ASSERT_EQ(FieldOf<int>(m_model, "language"), 1);

    const OptionsOutcome outcome = Cancel();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
    EXPECT_EQ(FieldOf<int>(m_model, "language"), 0);
}

TEST_F(OptionsPanelTest, TheResolutionsAreTheSizesAsWidthByHeight)
{
    EXPECT_EQ(FieldOf<std::vector<std::string>>(m_model, "resolutions"),
              (std::vector<std::string>{"1280 x 720", "1600 x 900", "1920 x 1080"}));
}

TEST_F(OptionsPanelTest, TheScreenIsTheCurrentSizeAsWidthByHeight)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    const OptionsPanel panel{model, FullHdView(), FullHdView(), Sizes, {1600, 900}, m_target, m_log};

    EXPECT_EQ(FieldOf<std::string>(model, "screen"), "1600 x 900");
}

TEST_F(OptionsPanelTest, TheSizeTopIsTheCurrentScreens)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    const OptionsPanel panel{model, FullHdView(), FullHdView(), Sizes, {1280, 720}, m_target, m_log};

    EXPECT_EQ(FieldOf<int>(model, "interfaceSizeTop"), InterfaceSizeTop(1280, 720));
}

// A resolution chosen waits for accept(): until then the Hud grows on the screen it has.
TEST_F(OptionsPanelTest, ChoosingAnotherResolutionKeepsTheScreenAndItsTop)
{
    (void)Set("resolution", 0);

    EXPECT_EQ(FieldOf<std::string>(m_model, "screen"), "1920 x 1080");
    EXPECT_EQ(FieldOf<int>(m_model, "interfaceSizeTop"), InterfaceSizeTop(FullHdScreen.width, FullHdScreen.height));
}

TEST_F(OptionsPanelTest, InterfaceSizeStepsByFiveFrom75To150)
{
    (void)Set("interfaceSize", 148);
    EXPECT_EQ(FieldOf<int>(m_model, "interfaceSize"), 150);

    (void)Set("interfaceSize", 70);
    EXPECT_EQ(FieldOf<int>(m_model, "interfaceSize"), 75);
}

TEST_F(OptionsPanelTest, TheSizeTopAt1080pIs115)
{
    EXPECT_EQ(InterfaceSizeTop(1920, 1080), 115);
}

TEST_F(OptionsPanelTest, SettingTheVolumeAppliesNothing)
{
    (void)Set("volume", 7);

    EXPECT_TRUE(m_target.calls.empty());
    EXPECT_EQ(m_target.settings.volume, OptionsView{}.volume);
}

TEST_F(OptionsPanelTest, SettingTheVolumeSavesNothing)
{
    EXPECT_TRUE(Set("volume", 7).saved.empty());
}

TEST_F(OptionsPanelTest, AcceptAppliesTheVolumeAndSavesIt)
{
    (void)Set("volume", 7);

    const OptionsOutcome outcome = Accept();

    EXPECT_EQ(m_target.settings.volume, 7);
    EXPECT_EQ(outcome.saved, (std::vector<SettingChange>{{"Audio", "Volume", "7"}}));
}

TEST_F(OptionsPanelTest, AChangeIsShownToTheDocuments)
{
    (void)Set("volume", 7);

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), 7);
    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"volume"}));
}

// A slider dragged sets its field on every step: accept() applies the last value once, the rows in the table's order.
TEST_F(OptionsPanelTest, AcceptAppliesEachChangedRowOnceInTheTablesOrder)
{
    (void)Set("volume", 7);
    (void)Set("vsync", false);
    (void)Set("itemGlow", 2);
    (void)Set("volume", 8);

    (void)Accept();

    EXPECT_EQ(m_target.calls,
              (std::vector<std::string>{"SetVSync(false)", "ApplyOption(GlowDetail, 2)", "ApplyOption(Volume, 8)"}));
}

TEST_F(OptionsPanelTest, AcceptSavesEveryChangedRowInOneOutcome)
{
    (void)Set("volume", 7);
    (void)Set("vsync", false);
    (void)Set("itemGlow", 2);
    (void)Set("volume", 8);

    EXPECT_EQ(Accept().saved, (std::vector<SettingChange>{
                                  {"Video", "VSync", "off"}, {"Video", "ItemGlow", "2"}, {"Audio", "Volume", "8"}}));
}

// The panel compares what it shows with what it started from, not the set() calls.
TEST_F(OptionsPanelTest, AValueSetBackIsNotAChange)
{
    (void)Set("volume", 7);
    (void)Set("volume", OptionsView{}.volume);

    const OptionsOutcome outcome = Accept();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(OptionsPanelTest, AcceptWithNothingChangedSavesNothing)
{
    const OptionsOutcome outcome = Accept();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(OptionsPanelTest, AcceptWithNothingChangedClosesThePanel)
{
    EXPECT_TRUE(Accept().closed);
}

TEST_F(OptionsPanelTest, AcceptIsReportedOnce)
{
    EXPECT_TRUE(Accept().closed);
    EXPECT_FALSE(m_panel.Step().closed);
}

// A second Aceptar after the first, in a later step, finds nothing changed since the first.
TEST_F(OptionsPanelTest, ASecondAcceptAppliesNothingAgain)
{
    (void)Set("volume", 7);
    (void)Accept();
    m_target.calls.clear();

    const OptionsOutcome outcome = Accept();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(OptionsPanelTest, CancelAppliesNothing)
{
    (void)Set("volume", 7);
    (void)Set("resolution", 0);

    const OptionsOutcome outcome = Cancel();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(OptionsPanelTest, CancelClosesThePanel)
{
    (void)Set("volume", 7);

    EXPECT_TRUE(Cancel().closed);
}

TEST_F(OptionsPanelTest, AnAcceptAfterACancelInTheSameStepIsDropped)
{
    (void)Set("volume", 7);
    m_model.Queue(Gui::GuiAction{.name = "cancel", .arguments = {}});
    m_model.Queue(Gui::GuiAction{.name = "accept", .arguments = {}});

    const OptionsOutcome outcome = m_panel.Step();

    EXPECT_TRUE(outcome.closed);
    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(OptionsPanelTest, CancelPutsTheViewBackToTheStart)
{
    (void)Set("volume", 7);

    (void)Cancel();

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), OptionsView{}.volume);
}

TEST_F(OptionsPanelTest, CancelKeepsTheTab)
{
    (void)Send("tab", {2});

    (void)Cancel();

    EXPECT_EQ(m_panel.View().tab, 2);
}

TEST_F(OptionsPanelTest, CancelIsReportedOnce)
{
    EXPECT_TRUE(Cancel().closed);
    EXPECT_FALSE(m_panel.Step().closed);
}

// The resolution and the display mode are one screen: a new size in a new mode is one change of the window.
TEST_F(OptionsPanelTest, TheScreenIsAppliedOnceForItsSizeAndItsMode)
{
    (void)Set("resolution", 0);
    (void)Set("displayMode", 2);

    (void)Accept();

    EXPECT_EQ(m_target.calls, (std::vector<std::string>{"SetScreen(1280 x 720, 2)"}));
}

TEST_F(OptionsPanelTest, TheSceneScaleIsAppliedOnceForItsTwoRows)
{
    (void)Set("renderScale", 75);
    (void)Set("sharpness", 40);

    (void)Accept();

    EXPECT_EQ(m_target.calls, (std::vector<std::string>{"SetSceneScale(75, 40)"}));
}

TEST_F(OptionsPanelTest, TheModernGraphicsAreOffUntilThePlayerTurnsThemOn)
{
    EXPECT_FALSE(FieldOf<bool>(m_model, "modernGraphics"));
    EXPECT_FALSE(ModernGraphicsOf(m_panel.View()).Drawn().Any());
}

TEST_F(OptionsPanelTest, TurnedOnTheModernGraphicsBringEveryEffect)
{
    (void)Set("modernGraphics", true);

    (void)Accept();

    EXPECT_EQ(m_target.graphics.Drawn(), Render::EverySceneEffect);
}

TEST_F(OptionsPanelTest, TheModernGraphicsAreAppliedOnceWithTheEffectsLeftOut)
{
    (void)Set("modernGraphics", true);
    (void)Set("lightGlow", false);

    (void)Accept();

    Render::SceneEffects allButTheGlow = Render::EverySceneEffect;
    allButTheGlow.glow = false;
    EXPECT_EQ(m_target.calls, (std::vector<std::string>{"SetModernGraphics(true)"}));
    EXPECT_EQ(m_target.graphics.Drawn(), allButTheGlow);
}

TEST_F(OptionsPanelTest, ModernGraphicsTheRendererDrawsNowShowNoRestart)
{
    EXPECT_TRUE(FieldOf<bool>(m_model, "modernGraphicsReady"));

    (void)Set("modernGraphics", true);

    EXPECT_FALSE(FieldOf<bool>(m_model, "restartNeeded"));
    EXPECT_FALSE(Accept().restartNeeded);
}

TEST_F(OptionsPanelTest, OverOpenGlTheModernGraphicsTurnedOnShowTheRestartBeforeAceptar)
{
    m_target.graphicsLive = false;
    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsPanel panel{model, FullHdView(), FullHdView(), Sizes, FullHdScreen, m_target, m_log};
    EXPECT_FALSE(FieldOf<bool>(model, "modernGraphicsReady"));
    model.Queue(Gui::GuiAction{.name = "set", .arguments = {std::string("modernGraphics"), true}});

    (void)panel.Step();

    EXPECT_TRUE(FieldOf<bool>(model, "restartNeeded"));
    model.Queue(Gui::GuiAction{.name = "accept", .arguments = {}});
    EXPECT_TRUE(panel.Step().restartNeeded);
}

TEST_F(OptionsPanelTest, AcceptGivesTheScreenItChanged)
{
    (void)Set("resolution", 0);
    (void)Set("displayMode", 1);

    EXPECT_EQ(Accept().screen, (ScreenChange{.before = {1920, 1080},
                                             .after = {1280, 720},
                                             .beforeMode = 0,
                                             .afterMode = 1,
                                             .saved = {{"Video", "Width", "1280"},
                                                       {"Video", "Height", "720"},
                                                       {"Video", "DisplayMode", "borderless"}}}));
}

// The window took the new screen now: its keys wait for the player to keep it ("Mantener esta resolucion").
TEST_F(OptionsPanelTest, AcceptHoldsTheScreensKeysBack)
{
    (void)Set("resolution", 0);
    (void)Set("volume", 7);

    EXPECT_EQ(Accept().saved, (std::vector<SettingChange>{{"Audio", "Volume", "7"}}));
}

// A kept screen is saved whole, its size too when only its mode changed: the next start opens the screen kept.
TEST_F(OptionsPanelTest, TheScreenChangeHoldsItsSizeAndItsMode)
{
    (void)Set("displayMode", 2);

    const OptionsOutcome outcome = Accept();

    ASSERT_TRUE(outcome.screen.has_value());
    EXPECT_EQ(outcome.screen->saved,
              (std::vector<SettingChange>{
                  {"Video", "Width", "1920"}, {"Video", "Height", "1080"}, {"Video", "DisplayMode", "fullscreen"}}));
}

// Review Focus 1: the window could not take it, so the config keeps the screen it has.
TEST_F(OptionsPanelTest, ARefusedScreenIsNotSaved)
{
    m_target.screenAnswer = ScreenAnswer::Refused;
    (void)Set("resolution", 0);
    (void)Set("volume", 7);

    EXPECT_EQ(Accept().saved, (std::vector<SettingChange>{{"Audio", "Volume", "7"}}));
}

TEST_F(OptionsPanelTest, AcceptWithoutAScreenChangeGivesNone)
{
    (void)Set("volume", 7);
    (void)Set("interfaceSize", 125);

    EXPECT_FALSE(Accept().screen.has_value());
}

TEST_F(OptionsPanelTest, ARefusedScreenGivesNoScreenChange)
{
    m_target.screenAnswer = ScreenAnswer::Refused;
    (void)Set("resolution", 0);

    EXPECT_FALSE(Accept().screen.has_value());
}

// Nothing waits for a restart: the window stays as it was.
TEST_F(OptionsPanelTest, ARefusedScreenNeedsNoRestart)
{
    m_target.screenAnswer = ScreenAnswer::Refused;
    (void)Set("displayMode", 1);

    EXPECT_FALSE(Accept().restartNeeded);
}

// The panel, kept for the next opening, shows the screen the window has.
TEST_F(OptionsPanelTest, ARefusedScreenShowsTheScreenBefore)
{
    m_target.screenAnswer = ScreenAnswer::Refused;
    (void)Set("resolution", 0);

    (void)Accept();

    EXPECT_EQ(FieldOf<int>(m_model, "resolution"), FullHd);
}

TEST_F(OptionsPanelTest, ARefusedDisplayModeShowsTheModeBefore)
{
    m_target.screenAnswer = ScreenAnswer::Refused;
    (void)Set("displayMode", 2);

    (void)Accept();

    EXPECT_EQ(FieldOf<int>(m_model, "displayMode"), 0);
}

// Borderless asked at another size still covers the desktop: nothing changed on the screen to keep or to give back.
TEST_F(OptionsPanelTest, AScreenTheWindowAlreadyHadAsksNothing)
{
    m_target.screenAnswer = ScreenAnswer::Unchanged;
    (void)Set("resolution", 0);

    EXPECT_FALSE(Accept().screen.has_value());
}

TEST_F(OptionsPanelTest, AScreenTheWindowAlreadyHadIsSavedAtOnce)
{
    m_target.screenAnswer = ScreenAnswer::Unchanged;
    (void)Set("resolution", 0);

    EXPECT_EQ(Accept().saved, (std::vector<SettingChange>{{"Video", "Width", "1280"}, {"Video", "Height", "720"}}));
}

TEST_F(OptionsPanelTest, TheTabActionShowsThatTab)
{
    (void)Send("tab", {static_cast<int>(OptionsTab::Sonido)});

    EXPECT_EQ(FieldOf<int>(m_model, "tab"), static_cast<int>(OptionsTab::Sonido));
}

TEST_F(OptionsPanelTest, AnotherTabIsNotAChange)
{
    (void)Send("tab", {static_cast<int>(OptionsTab::Sonido)});

    const OptionsOutcome outcome = Accept();

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_TRUE(m_target.calls.empty());
}

TEST_F(OptionsPanelTest, ASliderOutOfRangeIsClamped)
{
    (void)Set("volume", 12);

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), VolumeMax);
}

TEST_F(OptionsPanelTest, AnFpsLimitUnderTheLowestCapIsTheLowestCap)
{
    (void)Set("fpsLimit", 10);

    EXPECT_EQ(FieldOf<int>(m_model, "fpsLimit"), Kernel::MinFpsLimit);
}

TEST_F(OptionsPanelTest, AnUnknownFieldIsIgnoredWithALogLine)
{
    (void)Set("brightness", 7);

    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, AValueOfTheWrongKindIsIgnoredWithALogLine)
{
    (void)Set("volume", std::string("7"));

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), OptionsView{}.volume);
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, AChoiceOutOfRangeIsIgnoredWithALogLine)
{
    (void)Set("displayMode", 3);

    EXPECT_EQ(FieldOf<int>(m_model, "displayMode"), 0);
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, AFieldTheDocumentsOnlyReadIsIgnoredWithALogLine)
{
    (void)Set("interfaceSizeTop", 150);

    EXPECT_EQ(FieldOf<int>(m_model, "interfaceSizeTop"), InterfaceSizeTop(FullHdScreen.width, FullHdScreen.height));
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, TheDropdownActionOpensThatFieldsList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "displayMode");
    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"dropdown"}));
}

TEST_F(OptionsPanelTest, AnEmptyDropdownClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Send("dropdown", {std::string()});

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(OptionsPanelTest, ASetClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Set("displayMode", 1);

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(OptionsPanelTest, ARefusedSetClosesTheOpenListToo)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Set("displayMode", 3);

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(OptionsPanelTest, ATabClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Send("tab", {static_cast<int>(OptionsTab::Juego)});

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(OptionsPanelTest, AcceptClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Accept();

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(OptionsPanelTest, CancelClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Cancel();

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

// Esc in the scenes closes the open list before the panel.
TEST_F(OptionsPanelTest, CloseListClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    EXPECT_TRUE(m_panel.CloseList());

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

TEST_F(OptionsPanelTest, CloseListShowsTheClosedListToTheDocuments)
{
    (void)Send("dropdown", {std::string("displayMode")});
    (void)m_model.TakeChanged();

    (void)m_panel.CloseList();

    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"dropdown"}));
}

TEST_F(OptionsPanelTest, CloseListWithoutAListSaysSo)
{
    EXPECT_FALSE(m_panel.CloseList());
}

TEST_F(OptionsPanelTest, ADropdownOfAFieldTheDocumentsCannotSetIsIgnoredWithALogLine)
{
    (void)Send("dropdown", {std::string("interfaceSizeTop")});

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, ADropdownOfANumberIsIgnoredWithALogLine)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Send("dropdown", {2});

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "displayMode");
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, AChangeAppliedAtOnceShowsNoRestart)
{
    (void)Set("volume", 7);

    (void)Accept();

    EXPECT_FALSE(FieldOf<bool>(m_model, "restartNeeded"));
}

TEST_F(OptionsPanelTest, ADocumentCannotShowARestart)
{
    (void)Set("restartNeeded", true);

    EXPECT_FALSE(FieldOf<bool>(m_model, "restartNeeded"));
}

// R3: Aceptar closes the panel, so sounds or music turned on that the audio cannot start now show the restart line
// before it. The panel opens on both off, over an audio that started without them.
OptionsView AudioOffView()
{
    OptionsView view = FullHdView();
    view.sounds = false;
    view.music = false;
    return view;
}

OptionsView SoundsOnView()
{
    OptionsView view = AudioOffView();
    view.sounds = true;
    return view;
}

class AudioStartedOff : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_target.soundsLive = false;
        m_target.musicLive = false;
        m_panel.emplace(m_model, AudioOffView(), AudioOffView(), Sizes, FullHdScreen, m_target, m_log);
    }

    void Send(std::string action, std::vector<Gui::GuiValue> arguments)
    {
        m_model.Queue(Gui::GuiAction{.name = std::move(action), .arguments = std::move(arguments)});
        static_cast<void>(m_panel->Step());
    }

    void Set(std::string field, Gui::GuiValue value)
    {
        Send("set", {std::move(field), std::move(value)});
    }

    [[nodiscard]] bool RestartShown(const Gui::GuiModel& model) const
    {
        return FieldOf<bool>(model, "restartNeeded");
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    FakeOptionsTarget m_target;
    Gui::GuiModel m_model{std::string(OptionsModelName)};
    std::optional<OptionsPanel> m_panel;
};

TEST_F(AudioStartedOff, SoundsTurnedOnShowTheRestartBeforeAceptar)
{
    Set("sounds", true);

    EXPECT_TRUE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, MusicTurnedOnShowsTheRestartBeforeAceptar)
{
    Set("music", true);

    EXPECT_TRUE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, SoundsSetBackShowNoRestart)
{
    Set("sounds", true);

    Set("sounds", false);

    EXPECT_FALSE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, CancelClearsTheRestartOfSoundsTurnedOn)
{
    Set("sounds", true);

    Send("cancel", {});

    EXPECT_FALSE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, SoundsAnAudioCanStartNowShowNoRestart)
{
    m_target.soundsLive = true;

    Set("sounds", true);

    EXPECT_FALSE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, SoundsTurnedOnStillShowTheRestartWhenOnlyTheMusicCanStart)
{
    m_target.musicLive = true;

    Set("sounds", true);

    EXPECT_TRUE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, MusicTurnedOnStillShowsTheRestartWhenOnlyTheSoundsCanStart)
{
    m_target.soundsLive = true;

    Set("music", true);

    EXPECT_TRUE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, MusicAnAudioCanStartNowShowNoRestart)
{
    m_target.musicLive = true;

    Set("music", true);

    EXPECT_FALSE(RestartShown(m_model));
}

// Turning off is always taken now, even over an audio that started without them.
TEST_F(AudioStartedOff, SoundsTurnedOffShowNoRestart)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsPanel panel{model, SoundsOnView(), SoundsOnView(), Sizes, FullHdScreen, m_target, m_log};
    model.Queue(Gui::GuiAction{.name = "set", .arguments = {std::string("sounds"), false}});

    static_cast<void>(panel.Step());

    EXPECT_FALSE(RestartShown(model));
}

TEST_F(AudioStartedOff, AnotherSettingShowsNoRestart)
{
    Set("vsync", false);

    EXPECT_FALSE(RestartShown(m_model));
}

TEST_F(AudioStartedOff, TheRestartShownBeforeAceptarReachesTheDocuments)
{
    (void)m_model.TakeChanged();

    Set("sounds", true);

    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"sounds", "restartNeeded"}));
}

// A panel built again on a new screen size shows the line for the sounds the one before turned on.
TEST_F(AudioStartedOff, APanelBuiltAgainShowsTheRestartOfItsSoundsTurnedOn)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    const OptionsPanel panel{model, AudioOffView(), SoundsOnView(), Sizes, FullHdScreen, m_target, m_log};

    EXPECT_TRUE(RestartShown(model));
}

// It works the line out from its rows, not from what the one before showed: rows equal to the start show none.
TEST_F(AudioStartedOff, APanelBuiltAgainWithRowsAtTheStartShowsNoRestart)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsView shown = AudioOffView();
    shown.restartNeeded = true;
    const OptionsPanel panel{model, AudioOffView(), shown, Sizes, FullHdScreen, m_target, m_log};

    EXPECT_FALSE(RestartShown(model));
}

// Set back, they clear the line.
TEST_F(AudioStartedOff, APanelBuiltAgainClearsTheRestartOfSoundsSetBack)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsView shown = SoundsOnView();
    shown.restartNeeded = true;
    OptionsPanel panel{model, AudioOffView(), shown, Sizes, FullHdScreen, m_target, m_log};
    model.Queue(Gui::GuiAction{.name = "set", .arguments = {std::string("sounds"), false}});

    static_cast<void>(panel.Step());

    EXPECT_FALSE(RestartShown(model));
}

// What a panel built again on a new screen size shows: the one before it showed a volume of 7 that waits for accept().
OptionsView VolumeSevenView()
{
    OptionsView view = FullHdView();
    view.volume = 7;
    return view;
}

TEST_F(OptionsPanelTest, APanelBuiltAgainShowsWhatTheOneBeforeShowed)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    const OptionsPanel panel{model, FullHdView(), VolumeSevenView(), Sizes, FullHdScreen, m_target, m_log};

    EXPECT_EQ(FieldOf<int>(model, "volume"), 7);
}

TEST_F(OptionsPanelTest, APanelBuiltAgainKeepsItsChangesWaitingForAccept)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    OptionsPanel panel{model, FullHdView(), VolumeSevenView(), Sizes, FullHdScreen, m_target, m_log};
    model.Queue(Gui::GuiAction{.name = "accept", .arguments = {}});

    EXPECT_EQ(panel.Step().saved, (std::vector<SettingChange>{{"Audio", "Volume", "7"}}));
}

// The panel's model, the one of the question it asks after a new screen, the bar's, the inventory's, the character's,
// the pet's, the quest's, the party's, the commands', the duel's, the guild's and the old windows' (social), the
// login's seven (front end Task 4), the selection's four (front end Task 6; its menu and notice are the login's
// models), the two loading screens' (front end Task 8), the chat's two (chat Task 5), the messages' (chat Task 7), the
// notices' (chat Task 9), the heads' (chat Task 11), the tooltips' four, the events', the castle's, Crywolf's, the
// cursor's, the map banner's (over the world Task 7), the labels' (over the world Task 4) and the damage numbers' (over
// the world Task 9), and the siege's (events Task 15).
TEST_F(OptionsPanelTest, ContractsFileListsTheModels)
{
    const std::filesystem::path file = Tests::RepoDataDir().parent_path() / "Interface" / "contracts.md";
    const std::optional<std::vector<char>> bytes = Tests::ReadFileBytes(file);
    ASSERT_TRUE(bytes.has_value()) << file;
    Gui::GuiModel keepModel{std::string(KeepScreenModelName)};
    const KeepScreen keep{keepModel,
                          {.before = {1920, 1080}, .after = {1280, 720}, .beforeMode = 0, .afterMode = 0, .saved = {}},
                          m_target,
                          m_log};
    BarModel bar;
    InventoryModel inventory;
    GridNumbersModel gridNumbers;
    NpcShopModel shop;
    VaultModel vault;
    ChaosBoxModel chaosBox;
    KeypadModel keypad;
    TrainerModel trainer;
    TrainerBoxModel trainerBox;
    AgreementModel agreement;
    TradeModel trade;
    PersonalShopModel personalShop;
    CharacterModel character;
    PetModel pet;
    QuestModel quest;
    PartyModel party;
    CommandsModel commands;
    DuelModel duel;
    GuildModel guild;
    OldWindowsModel oldWindows;
    TooltipModel itemTooltip{TooltipDocument::Item};
    TooltipModel skillTooltip{TooltipDocument::Skill};
    TooltipModel setTooltip{TooltipDocument::Set};
    TooltipModel helps{TooltipDocument::Helps};
    ChatLogModel chatLog;
    ChatInputModel chatInput;
    MessagesModel messages;
    HeroNoticesModel heroNotices;
    SlidesModel slides;
    BubblesModel bubbles;
    ShopSignsModel shopSigns;
    DialogModel dialogs;
    PanelDialogModel panels;
    MoveModel move;
    EventModel events;
    CastleModel castle;
    SiegeModel siege;
    CrywolfModel crywolf;
    EventNoticeModel notices;
    Tests::SkinDocuments documents({1024, 768});
    const std::unique_ptr<LoginWindows> login = documents.OpenWindows<LoginWindows>();
    ASSERT_NE(login, nullptr);
    const std::unique_ptr<SelectionWindows> selection = documents.OpenWindows<SelectionWindows>();
    ASSERT_NE(selection, nullptr);
    const std::unique_ptr<LoadingWindows> loading = documents.OpenWindows<LoadingWindows>();
    ASSERT_NE(loading, nullptr);
    const auto cursor = OpenTheCursorWindow(*documents.host);
    ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
    const auto mapBanner = OpenTheMapBannerWindow(*documents.host);
    ASSERT_TRUE(mapBanner.HasValue()) << mapBanner.Error();
    const auto worldLabels = WorldLabelWindows::Open(*documents.host);
    ASSERT_TRUE(worldLabels.HasValue()) << worldLabels.Error();
    const std::string itemTooltipNotes = TooltipContractNotesOf(TooltipDocument::Item);
    const std::string skillTooltipNotes = TooltipContractNotesOf(TooltipDocument::Skill);
    const std::string setTooltipNotes = TooltipContractNotesOf(TooltipDocument::Set);
    const std::string helpsNotes = TooltipContractNotesOf(TooltipDocument::Helps);
    const auto damage = OpenTheDamageWindow(*documents.host);
    ASSERT_TRUE(damage.HasValue()) << damage.Error();
    const std::array<ModelContract, 58> models{{{m_model, OptionsActions},
                                                {keepModel, KeepScreenActions},
                                                {bar.Model(), {}, {}, BarContractNotes},
                                                {inventory.Model(), {}, {}, InventoryContractNotes},
                                                {gridNumbers.Model(), {}},
                                                {shop.Model(), {}, {}, NpcShopContractNotes},
                                                {vault.Model(), {}, {}, VaultContractNotes},
                                                {chaosBox.Model(), {}, {}, ChaosBoxContractNotes},
                                                {keypad.Model(), {}, {}, KeypadContractNotes},
                                                {trainer.Model(), {}, {}, TrainerContractNotes},
                                                {trainerBox.Model(), {}, {}, TrainerBoxContractNotes},
                                                {agreement.Model(), {}, {}, AgreementContractNotes},
                                                {trade.Model(), {}, {}, TradeContractNotes},
                                                {personalShop.Model(), {}, {}, PersonalShopContractNotes},
                                                {character.Model(), {}, {}, CharacterContractNotes},
                                                {pet.Model(), {}, {}, PetContractNotes},
                                                {quest.Model(), {}, {}, QuestContractNotes},
                                                {party.Model(), {}},
                                                {commands.Model(), {}},
                                                {duel.Model(), {}},
                                                {guild.Model(), {}, {}, GuildContractNotes},
                                                {oldWindows.Model(), {}, {}, OldWindowsContractNotes},
                                                {dialogs.Model(), {}, {}, DialogContractNotes},
                                                {panels.Model(), {}, {}, PanelDialogContractNotes},
                                                {move.Model(), {}, {}, MoveContractNotes},
                                                {login->login->Model(), {}},
                                                {login->servers->Model(), {}},
                                                {login->bar->Model(), {}},
                                                {login->credits->Model(), {}},
                                                {login->menu->Model(),
                                                 {},
                                                 "season1's document does not read `anotherServer`: the other-server "
                                                 "button is hidden while `serverState` says it is disabled."},
                                                {login->notice->Model(),
                                                 {},
                                                 "`textNumber` is the number in `Text.bmd` of the notice's text, the "
                                                 "first of two, for a skin's own words where the game's are empty. "
                                                 "season1's document does not read it."},
                                                {login->texts->Model(), {}},
                                                {selection->bar->Model(), {}},
                                                {selection->createBase->Model(), {}},
                                                {selection->create->Model(), {}},
                                                {selection->balloons->Model(), {}},
                                                {loading->loading->Model(), {}},
                                                {loading->worldLoading->Model(), {}},
                                                {itemTooltip.Model(), {}, {}, itemTooltipNotes},
                                                {skillTooltip.Model(), {}, {}, skillTooltipNotes},
                                                {setTooltip.Model(), {}, {}, setTooltipNotes},
                                                {helps.Model(), {}, {}, helpsNotes},
                                                {chatLog.Model(), {}, {}, ChatLogContractNotes},
                                                {chatInput.Model(), {}, {}, ChatInputContractNotes},
                                                {messages.Model(), {}, {}, MessagesContractNotes},
                                                {heroNotices.Model(), {}, {}, HeroNoticesContractNotes},
                                                {slides.Model(), {}, {}, SlidesContractNotes},
                                                {bubbles.Model(), {}, {}, BubblesContractNotes},
                                                {shopSigns.Model(), {}, {}, ShopSignsContractNotes},
                                                {events.Model(), {}, {}, EventContractNotes},
                                                {castle.Model(), {}, {}, CastleContractNotes},
                                                {siege.Model(), {}, {}, SiegeContractNotes},
                                                {notices.Model(), {}, {}, EventNoticeContractNotes},
                                                {crywolf.Model(), {}, {}, CrywolfContractNotes},
                                                {damage.Value()->Model(), {}, {}, DamageContractNotes},
                                                {cursor.Value()->Model(), {}, {}, CursorContractNotes},
                                                {mapBanner.Value()->Model(), {}, {}, MapBannerContractNotes},
                                                {worldLabels.Value()->Model(), {}, {}, WorldLabelContractNotes}}};

    EXPECT_EQ(std::string(bytes->begin(), bytes->end()), ContractsText(models));
}

// A record list names the fields of its items, and the zones the documents may name come after the actions.
TEST(ContractsTextTest, ListsRecordListsAndZones)
{
    float life = 0.0f;
    std::vector<Gui::GuiRecord> skills;
    Gui::GuiModel model{"bar"};
    model.BindExact("life", &life);
    model.Bind("skills", &skills, {"icon", "slot"});
    model.Action("close");
    model.Zone("skill");
    model.Zone("skillList");
    const std::array<ModelContract, 1> models{{{model, {}}}};

    const std::string text = ContractsText(models);

    EXPECT_TRUE(text.ends_with("\n## bar\n"
                               "\n"
                               "| Field | Kind |\n"
                               "| --- | --- |\n"
                               "| `life` | exact float |\n"
                               "| `skills` | list of records (icon, slot) |\n"
                               "\n"
                               "Actions:\n"
                               "\n"
                               "- `close()`\n"
                               "\n"
                               "Zones:\n"
                               "\n"
                               "- `skill`\n"
                               "- `skillList`\n"))
        << text;
}

// A model's note comes after its fields, before its zones and actions.
TEST(ContractsTextTest, PutsAModelsNoteAfterItsFields)
{
    bool dragons = false;
    Gui::GuiModel model{"bar"};
    model.Bind("dragons", &dragons);
    model.Zone("skill");
    const std::array<ModelContract, 1> models{{{model, {}, "season1 does not read `dragons`."}}};

    const std::string text = ContractsText(models);

    EXPECT_TRUE(text.ends_with("| `dragons` | bool |\n"
                               "\n"
                               "season1 does not read `dragons`.\n"
                               "\n"
                               "Zones:\n"
                               "\n"
                               "- `skill`\n"))
        << text;
}

// A model without actions, as the bar's (its documents take no input), lists none.
TEST(ContractsTextTest, LeavesOutTheActionsOfAModelWithNone)
{
    bool dragons = false;
    Gui::GuiModel model{"bar"};
    model.Bind("dragons", &dragons);
    model.Zone("skill");
    const std::array<ModelContract, 1> models{{{model, {}}}};

    const std::string text = ContractsText(models);

    EXPECT_TRUE(text.ends_with("\n## bar\n"
                               "\n"
                               "| Field | Kind |\n"
                               "| --- | --- |\n"
                               "| `dragons` | bool |\n"
                               "\n"
                               "Zones:\n"
                               "\n"
                               "- `skill`\n"))
        << text;
}

// What no field says goes after the zones, as a paragraph under "Notes".
TEST(ContractsTextTest, ListsTheNotesOfAModelAfterItsZones)
{
    bool shown = false;
    Gui::GuiModel model{"guild"};
    model.Bind("shown", &shown);
    model.Zone("close");
    const std::array<ModelContract, 1> models{{{model, {}, {}, "- A chosen row has a band."}}};

    const std::string text = ContractsText(models);

    EXPECT_TRUE(text.ends_with("Zones:\n"
                               "\n"
                               "- `close`\n"
                               "\n"
                               "Notes:\n"
                               "\n"
                               "- A chosen row has a band.\n"))
        << text;
}

// 20 resolutions, the 16th chosen, and a document whose list has room for 5 of them.
class LongResolutionList : public ::testing::Test
{
protected:
    static constexpr int Chosen = 15;
    static constexpr int Rows = 5;
    static constexpr int Count = 20;
    static constexpr int LastFirst = Count - Rows;
    static constexpr int FirstOpened = Chosen - (Rows - 1);

    static OptionsView ChosenView()
    {
        OptionsView view;
        view.resolution = Chosen;
        return view;
    }

    OptionsOutcome Send(std::string action, std::vector<Gui::GuiValue> arguments)
    {
        m_model.Queue(Gui::GuiAction{.name = std::move(action), .arguments = std::move(arguments)});
        return m_panel.Step();
    }

    OptionsOutcome Open()
    {
        return Send("dropdown", {std::string("resolution"), Rows});
    }

    OptionsOutcome Scroll(Gui::GuiValue rows)
    {
        return Send("scroll", {std::move(rows)});
    }

    [[nodiscard]] int First() const
    {
        return FieldOf<int>(m_model, "resolutionsFirst");
    }

    [[nodiscard]] int Shown() const
    {
        return FieldOf<int>(m_model, "resolutionsShown");
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    FakeOptionsTarget m_target;
    Gui::GuiModel m_model{std::string(OptionsModelName)};
    std::vector<Platform::Resolution> m_sizes = Tests::ManySizes();
    OptionsPanel m_panel{m_model, ChosenView(), ChosenView(), m_sizes, FullHdScreen, m_target, m_log};
};

TEST_F(LongResolutionList, OpeningItShowsTheDocumentsRows)
{
    (void)Open();

    EXPECT_EQ(Shown(), Rows);
}

TEST_F(LongResolutionList, OpeningItShowsTheRowsToTheDocuments)
{
    (void)Open();

    const std::vector<std::string> changed = m_model.TakeChanged();
    EXPECT_NE(std::ranges::find(changed, "resolutionsShown"), changed.end());
}

TEST_F(LongResolutionList, TheResolutionsShownEndWithTheChosenOne)
{
    (void)Open();

    EXPECT_EQ(First(), FirstOpened);
}

TEST_F(LongResolutionList, OpeningItShowsTheChosenOne)
{
    (void)Open();
    (void)Send("set", {std::string("resolution"), 2});
    (void)Scroll(LastFirst);

    (void)Open();

    EXPECT_EQ(First(), 0);
}

TEST_F(LongResolutionList, AnEmptyDropdownWithRowsClosesIt)
{
    (void)Open();

    (void)Send("dropdown", {std::string(), Rows});

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "");
}

// A document that gives no count has room for every resolution.
TEST_F(LongResolutionList, OpenedWithoutRowsItShowsThemAll)
{
    (void)Send("dropdown", {std::string("resolution")});

    EXPECT_EQ(Shown(), Count);
    EXPECT_EQ(First(), 0);
    EXPECT_TRUE(m_sink.lines.empty());
}

TEST_F(LongResolutionList, ScrollMovesTheResolutionsShown)
{
    (void)Open();

    (void)Scroll(2);

    EXPECT_EQ(First(), FirstOpened + 2);
}

TEST_F(LongResolutionList, ScrollShowsTheChangeToTheDocuments)
{
    (void)Open();
    (void)m_model.TakeChanged();

    (void)Scroll(1);

    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"resolutionsFirst"}));
}

TEST_F(LongResolutionList, ScrollStopsAtTheLastResolutions)
{
    (void)Open();

    (void)Scroll(100);

    EXPECT_EQ(First(), LastFirst);
}

TEST_F(LongResolutionList, ScrollStopsAtTheFirstResolution)
{
    (void)Open();

    (void)Scroll(-100);

    EXPECT_EQ(First(), 0);
}

TEST_F(LongResolutionList, FractionsOfARowAddUp)
{
    (void)Open();

    (void)Scroll(0.5f);
    (void)Scroll(0.5f);

    EXPECT_EQ(First(), FirstOpened + 1);
}

// Wheels send fractions of a row: those past the end are dropped, so the first row back moves the list at once.
TEST_F(LongResolutionList, AWheelPastTheLastRowsKeepsNothingForTheWayBack)
{
    (void)Open();
    (void)Scroll(100);
    (void)Scroll(0.4f);
    (void)Scroll(0.4f);

    (void)Scroll(-1);

    EXPECT_EQ(First(), LastFirst - 1);
}

TEST_F(LongResolutionList, AWheelPastTheFirstRowKeepsNothingForTheWayDown)
{
    (void)Open();
    (void)Scroll(-100);
    (void)Scroll(-0.4f);
    (void)Scroll(-0.4f);

    (void)Scroll(1);

    EXPECT_EQ(First(), 1);
}

TEST_F(LongResolutionList, ScrollKeepsTheListOpen)
{
    (void)Open();

    (void)Scroll(1);

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "resolution");
}

TEST_F(LongResolutionList, AScrollOfTextIsIgnoredWithALogLine)
{
    (void)Open();

    (void)Scroll(std::string("2"));

    EXPECT_EQ(First(), FirstOpened);
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

// A count of rows that is not a whole number above 0, as a skin may write by mistake.
struct BadRows
{
    std::string name;
    Gui::GuiValue rows;
};

void PrintTo(const BadRows& rows, std::ostream* out)
{
    *out << rows.name;
}

class LongResolutionListBadRows : public LongResolutionList, public ::testing::WithParamInterface<BadRows>
{
protected:
    OptionsOutcome OpenWithBadRows()
    {
        return Send("dropdown", {std::string("resolution"), GetParam().rows});
    }
};

TEST_P(LongResolutionListBadRows, TheListShowsThemAllWithALogLine)
{
    (void)OpenWithBadRows();

    EXPECT_EQ(Shown(), Count);
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_P(LongResolutionListBadRows, TheListStillOpens)
{
    (void)OpenWithBadRows();

    EXPECT_EQ(FieldOf<std::string>(m_model, "dropdown"), "resolution");
}

INSTANTIATE_TEST_SUITE_P(OptionsPanel, LongResolutionListBadRows,
                         ::testing::Values(BadRows{"Zero", 0}, BadRows{"Negative", -3}, BadRows{"Fraction", 4.5f},
                                           BadRows{"Text", std::string("5")}, BadRows{"Bool", true}),
                         [](const ::testing::TestParamInfo<BadRows>& rows) { return rows.param.name; });

// A set() of one field and what accept() then saves and applies.
struct SettingRow
{
    std::string field;
    Gui::GuiValue value;
    std::vector<SettingChange> saved;
    std::vector<std::string> calls;
};

void PrintTo(const SettingRow& row, std::ostream* out)
{
    *out << row.field;
}

std::vector<SettingRow> SettingRows()
{
    return {
        {"resolution",
         0,
         {{"Video", "Width", "1280"}, {"Video", "Height", "720"}, {"Video", "DisplayMode", "windowed"}},
         {"SetScreen(1280 x 720, 0)"}},
        {"displayMode",
         1,
         {{"Video", "Width", "1920"}, {"Video", "Height", "1080"}, {"Video", "DisplayMode", "borderless"}},
         {"SetScreen(1920 x 1080, 1)"}},
        {"interfaceSize", 125, {{"Video", "InterfaceScale", "125"}}, {"SetInterfaceSize(125)"}},
        {"vsync", false, {{"Video", "VSync", "off"}}, {"SetVSync(false)"}},
        {"fpsLimit", 144, {{"Video", "MaxFps", "144"}}, {"SetFpsLimit(144)"}},
        {"renderScale", 75, {{"Video", "RenderScale", "75"}}, {"SetSceneScale(75, 0)"}},
        {"sharpness", 40, {{"Video", "Sharpness", "40"}}, {"SetSceneScale(100, 40)"}},
        {"itemGlow", 2, {{"Video", "ItemGlow", "2"}}, {"ApplyOption(GlowDetail, 2)"}},
        {"volume", 7, {{"Audio", "Volume", "7"}}, {"ApplyOption(Volume, 7)"}},
        {"sounds", false, {{"Audio", "SoundOnOff", "0"}}, {"SetSounds(false)"}},
        {"music", false, {{"Audio", "MusicOnOff", "0"}}, {"SetMusic(false)"}},
        {"noticeSound", true, {}, {"ApplyOption(NoticeSound, 1)"}},
        {"autoAttack", false, {}, {"ApplyOption(AutoAttack, 0)"}},
        {"helpBar", false, {}, {"ApplyOption(SlidesOn, 0)"}},
        {"barDragons", 2, {{"Video", "BarDragons", "hidden"}}, {"SetBarDragons(Hidden)"}},
        {"language", 1, {{"Interface", "Language", "es"}}, {"SetLanguage(1)"}},
        {"modernGraphics", true, {{"Experimental", "ModernGraphics", "1"}}, {"SetModernGraphics(true)"}},
        {"smoothEdges", false, {{"Experimental", "SmoothEdges", "0"}}, {"SetModernGraphics(false)"}},
        {"sharpTextures", false, {{"Experimental", "SharpTextures", "0"}}, {"SetModernGraphics(false)"}},
        {"lightGlow", false, {{"Experimental", "LightGlow", "0"}}, {"SetModernGraphics(false)"}},
        {"realShadows", false, {{"Experimental", "RealShadows", "0"}}, {"SetModernGraphics(false)"}},
        {"detailedLight", false, {{"Experimental", "DetailedLight", "0"}}, {"SetModernGraphics(false)"}},
        {"contactShadows", false, {{"Experimental", "ContactShadows", "0"}}, {"SetModernGraphics(false)"}},
        {"softEffects", false, {{"Experimental", "SoftEffects", "0"}}, {"SetModernGraphics(false)"}},
        {"mapColors", false, {{"Experimental", "MapColors", "0"}}, {"SetModernGraphics(false)"}},
    };
}

// What it saves now and what it saves once the player keeps the screen.
std::vector<SettingChange> EverySaved(const OptionsOutcome& outcome)
{
    std::vector<SettingChange> saved = outcome.saved;
    if (outcome.screen.has_value())
        saved.insert(saved.end(), outcome.screen->saved.begin(), outcome.screen->saved.end());
    return saved;
}

class EverySetting : public OptionsPanelTest, public ::testing::WithParamInterface<SettingRow>
{
};

TEST_P(EverySetting, ReachesNothingBeforeAccept)
{
    (void)Set(GetParam().field, GetParam().value);

    EXPECT_TRUE(m_target.calls.empty());
}

TEST_P(EverySetting, SavesItsConfigKeysOnAccept)
{
    (void)Set(GetParam().field, GetParam().value);

    EXPECT_EQ(EverySaved(Accept()), GetParam().saved);
}

TEST_P(EverySetting, ReachesTheGameOnAccept)
{
    (void)Set(GetParam().field, GetParam().value);

    (void)Accept();

    EXPECT_EQ(m_target.calls, GetParam().calls);
}

TEST_P(EverySetting, AsksForNoRestartWhenTheGameAppliesIt)
{
    (void)Set(GetParam().field, GetParam().value);

    EXPECT_FALSE(Accept().restartNeeded);
}

// Turned on when the audio cannot have them now (it started without them): saved, they wait for the next start.
TEST_F(OptionsPanelTest, SoundsTheTargetCannotApplyWaitForARestart)
{
    m_target.audioLive = false;
    (void)Set("sounds", false);

    EXPECT_TRUE(Accept().restartNeeded);
}

TEST_F(OptionsPanelTest, MusicTheTargetCannotApplyWaitsForARestart)
{
    m_target.audioLive = false;
    (void)Set("music", false);

    EXPECT_TRUE(Accept().restartNeeded);
}

INSTANTIATE_TEST_SUITE_P(OptionsPanel, EverySetting, ::testing::ValuesIn(SettingRows()),
                         [](const ::testing::TestParamInfo<SettingRow>& row) { return row.param.field; });
} // namespace
} // namespace Client::GameGui
