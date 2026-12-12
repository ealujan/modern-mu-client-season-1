#include "App/ClientSettings.h"

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Ui/BarDragons.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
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

class NoTarget final : public GameGui::OptionsTarget
{
public:
    void ApplyOption(const GameGui::OptionsEvent& /*event*/) override {}
    void SetBarDragons(Ui::BarDragons /*dragons*/) override {}
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
};

// A set(field, value) from a view where the field holds something else, and what ParseConfig must read back.
struct SavedSetting
{
    std::string name;
    std::string field;
    Gui::GuiValue value;
    std::function<bool(const ClientConfig&)> readBack;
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
        {"windowed", "displayMode", 0, [](const ClientConfig& c) { return c.displayMode == DisplayMode::Windowed; }},
        {"borderless", "displayMode", 1,
         [](const ClientConfig& c) { return c.displayMode == DisplayMode::Borderless; }},
        {"fullscreen", "displayMode", 2,
         [](const ClientConfig& c) { return c.displayMode == DisplayMode::Fullscreen; }},
        {"interfaceSize", "interfaceSize", 150, [](const ClientConfig& c) { return c.interfaceScale == 150; }},
        {"vsyncOff", "vsync", false, [](const ClientConfig& c) { return c.vsync == Platform::VSyncMode::Off; }},
        {"fpsLimit", "fpsLimit", 144, [](const ClientConfig& c) { return c.maxFps == 144; }},
        {"noFpsLimit", "fpsLimit", 0, [](const ClientConfig& c) { return c.maxFps == 0; }},
        {"renderScale", "renderScale", 50, [](const ClientConfig& c) { return c.renderScale == 50; }},
        {"sharpness", "sharpness", 100, [](const ClientConfig& c) { return c.sharpness == 100; }},
        {"noItemGlow", "itemGlow", 0, [](const ClientConfig& c) { return c.itemGlow == 0; }},
        {"itemGlow", "itemGlow", 2, [](const ClientConfig& c) { return c.itemGlow == 2; }},
        {"silence", "volume", 0, [](const ClientConfig& c) { return c.volume == 0; }},
        {"loudest", "volume", 9, [](const ClientConfig& c) { return c.volume == 9; }},
        {"soundsOff", "sounds", false, [](const ClientConfig& c) { return !c.soundOnOff; }},
        {"musicOff", "music", false, [](const ClientConfig& c) { return !c.musicOnOff; }},
        {"dragonsShown", "barDragons", 1, [](const ClientConfig& c) { return c.barDragons == Ui::BarDragons::Shown; }},
        {"dragonsHidden", "barDragons", 2,
         [](const ClientConfig& c) { return c.barDragons == Ui::BarDragons::Hidden; }},
    };
}

std::string FileText(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

class EverySavedSetting : public ::testing::TestWithParam<SavedSetting>
{
};

TEST_P(EverySavedSetting, ReadsBackAsThePanelMeantIt)
{
    Tests::RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);
    NoTarget target;
    Gui::GuiModel model{std::string(GameGui::OptionsModelName)};
    GameGui::OptionsView start = StartView();
    // The start holds another value than the one set: a fullscreen start for the windowed row.
    start.displayMode = GetParam().field == "displayMode" && std::get<int>(GetParam().value) == 0 ? 2 : 0;
    GameGui::OptionsPanel panel(model, start, Sizes, FullHd, target, log);
    model.Queue({.name = "set", .arguments = {GetParam().field, GetParam().value}});
    const GameGui::OptionsOutcome outcome = panel.Step();
    ASSERT_FALSE(outcome.saved.empty());
    const Tests::TemporaryFolder folder("client-settings");
    const std::filesystem::path file = folder.Path() / std::string(DefaultConfigFileName);

    const auto written = WriteConfigChanges(file, ConfigChangesOf(outcome.saved));
    ASSERT_TRUE(written.HasValue()) << written.Error();
    const auto config = ParseConfig(FileText(file));

    ASSERT_TRUE(config.HasValue()) << config.Error().message;
    EXPECT_TRUE(GetParam().readBack(config.Value())) << FileText(file);
}

INSTANTIATE_TEST_SUITE_P(ClientSettings, EverySavedSetting, ::testing::ValuesIn(SavedSettings()),
                         [](const ::testing::TestParamInfo<SavedSetting>& setting) { return setting.param.name; });

// What the backend and the loop were asked, through ClientSettings::Drive.
struct LiveCalls
{
    std::vector<Platform::VSyncMode> vsync;
    std::vector<int> maxFps;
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
                     .current = current};
}

class ClientSettingsTest : public ::testing::Test
{
protected:
    [[nodiscard]] ClientSettings Make(const ClientConfig& config, std::filesystem::path file = {})
    {
        return ClientSettings(config, std::move(file), {Sizes.begin(), Sizes.end()}, m_log);
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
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

    EXPECT_TRUE(calls.vsync.empty());
    EXPECT_TRUE(calls.maxFps.empty());
}
} // namespace
} // namespace Client::App
