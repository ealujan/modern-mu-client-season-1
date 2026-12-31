#include "App/ClientSettings.h"

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "App/GameLoop.h"
#include "App/IScreen.h"
#include "Audio/IAudioSwitches.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiModel.h"
#include "Gui/ModernGraphics.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Gui/WorldOptions.h"
#include "Input/InputState.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Platform/WindowState.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/IScreenReader.h"
#include "Render/Frame/SceneText.h"
#include "Render/IRenderBackend.h"
#include "Render/ITextureStore.h"
#include "Render/InterfaceScale.h"
#include "Render/SceneEffects.h"
#include "Ui/BarDragons.h"
#include "support/BlackScreenReader.h"
#include "support/FakeClock.h"
#include "support/FakeScreen.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingClient.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <ios>
#include <iterator>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// What the options panel saves, as app/ writes it to the config: each change the panel can make is read back by
// ParseConfig as the value the panel meant, so a save never breaks the next start (R29).
namespace Client::App
{
namespace
{
constexpr std::array<Platform::Resolution, 3> Sizes{{{1280, 720}, {1600, 900}, {1920, 1080}}};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Platform::Resolution FullHdSize{1920, 1080};
constexpr int Windowed = static_cast<int>(Platform::DisplayMode::Windowed);
constexpr int Borderless = static_cast<int>(Platform::DisplayMode::Borderless);
constexpr int Fullscreen = static_cast<int>(Platform::DisplayMode::Fullscreen);

// Takes every change now, the screen too, whose keys then wait for the player to keep it (OptionsOutcome::screen).
class LiveTarget final : public GameGui::OptionsTarget
{
public:
    void ApplyOption(const GameGui::OptionsEvent& /*event*/) override {}
    void SetBarDragons(Ui::BarDragons /*dragons*/) override {}
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override {}
    bool SetModernGraphics(const GameGui::ModernGraphics& /*graphics*/) override
    {
        return true;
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
        return true;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return false;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return false;
    }
    GameGui::ScreenAnswer SetScreen(Platform::Resolution /*size*/, int /*displayMode*/) override
    {
        return GameGui::ScreenAnswer::Changed;
    }
    void SetInterfaceSize(int /*percent*/) override {}
    void SetLanguage(int /*language*/) override {}
};

// A set(field, value), accepted, from a view where the field holds something else (StartView, changed by `from` where
// it holds the value already), and what ParseConfig must read back.
struct SavedSetting
{
    std::string name;
    std::string field;
    Gui::GuiValue value;
    std::function<bool(const ClientConfig&)> readBack;
    std::function<void(GameGui::OptionsView&)> from = [](GameGui::OptionsView& /*view*/) {};
};

void PrintTo(const SavedSetting& setting, std::ostream* out)
{
    *out << setting.name;
}

GameGui::OptionsView StartView()
{
    GameGui::OptionsView view;
    view.resolution = 2;
    view.vsync = true;
    view.fpsLimit = 60;
    view.renderScale = 100;
    view.sharpness = 0;
    view.itemGlow = 4;
    view.volume = 5;
    view.sounds = true;
    view.music = true;
    view.barDragons = 0;
    return view;
}

std::vector<SavedSetting> SavedSettings()
{
    using Platform::DisplayMode;
    return {
        {"resolution", "resolution", 0, [](const ClientConfig& c) { return c.width == 1280 && c.height == 720; }},
        {"windowed", "displayMode", 0, [](const ClientConfig& c) { return c.displayMode == DisplayMode::Windowed; },
         [](GameGui::OptionsView& view) { view.displayMode = 2; }},
        {"borderless", "displayMode", 1,
         [](const ClientConfig& c) { return c.displayMode == DisplayMode::Borderless; }},
        {"fullscreen", "displayMode", 2,
         [](const ClientConfig& c) { return c.displayMode == DisplayMode::Fullscreen; }},
        {"interfaceSize", "interfaceSize", 150, [](const ClientConfig& c) { return c.interfaceScale == 150; }},
        {"vsyncOff", "vsync", false, [](const ClientConfig& c) { return c.vsync == Platform::VSyncMode::Off; }},
        {"vsyncOn", "vsync", true, [](const ClientConfig& c) { return c.vsync == Platform::VSyncMode::On; },
         [](GameGui::OptionsView& view) { view.vsync = false; }},
        {"fpsLimit", "fpsLimit", 144, [](const ClientConfig& c) { return c.maxFps == 144; }},
        {"noFpsLimit", "fpsLimit", 0, [](const ClientConfig& c) { return c.maxFps == 0; }},
        {"renderScale", "renderScale", 50, [](const ClientConfig& c) { return c.renderScale == 50; }},
        {"sharpness", "sharpness", 100, [](const ClientConfig& c) { return c.sharpness == 100; }},
        {"noItemGlow", "itemGlow", 0, [](const ClientConfig& c) { return c.itemGlow == 0; }},
        {"itemGlow", "itemGlow", 2, [](const ClientConfig& c) { return c.itemGlow == 2; }},
        {"silence", "volume", 0, [](const ClientConfig& c) { return c.volume == 0; }},
        {"loudest", "volume", 9, [](const ClientConfig& c) { return c.volume == 9; }},
        {"soundsOff", "sounds", false, [](const ClientConfig& c) { return !c.soundOnOff; }},
        {"soundsOn", "sounds", true, [](const ClientConfig& c) { return c.soundOnOff; },
         [](GameGui::OptionsView& view) { view.sounds = false; }},
        {"musicOff", "music", false, [](const ClientConfig& c) { return !c.musicOnOff; }},
        {"musicOn", "music", true, [](const ClientConfig& c) { return c.musicOnOff; },
         [](GameGui::OptionsView& view) { view.music = false; }},
        {"dragonsShown", "barDragons", 1, [](const ClientConfig& c) { return c.barDragons == Ui::BarDragons::Shown; }},
        {"dragonsHidden", "barDragons", 2,
         [](const ClientConfig& c) { return c.barDragons == Ui::BarDragons::Hidden; }},
        {"dragonsAuto", "barDragons", 0, [](const ClientConfig& c) { return c.barDragons == Ui::BarDragons::Auto; },
         [](GameGui::OptionsView& view) { view.barDragons = 1; }},
        {"spanish", "language", 1, [](const ClientConfig& c) { return c.language == "es"; }},
        {"english", "language", 0, [](const ClientConfig& c) { return c.language == "en"; },
         [](GameGui::OptionsView& view) { view.language = 1; }},
        {"modernGraphicsOn", "modernGraphics", true, [](const ClientConfig& c) { return c.modernGraphics.on; }},
        {"modernGraphicsOff", "modernGraphics", false, [](const ClientConfig& c) { return !c.modernGraphics.on; },
         [](GameGui::OptionsView& view) { view.modernGraphics = true; }},
        {"smoothEdges", "smoothEdges", false, [](const ClientConfig& c) { return !c.modernGraphics.effects.edges; }},
        {"sharpTextures", "sharpTextures", false,
         [](const ClientConfig& c) { return !c.modernGraphics.effects.filtering; }},
        {"lightGlow", "lightGlow", false, [](const ClientConfig& c) { return !c.modernGraphics.effects.glow; }},
        {"realShadows", "realShadows", false, [](const ClientConfig& c) { return !c.modernGraphics.effects.shadows; }},
        {"detailedLight", "detailedLight", false,
         [](const ClientConfig& c) { return !c.modernGraphics.effects.light; }},
        {"contactShadows", "contactShadows", false,
         [](const ClientConfig& c) { return !c.modernGraphics.effects.contact; }},
        {"softEffects", "softEffects", false, [](const ClientConfig& c) { return !c.modernGraphics.effects.softness; }},
        {"mapColors", "mapColors", false, [](const ClientConfig& c) { return !c.modernGraphics.effects.grading; }},
    };
}

std::string FileText(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

// What an accept() saves once the player keeps the screen too.
std::vector<GameGui::SettingChange> KeptSaves(const GameGui::OptionsOutcome& outcome)
{
    std::vector<GameGui::SettingChange> saved = outcome.saved;
    if (outcome.screen.has_value())
        saved.insert(saved.end(), outcome.screen->saved.begin(), outcome.screen->saved.end());
    return saved;
}

class EverySavedSetting : public ::testing::TestWithParam<SavedSetting>
{
};

TEST_P(EverySavedSetting, ReadsBackAsThePanelMeantIt)
{
    Tests::RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);
    LiveTarget target;
    Gui::GuiModel model{std::string(GameGui::OptionsModelName)};
    GameGui::OptionsView start = StartView();
    GetParam().from(start);
    GameGui::OptionsPanel panel(model, start, start, Sizes, FullHd, target, log);
    model.Queue({.name = "set", .arguments = {GetParam().field, GetParam().value}});
    model.Queue({.name = "accept", .arguments = {}});
    const std::vector<GameGui::SettingChange> saved = KeptSaves(panel.Step());
    ASSERT_FALSE(saved.empty());
    const Tests::TemporaryFolder folder("client-settings");
    const std::filesystem::path file = folder.Path() / std::string(DefaultConfigFileName);

    const auto written = WriteConfigChanges(file, ConfigChangesOf(saved));
    ASSERT_TRUE(written.HasValue()) << written.Error();
    const auto config = ParseConfig(FileText(file));

    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_TRUE(GetParam().readBack(config.Value())) << FileText(file);
}

INSTANTIATE_TEST_SUITE_P(ClientSettings, EverySavedSetting, ::testing::ValuesIn(SavedSettings()),
                         [](const ::testing::TestParamInfo<SavedSetting>& setting) { return setting.param.name; });

// A render scale and a sharpness, in percent.
struct SceneScale
{
    int renderScale = 0;
    int sharpness = 0;

