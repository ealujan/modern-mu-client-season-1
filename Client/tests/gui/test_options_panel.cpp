#include "Gui/OptionsPanel.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/Contracts.h"
#include "Gui/GuiModel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Kernel/LoopTiming.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "gui/support/ManySizes.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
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

    OptionsSettings settings;
    std::vector<std::string> calls;
    // What SetSounds and SetMusic answer: false when the audio started without them.
    bool audioLive = true;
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

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    FakeOptionsTarget m_target;
    Gui::GuiModel m_model{std::string(OptionsModelName)};
    OptionsPanel m_panel{m_model, FullHdView(), Sizes, FullHdScreen, m_target, m_log};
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
    const OptionsPanel panel{model, start, Sizes, FullHdScreen, m_target, m_log};

    EXPECT_EQ(FieldOf<int>(model, "resolution"), 1);
    EXPECT_EQ(FieldOf<int>(model, "displayMode"), 2);
    EXPECT_FALSE(FieldOf<bool>(model, "vsync"));
    EXPECT_EQ(FieldOf<int>(model, "fpsLimit"), 60);
    EXPECT_EQ(FieldOf<int>(model, "volume"), 3);
    EXPECT_FALSE(FieldOf<bool>(model, "helpBar"));
    EXPECT_EQ(FieldOf<int>(model, "barDragons"), 1);
}

TEST_F(OptionsPanelTest, TheResolutionsAreTheSizesAsWidthByHeight)
{
    EXPECT_EQ(FieldOf<std::vector<std::string>>(m_model, "resolutions"),
              (std::vector<std::string>{"1280 x 720", "1600 x 900", "1920 x 1080"}));
}

TEST_F(OptionsPanelTest, TheScreenIsTheCurrentSizeAsWidthByHeight)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    const OptionsPanel panel{model, FullHdView(), Sizes, {1600, 900}, m_target, m_log};

    EXPECT_EQ(FieldOf<std::string>(model, "screen"), "1600 x 900");
}

TEST_F(OptionsPanelTest, TheSizeTopIsTheCurrentScreens)
{
    Gui::GuiModel model{std::string(OptionsModelName)};
    const OptionsPanel panel{model, FullHdView(), Sizes, {1280, 720}, m_target, m_log};

    EXPECT_EQ(FieldOf<int>(model, "interfaceSizeTop"), InterfaceSizeTop(1280, 720));
}

// Another resolution waits for a restart: until then the Hud grows on the screen it has.
TEST_F(OptionsPanelTest, ChoosingAnotherResolutionKeepsTheScreenAndItsTop)
{
    (void)Set("resolution", 0);

    EXPECT_EQ(FieldOf<std::string>(m_model, "screen"), "1920 x 1080");
    EXPECT_EQ(FieldOf<int>(m_model, "interfaceSizeTop"), InterfaceSizeTop(FullHdScreen.width, FullHdScreen.height));
}

TEST_F(OptionsPanelTest, ChangingTheVolumeAppliesAtOnceAndSaves)
{
    const OptionsOutcome outcome = Set("volume", 7);

    EXPECT_EQ(m_target.settings.volume, 7);
    EXPECT_EQ(outcome.saved, (std::vector<SettingChange>{{"Audio", "Volume", "7"}}));
}

TEST_F(OptionsPanelTest, AChangeIsShownToTheDocuments)
{
    (void)Set("volume", 7);

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), 7);
    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"volume"}));
}

