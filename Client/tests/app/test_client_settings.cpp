#include "App/ClientSettings.h"

#include "App/Config.h"
#include "App/ConfigWriter.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "FrontEnd/OptionsWindow.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsTarget.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/VSyncMode.h"
#include "Ui/BarDragons.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <ostream>
#include <string>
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
    void ApplyOption(const FrontEnd::OptionsEvent& /*event*/) override {}
    void SetBarDragons(Ui::BarDragons /*dragons*/) override {}
    void SetSounds(bool /*on*/) override {}
    void SetMusic(bool /*on*/) override {}
    void SetVSync(bool /*on*/) override {}
    void SetFpsLimit(int /*fps*/) override {}
    void SetRenderScale(int /*percent*/) override {}
    void SetSharpness(int /*percent*/) override {}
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
} // namespace
} // namespace Client::App