    friend bool operator==(const SceneScale&, const SceneScale&) = default;
};

// What the backend and the loop were asked, through ClientSettings::Drive.
struct LiveCalls
{
    std::vector<Platform::VSyncMode> vsync;
    std::vector<int> maxFps;
    std::vector<SceneScale> sceneScale;
};

LiveVideo RecordedVideo(LiveCalls& calls, Platform::VSyncMode current)
{
    return LiveVideo{.vsync =
                         [&calls](Platform::VSyncMode wanted)
                     {
                         calls.vsync.push_back(wanted);
                         return wanted;
                     },
                     .maxFps = [&calls](int maxFps) { calls.maxFps.push_back(maxFps); },
                     .sceneScale = [&calls](int renderScale, int sharpness)
                     { calls.sceneScale.push_back({.renderScale = renderScale, .sharpness = sharpness}); },
                     .current = current};
}

class ClientSettingsTest : public ::testing::Test
{
protected:
    [[nodiscard]] ClientSettings Make(const ClientConfig& config, std::filesystem::path file = {})
    {
        return ClientSettings(config, std::move(file), {Sizes.begin(), Sizes.end()}, m_log);
    }

    // A window of `size` on the same monitor.
    [[nodiscard]] static Tests::FakeScreen MonitorWindowAt(Core::PixelSize size)
    {
        return {DisplayOffer{.monitorModes = {Sizes.begin(), Sizes.end()}, .desktop = FullHdSize}, size};
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    // A 1920 x 1080 monitor whose window is at the config's 1600 x 900.
    Tests::FakeScreen m_screen{DisplayOffer{.monitorModes = {Sizes.begin(), Sizes.end()}, .desktop = FullHdSize},
                               {1600, 900}};
};

ClientConfig StartConfig()
{
    ClientConfig config;
    config.width = 1600;
    config.height = 900;
    config.displayMode = Platform::DisplayMode::Borderless;
    config.interfaceScale = 125;
    config.vsync = Platform::VSyncMode::Off;
    config.maxFps = 144;
    config.renderScale = 75;
    config.sharpness = 40;
    config.soundOnOff = false;
    config.musicOnOff = false;
    config.language = "es";
    return config;
}

// R29: the panel starts from the config the game started with.
TEST_F(ClientSettingsTest, FillsThePanelFromTheConfig)
{
    const ClientSettings settings = Make(StartConfig());
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.resolution, 1);
    EXPECT_EQ(view.displayMode, static_cast<int>(Platform::DisplayMode::Borderless));
    EXPECT_EQ(view.interfaceSize, 125);
    EXPECT_FALSE(view.vsync);
    EXPECT_EQ(view.fpsLimit, 144);
    EXPECT_EQ(view.renderScale, 75);
    EXPECT_EQ(view.sharpness, 40);
    EXPECT_FALSE(view.sounds);
    EXPECT_FALSE(view.music);
    EXPECT_EQ(view.language, 1);
}

// A config size the monitor does not list (a window above the maximum, a size from another monitor) is still offered.
TEST_F(ClientSettingsTest, TheConfigSizeIsAmongTheSizes)
{
    ClientConfig config = StartConfig();
    config.width = 1366;
    config.height = 768;
    const ClientSettings settings = Make(config);
    GameGui::OptionsView view;

    settings.Fill(view);

    const std::vector<Platform::Resolution> expected{{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}};
    EXPECT_EQ(settings.Sizes(), expected);
    EXPECT_EQ(view.resolution, 1);
}

TEST_F(ClientSettingsTest, SavingWritesTheChangesToTheConfigFile)
{
    const Tests::TemporaryFolder folder("client-settings-save");
    const std::filesystem::path file = folder.Path() / std::string(DefaultConfigFileName);
    ClientSettings settings = Make(StartConfig(), file);
    const std::array<GameGui::SettingChange, 2> changes{
        {{.section = "Video", .key = "Width", .value = "1280"}, {.section = "Video", .key = "Height", .value = "720"}}};

    settings.Save(GameGui::OptionsView{}, changes);

    const auto config = ParseConfig(FileText(file));
    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_EQ(config.Value().width, 1280);
    EXPECT_EQ(config.Value().height, 720);
}

// R29: a config that cannot be written is a warning in the log, and the game goes on.
TEST_F(ClientSettingsTest, AFailedSaveIsAWarning)
{
    const Tests::TemporaryFolder folder("client-settings-fail");
    // A folder where the file should be.
    ClientSettings settings = Make(StartConfig(), folder.Path());
    const std::array<GameGui::SettingChange, 1> changes{{{.section = "Video", .key = "MaxFps", .value = "60"}}};

    settings.Save(GameGui::OptionsView{}, changes);

    EXPECT_NE(std::ranges::find(m_sink.levels, Core::LogLevel::Warning), m_sink.levels.end());
}

TEST_F(ClientSettingsTest, VSyncReachesTheBackendWhileDriven)
{
    ClientSettings settings = Make(StartConfig());
    LiveCalls calls;
    settings.Drive(RecordedVideo(calls, Platform::VSyncMode::Off));

    settings.SetVSync(true);

    EXPECT_EQ(calls.vsync, std::vector{Platform::VSyncMode::On});
}

// MuMain's rule (EffectiveMaxFps): with VSync on the swap paces the frames, and the cap is off.
TEST_F(ClientSettingsTest, TheLoopHasNoCapWithVSyncOn)
{
    ClientSettings settings = Make(StartConfig());
    LiveCalls calls;
    settings.Drive(RecordedVideo(calls, Platform::VSyncMode::Off));

    settings.SetVSync(true);

    EXPECT_EQ(calls.maxFps, std::vector{0});
}

TEST_F(ClientSettingsTest, TheFpsCapReachesTheLoopWithVSyncOff)
{
    ClientSettings settings = Make(StartConfig());
    LiveCalls calls;
    settings.Drive(RecordedVideo(calls, Platform::VSyncMode::Off));

    settings.SetFpsLimit(60);

    EXPECT_EQ(calls.maxFps, std::vector{60});
}

TEST_F(ClientSettingsTest, AfterTheLoopNothingIsDriven)
{
    ClientSettings settings = Make(StartConfig());
    LiveCalls calls;
    settings.Drive(RecordedVideo(calls, Platform::VSyncMode::Off));
    settings.Drive({});

    settings.SetVSync(true);
    settings.SetFpsLimit(60);
    settings.SetSceneScale(60, 20);

    EXPECT_TRUE(calls.vsync.empty());
    EXPECT_TRUE(calls.maxFps.empty());
    EXPECT_TRUE(calls.sceneScale.empty());
}

TEST_F(ClientSettingsTest, TheLanguageReachesTheGameByItsCode)
{
    ClientSettings settings = Make(StartConfig());
    std::vector<std::string> asked;
    settings.DriveLanguage([&asked](std::string_view language) { asked.emplace_back(language); });

    settings.SetLanguage(0);
    settings.SetLanguage(1);

    EXPECT_EQ(asked, (std::vector<std::string>{"en", "es"}));
}

// Nothing listens after the loop; the panel opened again shows the language chosen.
TEST_F(ClientSettingsTest, TheNextFillHasTheLanguageSet)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveLanguage({});
    settings.SetLanguage(0);
    GameGui::OptionsView view;
    view.language = 1;