TEST_F(OptionsPanelTest, ChangingTheResolutionOnlySaves)
{
    const OptionsOutcome outcome = Set("resolution", 0);

    EXPECT_TRUE(outcome.restartNeeded);
    EXPECT_TRUE(m_target.calls.empty());
    EXPECT_EQ(outcome.saved, (std::vector<SettingChange>{{"Video", "Width", "1280"}, {"Video", "Height", "720"}}));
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

TEST_F(OptionsPanelTest, CloseIsReportedOnce)
{
    EXPECT_TRUE(Send("close", {}).closed);
    EXPECT_FALSE(m_panel.Step().closed);
}

TEST_F(OptionsPanelTest, TheTabActionShowsThatTab)
{
    const OptionsOutcome outcome = Send("tab", {static_cast<int>(OptionsTab::Sonido)});

    EXPECT_EQ(FieldOf<int>(m_model, "tab"), static_cast<int>(OptionsTab::Sonido));
    EXPECT_TRUE(outcome.saved.empty());
}

TEST_F(OptionsPanelTest, SettingTheSameValueSavesNothing)
{
    const OptionsOutcome outcome = Set("volume", OptionsView{}.volume);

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
    const OptionsOutcome outcome = Set("brightness", 7);

    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, AValueOfTheWrongKindIsIgnoredWithALogLine)
{
    const OptionsOutcome outcome = Set("volume", std::string("7"));

    EXPECT_EQ(FieldOf<int>(m_model, "volume"), OptionsView{}.volume);
    EXPECT_TRUE(outcome.saved.empty());
    EXPECT_EQ(m_sink.lines.size(), 1U);
}

TEST_F(OptionsPanelTest, AChoiceOutOfRangeIsIgnoredWithALogLine)
{
    const OptionsOutcome outcome = Set("displayMode", 3);

    EXPECT_EQ(FieldOf<int>(m_model, "displayMode"), 0);
    EXPECT_TRUE(outcome.saved.empty());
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

TEST_F(OptionsPanelTest, ClosingThePanelClosesTheOpenList)
{
    (void)Send("dropdown", {std::string("displayMode")});

    (void)Send("close", {});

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

// R30: once a change waits for the next start, the documents can say so while the panel stays open.
TEST_F(OptionsPanelTest, AChangeThatWaitsForARestartShowsIt)
{
    (void)Set("resolution", 0);

    EXPECT_TRUE(FieldOf<bool>(m_model, "restartNeeded"));
}

TEST_F(OptionsPanelTest, AChangeAppliedAtOnceShowsNoRestart)
{
    (void)Set("volume", 7);

    EXPECT_FALSE(FieldOf<bool>(m_model, "restartNeeded"));
}

TEST_F(OptionsPanelTest, TheRestartStaysShownAfterAChangeAppliedAtOnce)
{
    (void)Set("resolution", 0);
    (void)Set("volume", 7);

    EXPECT_TRUE(FieldOf<bool>(m_model, "restartNeeded"));
}

TEST_F(OptionsPanelTest, TheRestartShownReachesTheDocuments)
{
    (void)Set("resolution", 0);

    EXPECT_EQ(m_model.TakeChanged(), (std::vector<std::string>{"resolution", "restartNeeded"}));
}

TEST_F(OptionsPanelTest, ADocumentCannotShowARestart)
{
    (void)Set("restartNeeded", true);

    EXPECT_FALSE(FieldOf<bool>(m_model, "restartNeeded"));
}

TEST_F(OptionsPanelTest, ContractsFileListsTheModel)
{
    const std::filesystem::path file = Tests::RepoDataDir().parent_path() / "Interface" / "contracts.md";
    const std::optional<std::vector<char>> bytes = Tests::ReadFileBytes(file);
    ASSERT_TRUE(bytes.has_value()) << file;

    EXPECT_EQ(std::string(bytes->begin(), bytes->end()), ContractsText(m_model, OptionsActions));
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
    OptionsPanel m_panel{m_model, ChosenView(), m_sizes, FullHdScreen, m_target, m_log};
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

// A set() of one field: what it saves, what reaches the game at once and whether it waits for a restart.
struct SettingRow
{
    std::string field;
    Gui::GuiValue value;
    std::vector<SettingChange> saved;
    std::vector<std::string> calls;
    bool restartNeeded = false;
};

void PrintTo(const SettingRow& row, std::ostream* out)
{
    *out << row.field;
}

std::vector<SettingRow> SettingRows()
{
    return {
        {"resolution", 0, {{"Video", "Width", "1280"}, {"Video", "Height", "720"}}, {}, true},
        {"displayMode", 1, {{"Video", "DisplayMode", "borderless"}}, {}, true},
        {"interfaceSize", 125, {{"Video", "InterfaceScale", "125"}}, {}, true},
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
    };
}

class EverySetting : public OptionsPanelTest, public ::testing::WithParamInterface<SettingRow>
{
};

TEST_P(EverySetting, SavesItsConfigKeys)
{
    EXPECT_EQ(Set(GetParam().field, GetParam().value).saved, GetParam().saved);
}

TEST_P(EverySetting, ReachesTheGameAtOnceUnlessItWaitsForARestart)
{
    (void)Set(GetParam().field, GetParam().value);

    EXPECT_EQ(m_target.calls, GetParam().calls);
}

TEST_P(EverySetting, AsksForARestartOnlyWhenTheGameCannotApplyIt)
{
    EXPECT_EQ(Set(GetParam().field, GetParam().value).restartNeeded, GetParam().restartNeeded);
}

// Turned on when the audio cannot have them now (it started without them): saved, they wait for the next start.
TEST_F(OptionsPanelTest, SoundsTheAudioStartedWithoutWaitForARestart)
{
    ASSERT_FALSE(Set("sounds", false).restartNeeded);
    m_target.audioLive = false;

    EXPECT_TRUE(Set("sounds", true).restartNeeded);
}

TEST_F(OptionsPanelTest, MusicTheAudioStartedWithoutWaitsForARestart)
{
    ASSERT_FALSE(Set("music", false).restartNeeded);
    m_target.audioLive = false;

    EXPECT_TRUE(Set("music", true).restartNeeded);
}

INSTANTIATE_TEST_SUITE_P(OptionsPanel, EverySetting, ::testing::ValuesIn(SettingRows()),
                         [](const ::testing::TestParamInfo<SettingRow>& row) { return row.param.field; });
} // namespace
} // namespace Client::GameGui
