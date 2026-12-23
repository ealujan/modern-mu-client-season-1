#include "Core/PixelSize.h"
#include "Gui/QuestWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Quests/QuestWindow.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/CharacterScenes.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/PortedBar.h"
#include "support/QuestDocuments.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's quest window against the ported drawing (character Task 9): each recorded state, drawn by the HUD's
// function with the document's port, gives the quads the ported drawing gave, with the colors, the art and the blends,
// and leaves the batch as it did, as recorded before the drawing was deleted (data/quest/quads.txt and handoff.txt);
// the window lies where the game stood it with the layout the step had.
namespace Client::GameGui
{
namespace
{
using Tests::CharacterScene;
using Tests::FamilyState;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

std::filesystem::path QuestData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "quest" / name;
}

FamilyState StateOf(std::string_view name)
{
    for (FamilyState& state : Tests::QuestStates())
    {
        if (state.name == name)
            return std::move(state);
    }
    ADD_FAILURE() << "no state " << name;
    return {};
}

class Season1QuestTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::QuestArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(QuestData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        for (RecordedCase& recorded : Tests::ReadRecordedCases(QuestData("handoff.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_handOffs.emplace(std::move(key), recorded.handOff);
        }
        ASSERT_FALSE(m_quads.empty());
    }

    static std::string Key(Core::PixelSize screen, std::string_view name)
    {
        return std::format("{}x{} {}", screen.width, screen.height, name);
    }

    // The states from `first`, every `step`, on `screen`.
    void ExpectTheStatesOn(Core::PixelSize screen, std::size_t first, std::size_t step)
    {
        const std::vector<FamilyState> states = Tests::QuestStates();
        for (std::size_t index = first; index < states.size(); index += step)
        {
            const FamilyState& state = states[index];
            const std::string key = Key(screen, std::format("{} quest", state.name));
            SCOPED_TRACE(key);
            const Tests::ScopedInterfaceScale scale(state.interfacePercent);
            Tests::QuestWindowsRig windows(screen);
            ASSERT_NE(windows.quests, nullptr);
            CharacterScene scene(m_data);
            const auto drawn = Tests::DrawTheQuestState(scene, state, screen, windows.Ports());
            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
            const auto quads = m_quads.find(key);
            const auto handOff = m_handOffs.find(key);
            ASSERT_NE(quads, m_quads.end());
            ASSERT_NE(handOff, m_handOffs.end());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(
                Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art), quads->second.vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), handOff->second);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            Tests::ExpectNoWarning(windows.documents.sink);
        }
    }