    settings.Fill(view);

    EXPECT_EQ(view.language, 0);
}

TEST_F(ClientSettingsTest, TheSceneScaleReachesTheBackendWhileDriven)
{
    ClientSettings settings = Make(StartConfig());
    LiveCalls calls;
    settings.Drive(RecordedVideo(calls, Platform::VSyncMode::Off));

    settings.SetSceneScale(60, 20);

    EXPECT_EQ(calls.sceneScale, (std::vector<SceneScale>{{.renderScale = 60, .sharpness = 20}}));
}

// The panel opened again shows the scale the game draws at now.
TEST_F(ClientSettingsTest, TheNextFillHasTheSceneScaleSet)
{
    ClientSettings settings = Make(StartConfig());
    settings.SetSceneScale(60, 20);
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.renderScale, 60);
    EXPECT_EQ(view.sharpness, 20);
}

constexpr Render::SceneEffects GlowAlone{.glow = true};
constexpr GameGui::ModernGraphics GlowingGraphics{.on = true, .effects = GlowAlone};

TEST_F(ClientSettingsTest, FillsThePanelWithTheConfigsModernGraphics)
{
    ClientConfig config = StartConfig();
    config.modernGraphics = GlowingGraphics;
    const ClientSettings settings = Make(config);
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(GameGui::ModernGraphicsOf(view), GlowingGraphics);
}

TEST_F(ClientSettingsTest, TheModernGraphicsReachARendererThatDrawsThem)
{
    ClientSettings settings = Make(StartConfig());
    std::vector<Render::SceneEffects> drawn;
    LiveCalls calls;
    LiveVideo video = RecordedVideo(calls, Platform::VSyncMode::On);
    video.sceneEffects = [&drawn](const Render::SceneEffects& effects) { drawn.push_back(effects); };
    settings.Drive(video);

    EXPECT_TRUE(settings.TakesModernGraphicsNow(true));
    EXPECT_TRUE(settings.SetModernGraphics(GlowingGraphics));
    EXPECT_TRUE(settings.SetModernGraphics({.on = false, .effects = GlowAlone}));

    EXPECT_EQ(drawn, (std::vector<Render::SceneEffects>{GlowAlone, {}}));
}

TEST_F(ClientSettingsTest, OverOpenGlTheModernGraphicsTurnedOnWaitForTheNextStart)
{
    ClientSettings settings = Make(StartConfig());
    settings.Drive({});

    EXPECT_FALSE(settings.TakesModernGraphicsNow(true));
    EXPECT_FALSE(settings.SetModernGraphics(GlowingGraphics));
    EXPECT_TRUE(settings.TakesModernGraphicsNow(false));
    EXPECT_TRUE(settings.SetModernGraphics({}));
}

TEST_F(ClientSettingsTest, TheNextFillHasTheModernGraphicsSet)
{
    ClientSettings settings = Make(StartConfig());
    static_cast<void>(settings.SetModernGraphics(GlowingGraphics));
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(GameGui::ModernGraphicsOf(view), GlowingGraphics);
}

// The audio device's switches: each call written down, each answered with `live`.
class RecordingAudio final : public Audio::IAudioSwitches
{
public:
    bool SetEffectsOn(bool on) override
    {
        effects.push_back(on);
        return live;
    }
    bool SetMusicOn(bool on) override
    {
        music.push_back(on);
        return live;
    }
    bool TakesEffectsNow(bool /*on*/) const override
    {
        return effectsLive;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return musicLive;
    }

    std::vector<bool> effects;
    std::vector<bool> music;
    // What SetEffectsOn and SetMusicOn answer.
    bool live = true;
    // What the queries answer, each from its own state.
    bool effectsLive = true;
    bool musicLive = true;
};