    // The view the HUD fills for `state` with `setUp` over it.
    Quests::QuestView ViewOf(const FamilyState& state, const Tests::SceneSetUp& setUp = {}) const
    {
        Quests::QuestView seen;
        const Quests::QuestPorts ports{.show = [&seen](const Quests::QuestView& view)
                                       {
                                           seen = view;
                                           return std::optional<Kernel::QuestLayout>();
                                       }};
        CharacterScene scene(m_data);
        const FamilyState changed{.name = state.name,
                                  .window = state.window,
                                  .setUp = [&](CharacterScene& on)
                                  {
                                      state.setUp(on);
                                      if (setUp)
                                          setUp(on);
                                  }};
        const auto drawn = Tests::DrawTheQuestState(scene, changed, Xga, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    // The layout the document gives after showing `view`.
    static Kernel::QuestLayout Shown(Tests::QuestWindowsRig& windows, const Quests::QuestView& view)
    {
        const std::optional<Kernel::QuestLayout> layout = windows.quests->Show(view, windows.Canvas());
        EXPECT_TRUE(layout.has_value());
        return layout.value_or(Kernel::QuestLayout{});
    }

    // In every state, alone and beside the character, the layout the step had.
    void ExpectTheOriginalsPlace(Tests::QuestWindowsRig& windows)
    {
        SCOPED_TRACE(std::format("{}x{}", windows.screen.width, windows.screen.height));
        for (const std::string_view name : {"solo-en-curso-completa", "junto-en-curso-completa", "junto-lista-1",
                                            "solo-disponible-zen-5000", "boton-cerrado", "solo-lista-pestania-2"})
        {
            SCOPED_TRACE(name);
            EXPECT_EQ(Shown(windows, ViewOf(StateOf(name))), Kernel::QuestLayout{});
        }
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, Tests::BatchHandOff, std::less<>> m_handOffs;
};

constexpr std::size_t Batches = 4;

class Season1QuestStatesTest : public Season1QuestTest, public ::testing::WithParamInterface<std::size_t>
{
};

TEST_P(Season1QuestStatesTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn(Xga, GetParam(), Batches);
}

TEST_P(Season1QuestStatesTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn(FullHd, GetParam(), Batches);
}

INSTANTIATE_TEST_SUITE_P(Batch, Season1QuestStatesTest, ::testing::Range(std::size_t{0}, Batches));

TEST_F(Season1QuestTest, TheDocumentsLayoutIsTheOriginals)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::QuestWindowsRig windows(screen);
        ASSERT_NE(windows.quests, nullptr);
        ExpectTheOriginalsPlace(windows);
    }
}

TEST_F(Season1QuestTest, TheLayoutFollowsAResize)
{
    Tests::QuestWindowsRig windows(Xga);
    ASSERT_NE(windows.quests, nullptr);
    ExpectTheOriginalsPlace(windows);

    windows.documents.host->Resize(Hd900);
    windows.screen = Hd900;

    ExpectTheOriginalsPlace(windows);
}

TEST_F(Season1QuestTest, TheLayoutFollowsAnInterfaceSize)
{
    Tests::QuestWindowsRig windows(FullHd);
    ASSERT_NE(windows.quests, nullptr);
    ExpectTheOriginalsPlace(windows);

    const Tests::ScopedInterfaceScale larger(150);
    windows.documents.host->Resize(FullHd);

    ExpectTheOriginalsPlace(windows);
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the layout keeps the original's
// box. The window's corner is written only for the state shown, and the other keeps the one it was last shown at.
TEST_F(Season1QuestTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    Tests::GuiSkins hidden;
    hidden.Append("misiones.rcss", "#close-zone { display: none; } #finish-zone { top: 345dp; } "
                                   "#tab-zone-1 { left: 80dp; } body .corner { left: 440dp; } "
                                   "body.beside .corner { left: 250dp; }");
    Tests::QuestWindowsRig windows(FullHd, &hidden);
    ASSERT_NE(windows.quests, nullptr);

    const Kernel::QuestLayout alone = Shown(windows, ViewOf(StateOf("solo-en-curso-completa")));

    EXPECT_EQ(alone.close, Kernel::QuestLayout{}.close);
    EXPECT_EQ(alone.finish.top, 345);
    EXPECT_EQ(alone.tabs[1].left, 80);
    EXPECT_EQ(alone.alone.left, 440);
    EXPECT_EQ(alone.beside, Kernel::QuestLayout{}.beside);

    const Kernel::QuestLayout beside = Shown(windows, ViewOf(StateOf("junto-en-curso-completa")));

    EXPECT_EQ(beside.beside.left, 250);
    EXPECT_EQ(beside.alone.left, 440);
}

// Every zone of season1's document moved by a rule, three units down (the window, which the others count from, three
// taller): a zone the document lacks would keep the original's box. The window shown alone writes only its corner.
TEST_F(Season1QuestTest, EveryZoneASkinMovesIsRead)
{
    Tests::GuiSkins moved;
    moved.Append("misiones.rcss", "#window { height: 436dp; } #close-zone { top: 398dp; } #finish-zone { top: 358dp; } "
                                  ".tab-zone { top: 240dp; } .chosen-zone { top: 238dp; } #button-zone { top: 398dp; } "
                                  "#items-zone { top: 238dp; }");
    Tests::QuestWindowsRig windows(FullHd, &moved);
    ASSERT_NE(windows.quests, nullptr);
    Kernel::QuestLayout expected;
    expected.alone.height += 3;
    expected.close.top += 3;
    expected.finish.top += 3;
    expected.button.top += 3;
    expected.items.top += 3;
    for (std::size_t tab = 0; tab < expected.tabs.size(); ++tab)
    {
        expected.tabs[tab].top += 3;
        expected.chosenTabs[tab].top += 3;
    }

    EXPECT_EQ(Shown(windows, ViewOf(StateOf("solo-en-curso-completa"))), expected);
}

// The fonts the ported drawing used (0x41ba20, 0x41c600 and 0x41ca7e): views that show every text between them, each
// its own, so that each is told apart. The lines and the zen take the view's: both of the lines', and for the zen one
// that is not the document's default.
std::vector<Quests::QuestView> ViewsOfEveryText()
{
    Quests::QuestView asking;
    asking.window = Quests::QuestDialogWindow;
    asking.closeHelp = {.shown = true, .text = "close help"};
    asking.titleShown = true;
    asking.title = "npc";
    asking.questName = "quest";
    asking.lines = {"bold line"};
    asking.linesBold = true;
    asking.answers = {{.text = "answer", .top = 150}};
    asking.finishShown = true;
    asking.finishLabel = "finish";
    asking.askedItems = {{.text = "asked item"}};
    asking.buttonShown = true;
    asking.buttonHelp = {.shown = true, .text = "button help"};

    Quests::QuestView paying = asking;
    paying.lines = {"plain line"};
    paying.linesBold = false;
    paying.finishShown = false;
    paying.zenShown = true;
    paying.zenLabel = "zen";
    paying.zenAmount = "5,000";
    paying.zenFont = Render::Text::FontKind::BigBold;

    Quests::QuestView list;
    list.window = Quests::QuestListWindow;
    list.titleShown = true;
    list.title = "list";
    list.questName = "highest";
    list.tabNames = {"first tab", "second tab", "third tab"};
    list.state = "state";

    Quests::QuestView third = list;
    third.tab = 2;
    third.state.clear();
    third.thirdTabLines = {"header", "first line", "second line"};
    third.thirdTabCount = "count";
    return {asking, paying, list, third};
}

TEST_F(Season1QuestTest, EachTextHasThePortedWindowsFont)
{
    Tests::FontRecord fonts;
    Tests::SkinDocuments documents(Xga, fonts.Letters());
    const std::unique_ptr<QuestWindows> window = documents.OpenWindows<QuestWindows>();
    ASSERT_NE(window, nullptr);
    const Render::CanvasTransform right = Render::ScreenLayout::For(Xga).Transform(Render::Canvas::Right);

    for (const Quests::QuestView& view : ViewsOfEveryText())
    {
        ASSERT_TRUE(window->Show(view, right).has_value());
        window->Draw(right, documents.list);
    }

    EXPECT_EQ(fonts.Drawn(), (std::set<std::string>{"normal: close help", "normal: npc",        "normal: quest",
                                                    "bold: bold line",    "normal: plain line", "bold: answer",
                                                    "normal: finish",     "bold: asked item",   "normal: button help",
                                                    "bigbold: zen",       "bigbold: 5,000",     "bold: list",
                                                    "bold: highest",      "normal: first tab",  "normal: second tab",
                                                    "normal: third tab",  "bigbold: state",     "bold: header",
                                                    "bold: first line",   "bold: second line",  "bigbold: count"}));
}

// Quest 11 asks for one item 14-23 and two 14-24; only the two are there: one missing, and the last one there. No
// recorded state has this look of the label: it takes the answers' colour, the other two the body's and the missing
// item's (the fill's test reads them in test_quest_view).
TEST_F(Season1QuestTest, TheFinishLabelTakesItsKindsColour)
{
    const Tests::SceneSetUp onlyTheSecond = [](CharacterScene& scene)
    {
        scene.world.Inventory() = {};
        Tests::PutInventoryItem(scene.world, 8, 14 * 512 + 24);
        Tests::PutInventoryItem(scene.world, 9, 14 * 512 + 24);
    };
    const FamilyState missing = StateOf("solo-en-curso-falta-uno");
    const auto labelColor = [this](const Quests::QuestView& view, const Tests::GuiSkins* skin = nullptr)
    {
        Tests::QuestWindowsRig windows(Xga, skin);
        EXPECT_NE(windows.quests, nullptr);
        static_cast<void>(windows.quests->Show(view, windows.Canvas()));
        windows.quests->Draw(windows.Canvas(), windows.documents.list);
        // The finish button's art, and after it its label.
        const std::vector<Tests::DrawnVertex> drawn =
            Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art);
        const auto button = std::ranges::find_if(drawn, [](const Tests::DrawnVertex& vertex)
                                                 { return vertex.texture.ends_with("Message_box.jpg"); });
        const auto label =
            std::find_if(button, drawn.end(), [](const Tests::DrawnVertex& vertex)
                         { return !vertex.texture.ends_with("Message_box.jpg") && !vertex.texture.empty(); });
        EXPECT_NE(label, drawn.end());
        // A text's colour is in its pixels, which name its texture.
        return label == drawn.end() ? std::string() : label->texture;
    };
    Quests::QuestView view = ViewOf(missing, onlyTheSecond);
    ASSERT_EQ(view.finishLabelKind, Quests::FinishLabelKind::LastPresent);
    const std::string present = labelColor(view);
    view.finishLabelKind = Quests::FinishLabelKind::LastMissing;
    const std::string absent = labelColor(view);
    view.finishLabelKind = Quests::FinishLabelKind::Complete;
    const std::string complete = labelColor(view);

    // The answers' colour (QuestColors::Answer, 0xAABBGGRR) given to the label as a skin would.
    const Render::PackedColor answers = Quests::QuestColors::Answer;
    const std::uint32_t bits = Render::BitsOf(answers);
    Tests::GuiSkins same;
    same.Append("misiones.rcss", std::format("[label=\"completa\"] {{ mu-text-color: #{:02x}{:02x}{:02x}ff; }}",
                                             bits & 0xffu, (bits >> 8u) & 0xffu, (bits >> 16u) & 0xffu));
    EXPECT_EQ(present, labelColor(view, &same));
    EXPECT_NE(present, absent);
    EXPECT_NE(present, complete);
    EXPECT_NE(absent, complete);
}
} // namespace
} // namespace Client::GameGui