TEST_F(ClientSettingsTest, TheSoundsReachTheAudio)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    settings.DriveAudio(&audio);

    static_cast<void>(settings.SetSounds(true));

    EXPECT_EQ(audio.effects, std::vector{true});
}

TEST_F(ClientSettingsTest, TheSoundsAreWhatTheAudioAnswers)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    audio.live = false;
    settings.DriveAudio(&audio);

    EXPECT_FALSE(settings.SetSounds(true));
}

TEST_F(ClientSettingsTest, TheMusicReachesTheAudio)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    settings.DriveAudio(&audio);

    static_cast<void>(settings.SetMusic(false));

    EXPECT_EQ(audio.music, std::vector{false});
}

TEST_F(ClientSettingsTest, TheMusicIsWhatTheAudioAnswers)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    settings.DriveAudio(&audio);

    EXPECT_TRUE(settings.SetMusic(true));
}

// No audio device (it did not open): nothing is heard, so off is at once and on waits for the next start.
TEST_F(ClientSettingsTest, WithoutAudioSoundsTurnedOnWaitForTheNextStart)
{
    ClientSettings settings = Make(StartConfig());

    EXPECT_FALSE(settings.SetSounds(true));
}

TEST_F(ClientSettingsTest, WithoutAudioMusicTurnedOnWaitsForTheNextStart)
{
    ClientSettings settings = Make(StartConfig());

    EXPECT_FALSE(settings.SetMusic(true));
}

// What the panel asks before Aceptar: what SetSounds and SetMusic would answer.
TEST_F(ClientSettingsTest, TheSoundsTakeNowWhatTheAudioTakes)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    audio.effectsLive = false;
    settings.DriveAudio(&audio);

    EXPECT_FALSE(settings.TakesSoundsNow(true));
}

TEST_F(ClientSettingsTest, TheSoundsTakeNowWhenTheAudioEffectsAreRunning)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    settings.DriveAudio(&audio);

    EXPECT_TRUE(settings.TakesSoundsNow(true));
}

TEST_F(ClientSettingsTest, TheSoundsReadTheEffectsAndNotTheMusic)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    audio.musicLive = false;
    settings.DriveAudio(&audio);

    EXPECT_TRUE(settings.TakesSoundsNow(true));
}

TEST_F(ClientSettingsTest, TheMusicTakesNowWhatTheAudioTakes)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    audio.musicLive = false;
    settings.DriveAudio(&audio);

    EXPECT_FALSE(settings.TakesMusicNow(true));
}

TEST_F(ClientSettingsTest, TheMusicTakesNowWhenTheAudioMusicIsRunning)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    settings.DriveAudio(&audio);

    EXPECT_TRUE(settings.TakesMusicNow(true));
}

TEST_F(ClientSettingsTest, TheMusicReadsTheMusicAndNotTheEffects)
{
    ClientSettings settings = Make(StartConfig());
    RecordingAudio audio;
    audio.effectsLive = false;
    settings.DriveAudio(&audio);

    EXPECT_TRUE(settings.TakesMusicNow(true));
}

TEST_F(ClientSettingsTest, WithoutAudioSoundsAndMusicTurnedOnCannotStartNow)
{
    const ClientSettings settings = Make(StartConfig());

    EXPECT_FALSE(settings.TakesSoundsNow(true));
    EXPECT_FALSE(settings.TakesMusicNow(true));
}

TEST_F(ClientSettingsTest, WithoutAudioWhatIsTurnedOffCanStopNow)
{
    const ClientSettings settings = Make(StartConfig());

    EXPECT_TRUE(settings.TakesSoundsNow(false));
    EXPECT_TRUE(settings.TakesMusicNow(false));
}

TEST_F(ClientSettingsTest, WithoutAudioWhatIsTurnedOffIsOffAtOnce)
{
    ClientSettings settings = Make(StartConfig());

    EXPECT_TRUE(settings.SetSounds(false));
    EXPECT_TRUE(settings.SetMusic(false));
}

// No window to change (DriveScreen was not called): the screen is refused.
TEST_F(ClientSettingsTest, WithoutAWindowTheScreenIsRefused)
{
    ClientSettings settings = Make(StartConfig());

    EXPECT_EQ(settings.SetScreen({1280, 720}, Windowed), GameGui::ScreenAnswer::Refused);
}

// Planned with the start's rules (App::ChangeTheScreen) and handed to the window.
TEST_F(ClientSettingsTest, TheScreenGoesToTheWindow)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);

    ASSERT_NE(settings.SetScreen({1280, 720}, Windowed), GameGui::ScreenAnswer::Refused);

    ASSERT_EQ(m_screen.Changes().size(), 1U);
    EXPECT_EQ(m_screen.Changes().front().size, (Platform::Resolution{1280, 720}));
    EXPECT_EQ(m_screen.Changes().front().mode, Platform::DisplayMode::Windowed);
}

TEST_F(ClientSettingsTest, TheNextFillHasTheScreenTheWindowGot)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    static_cast<void>(settings.SetScreen({1280, 720}, Windowed));
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.resolution, 0);
    EXPECT_EQ(view.displayMode, Windowed);
}

// Fullscreen takes the display's closest mode, which may be larger than the size asked: the panel shows what it got.
TEST_F(ClientSettingsTest, TheNextFillHasTheSizeOfTheModeTheWindowGot)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    m_screen.Picks({1920, 1080});
    static_cast<void>(settings.SetScreen({1600, 900}, Fullscreen));
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.resolution, 2);
    EXPECT_EQ(view.displayMode, Fullscreen);
}

TEST_F(ClientSettingsTest, AModeTheWindowGotOutsideTheSizesIsAmongThem)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    m_screen.Picks({1680, 1050});
    static_cast<void>(settings.SetScreen({1600, 900}, Fullscreen));
    GameGui::OptionsView view;

    settings.Fill(view);

    const std::vector<Platform::Resolution> expected{{1280, 720}, {1600, 900}, {1680, 1050}, {1920, 1080}};
    EXPECT_EQ(settings.Sizes(), expected);
    EXPECT_EQ(view.resolution, 2);
}

// Review Focus 1: the window stays as it was, and so does what the panel shows.
TEST_F(ClientSettingsTest, AScreenTheWindowRefusesIsRefused)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    m_screen.Refuse("the display has no mode for fullscreen");

    EXPECT_EQ(settings.SetScreen({1280, 720}, Fullscreen), GameGui::ScreenAnswer::Refused);
}

TEST_F(ClientSettingsTest, AScreenTheWindowRefusesLeavesTheFillAsItWas)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    m_screen.Refuse("the display has no mode for fullscreen");
    static_cast<void>(settings.SetScreen({1280, 720}, Fullscreen));
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.resolution, 1);
    EXPECT_EQ(view.displayMode, static_cast<int>(Platform::DisplayMode::Borderless));
}

TEST_F(ClientSettingsTest, AScreenTheWindowRefusesIsLoggedWithWhy)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    m_screen.Refuse("the display has no mode for fullscreen");

    static_cast<void>(settings.SetScreen({1280, 720}, Fullscreen));

    ASSERT_EQ(m_sink.lines.size(), 1U);
    EXPECT_EQ(m_sink.levels.front(), Core::LogLevel::Warning);
    EXPECT_NE(m_sink.lines.front().find("the display has no mode for fullscreen"), std::string::npos)
        << m_sink.lines.front();
}

// The panel's view keeps the screen before until the player keeps the new one: the screen is the window's.
TEST_F(ClientSettingsTest, ASaveKeepsTheScreenTheWindowHas)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    static_cast<void>(settings.SetScreen({1280, 720}, Windowed));
    GameGui::OptionsView saved;
    saved.resolution = 2;
    saved.displayMode = Fullscreen;
    settings.Save(saved, {});
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.resolution, 0);
    EXPECT_EQ(view.displayMode, Windowed);
}

// Borderless covers the desktop whatever size it was asked: the panel shows the size the player chose.
TEST_F(ClientSettingsTest, TheNextFillHasTheBorderlessSizeChosen)
{
    ClientSettings settings = Make(StartConfig());
    settings.DriveScreen(&m_screen);
    static_cast<void>(settings.SetScreen({1280, 720}, Borderless));
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.resolution, 0);
}

// Borderless covers the desktop whatever size it is asked: another size leaves the window as it was.
TEST_F(ClientSettingsTest, ABorderlessSizeLeavesTheWindowUnchanged)
{
    ClientSettings settings = Make(StartConfig());
    Tests::FakeScreen desktop = MonitorWindowAt({1920, 1080});
    settings.DriveScreen(&desktop);

    EXPECT_EQ(settings.SetScreen({1280, 720}, Borderless), GameGui::ScreenAnswer::Unchanged);
}

// Windowed at the desktop's size after borderless: the window's size stays, its mode does not.
TEST_F(ClientSettingsTest, AnotherModeAtTheSameSizeChangesTheWindow)
{
    ClientSettings settings = Make(StartConfig());
    Tests::FakeScreen desktop = MonitorWindowAt({1920, 1080});
    settings.DriveScreen(&desktop);

    EXPECT_EQ(settings.SetScreen({1920, 1080}, Windowed), GameGui::ScreenAnswer::Changed);
}

// The size the panel's resolution row shows.
Platform::Resolution RowShown(const ClientSettings& settings)
{
    GameGui::OptionsView view;
    settings.Fill(view);
    return settings.Sizes().at(static_cast<std::size_t>(view.resolution));
}

// A game started in fullscreen shows the mode the window got, as a change to the same fullscreen does.
TEST_F(ClientSettingsTest, AFullscreenStartShowsTheRowAChangeToItShows)
{
    ClientConfig fullscreen = StartConfig();
    fullscreen.displayMode = Platform::DisplayMode::Fullscreen;
    Tests::FakeScreen startedThere = MonitorWindowAt({1680, 1050});
    ClientSettings started = Make(fullscreen);
    started.DriveScreen(&startedThere);
    ClientSettings changed = Make(StartConfig());
    changed.DriveScreen(&m_screen);
    m_screen.Picks({1680, 1050});
    static_cast<void>(changed.SetScreen({1600, 900}, Fullscreen));

    EXPECT_EQ(RowShown(started), RowShown(changed));
}

// The options panel over the settings, as the scenes open it, with each accept() kept as Mantener keeps it: the config
// file then holds what the next start opens.
class ScreenThroughThePanel : public ClientSettingsTest
{
protected:
    ScreenThroughThePanel()
    {
        m_settings.DriveScreen(&m_screen);
    }

    // Opens a panel on what the settings fill, gives it `sets` (field, value), accepts and keeps the new screen.
    void AcceptAndKeep(std::initializer_list<std::pair<std::string, int>> sets)
    {
        GameGui::OptionsView start;
        m_settings.Fill(start);
        Gui::GuiModel model{std::string(GameGui::OptionsModelName)};
        GameGui::OptionsPanel panel(model, start, start, m_settings.Sizes(), FullHd, m_target, m_log);
        for (const auto& [field, value] : sets)
        {
            model.Queue({.name = "set", .arguments = {field, value}});
        }
        model.Queue({.name = "accept", .arguments = {}});
        const GameGui::OptionsOutcome outcome = panel.Step();
        m_settings.Save(panel.View(), KeptSaves(outcome));
    }

    [[nodiscard]] int Row(Platform::Resolution size) const
    {
        const std::vector<Platform::Resolution> sizes = m_settings.Sizes();
        return static_cast<int>(std::distance(sizes.begin(), std::ranges::find(sizes, size)));
    }

    // The screen the next start opens, from the config file.
    [[nodiscard]] Platform::Resolution SavedSize() const
    {
        const auto config = ParseConfig(FileText(m_file));
        EXPECT_TRUE(config.HasValue()) << FileText(m_file);
        return config.HasValue() ? Platform::Resolution{config.Value().width, config.Value().height}
                                 : Platform::Resolution{};
    }

    static ClientConfig WindowedConfig()
    {
        ClientConfig config = StartConfig();
        config.displayMode = Platform::DisplayMode::Windowed;
        return config;
    }

    Tests::TemporaryFolder m_folder{"client-settings-screen"};
    std::filesystem::path m_file = m_folder.Path() / std::string(DefaultConfigFileName);
    ClientSettings m_settings = Make(WindowedConfig(), m_file);
    GameGui::OptionsSettings m_options;
    Ui::BarDragons m_dragons = Ui::BarDragons::Auto;
    GameGui::LocalOptionsTarget m_target{m_options, m_dragons, &m_settings};
};

// Fullscreen asked at 1600 x 900 got 1680 x 1050: a change of the mode alone keeps the size the window had.
TEST_F(ScreenThroughThePanel, AModeChangedAloneSavesTheSizeTheWindowHad)
{
    m_screen.Picks({1680, 1050});
    AcceptAndKeep({{"displayMode", Fullscreen}});

    AcceptAndKeep({{"displayMode", Windowed}});

    EXPECT_EQ(SavedSize(), (Platform::Resolution{1680, 1050}));
}

TEST_F(ScreenThroughThePanel, WindowedAfterABorderlessSizeOpensAtTheSizeChosen)
{
    AcceptAndKeep({{"resolution", Row({1280, 720})}, {"displayMode", Borderless}});

    AcceptAndKeep({{"displayMode", Windowed}});

    ASSERT_FALSE(m_screen.Changes().empty());
    EXPECT_EQ(m_screen.Changes().back().size, (Platform::Resolution{1280, 720}));
}

TEST_F(ScreenThroughThePanel, WindowedAfterABorderlessSizeSavesTheSizeChosen)
{
    AcceptAndKeep({{"resolution", Row({1280, 720})}, {"displayMode", Borderless}});

    AcceptAndKeep({{"displayMode", Windowed}});

    EXPECT_EQ(SavedSize(), (Platform::Resolution{1280, 720}));
}

TEST_F(ClientSettingsTest, TheInterfaceSizeReachesTheEngine)
{
    const Tests::ScopedInterfaceScale scale(Render::DefaultInterfaceScalePercent);
    ClientSettings settings = Make(StartConfig());

    settings.SetInterfaceSize(150);

    EXPECT_EQ(Render::InterfaceScalePercent(), 150);
}

TEST_F(ClientSettingsTest, TheNextFillHasTheInterfaceSizeSet)
{
    const Tests::ScopedInterfaceScale scale(Render::DefaultInterfaceScalePercent);
    ClientSettings settings = Make(StartConfig());
    settings.SetInterfaceSize(150);
    GameGui::OptionsView view;

    settings.Fill(view);

    EXPECT_EQ(view.interfaceSize, 150);
}

// The panel opened again shows the switches as they were set.
TEST_F(ClientSettingsTest, TheNextFillHasTheSoundsAndTheMusicSet)
{
    ClientSettings settings = Make(StartConfig());
    static_cast<void>(settings.SetSounds(true));
    static_cast<void>(settings.SetMusic(true));
    GameGui::OptionsView view;
    view.sounds = false;
    view.music = false;

    settings.Fill(view);

    EXPECT_TRUE(view.sounds);
    EXPECT_TRUE(view.music);
}

// Asks for a VSync and takes `granted`, with `note` when it is not what was asked; records the scene scale.
class FakeBackend final : public Render::IRenderBackend
{
public:
    [[nodiscard]] std::vector<std::string> Describe() const override
    {
        return {};
    }
    [[nodiscard]] Platform::VSyncMode VSync() const override
    {
        return vsync;
    }
    [[nodiscard]] const std::string& VSyncNote() const override
    {
        return note;
    }
    void SetVSync(Platform::VSyncMode wanted) override
    {
        asked.push_back(wanted);
        vsync = granted;
    }
    void SetSceneScale(int renderScalePercent, int sharpnessPercent) override
    {
        sceneScale.push_back({.renderScale = renderScalePercent, .sharpness = sharpnessPercent});
    }
    void SetSceneEffects(const Render::SceneEffects& effects) override
    {
        sceneEffects.push_back(effects);
    }
    [[nodiscard]] bool DrawsSceneEffects() const override
    {
        return drawsEffects;
    }
    void Resize(Core::PixelSize /*size*/) override {}
    void PresentColor(const glm::vec3& /*color*/) override {}
    [[nodiscard]] Render::ITextureStore& Textures() override
    {
        return textures;
    }
    [[nodiscard]] Render::Frame::IScreenReader& ScreenReader() override
    {
        return reader;
    }
    [[nodiscard]] Core::Expected<Render::FrameDevices, std::string>
    OpenFrames(Render::Frame::RasterizerFactory /*fonts*/) override
    {
        return Core::Unexpected(std::string("sin frames"));
    }
    [[nodiscard]] Render::Frame::FrameCounts TakeCounts() override
    {
        return {};
    }
    [[nodiscard]] std::optional<std::string> Failure() const override
    {
        return std::nullopt;
    }

    Platform::VSyncMode vsync = Platform::VSyncMode::On;
    Platform::VSyncMode granted = Platform::VSyncMode::Off;
    std::string note;
    std::vector<Platform::VSyncMode> asked;
    std::vector<SceneScale> sceneScale;
    std::vector<Render::SceneEffects> sceneEffects;
    bool drawsEffects = true;
    Tests::FakeTextureStore textures;
    Tests::BlackScreenReader reader;
};

// LiveVideoOf: Main's wiring of the panel's live settings to the backend and the loop.
class LiveVideoTest : public ::testing::Test
{
protected:
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::RecordingClient m_client{m_clock};
    GameLoop m_loop{m_clock, m_client};
    FakeBackend m_backend;
};

TEST_F(LiveVideoTest, StartsFromTheBackendsVSync)
{
    m_backend.vsync = Platform::VSyncMode::Adaptive;

    EXPECT_EQ(LiveVideoOf(m_backend, m_loop, m_log).current, Platform::VSyncMode::Adaptive);
}

TEST_F(LiveVideoTest, AsksTheBackendForTheVSync)
{
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);

    static_cast<void>(live.vsync(Platform::VSyncMode::On));

    EXPECT_EQ(m_backend.asked, std::vector{Platform::VSyncMode::On});
}

// The driver's answer, not the request: on Xvfb On becomes Off.
TEST_F(LiveVideoTest, GivesTheVSyncTheBackendGot)
{
    m_backend.granted = Platform::VSyncMode::Off;
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);

    EXPECT_EQ(live.vsync(Platform::VSyncMode::On), Platform::VSyncMode::Off);
}

TEST_F(LiveVideoTest, LogsTheBackendsNoteAsAWarning)
{
    m_backend.note = "That operation is not supported";
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);

    static_cast<void>(live.vsync(Platform::VSyncMode::On));

    EXPECT_EQ(m_sink.lines, std::vector<std::string>{"[warning] That operation is not supported"});
}

TEST_F(LiveVideoTest, AVSyncWithoutANoteLogsNothing)
{
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);

    static_cast<void>(live.vsync(Platform::VSyncMode::Off));

    EXPECT_TRUE(m_sink.lines.empty());
}

// GameLoopTest.ACapSetWhileRunningSleepsFromTheNextFrame through LiveVideo: the frame after the cap sleeps to 20 ms.
TEST_F(LiveVideoTest, TheFpsCapReachesTheLoop)
{
    using namespace std::chrono_literals;
    m_client.stepCost = 5ms;
    Input::InputState input;
    static_cast<void>(m_loop.RunFrame(Platform::WindowState{}, input));
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);

    live.maxFps(50);
    static_cast<void>(m_loop.RunFrame(Platform::WindowState{}, input));

    ASSERT_EQ(m_clock.Sleeps().size(), 2u);
    EXPECT_EQ(m_clock.Sleeps()[1], 15ms);
}

TEST_F(LiveVideoTest, TheSceneScaleReachesTheBackend)
{
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);

    live.sceneScale(60, 20);

    EXPECT_EQ(m_backend.sceneScale, (std::vector<SceneScale>{{.renderScale = 60, .sharpness = 20}}));
}

TEST_F(LiveVideoTest, TheSceneEffectsReachABackendThatDrawsThem)
{
    const LiveVideo live = LiveVideoOf(m_backend, m_loop, m_log);
    ASSERT_TRUE(live.sceneEffects);

    live.sceneEffects(GlowAlone);

    EXPECT_EQ(m_backend.sceneEffects, std::vector{GlowAlone});
}

TEST_F(LiveVideoTest, ABackendThatDrawsNoEffectsIsNotAskedForThem)
{
    m_backend.drawsEffects = false;

    EXPECT_FALSE(LiveVideoOf(m_backend, m_loop, m_log).sceneEffects);
}
} // namespace
} // namespace Client::App
