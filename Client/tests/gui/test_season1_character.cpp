#include "Core/PixelSize.h"
#include "Gui/CharacterWindows.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/CharacterDocuments.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/CharacterScenes.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <functional>

// season1's character window against the ported drawing (character Task 7): each recorded state, drawn by the HUD's
// function with the document's port, gives the quads the ported drawing gave, with the colors, the art and the
// blends, and leaves the batch as it did, as recorded before the drawing was deleted (data/character/quads.txt and
// handoff.txt); the window lies where the game stood it with the layout the step had.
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

std::filesystem::path CharacterData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "character" / name;
}

class Season1CharacterTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::CharacterArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(CharacterData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        for (RecordedCase& recorded : Tests::ReadRecordedCases(CharacterData("handoff.txt")))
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

    void ExpectTheStatesOn(Core::PixelSize screen)
    {
        Tests::CharacterDocuments windows(screen);
        ASSERT_NE(windows.character, nullptr);
        const Hud::CharacterPorts ports = windows.Ports();
        for (const FamilyState& state : Tests::CharacterStates())
        {
            const std::string key = Key(screen, std::format("{} character", state.name));
            SCOPED_TRACE(key);
            CharacterScene scene(m_data);
            windows.documents.list.ClearCommands();
            const auto drawn = Tests::DrawTheCharacterState(scene, state, screen, ports);
            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
            const auto quads = m_quads.find(key);
            const auto handOff = m_handOffs.find(key);
            ASSERT_NE(quads, m_quads.end());
            ASSERT_NE(handOff, m_handOffs.end());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(
                Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art), quads->second.vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), handOff->second);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
        }
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    // The view the HUD fills for `state`.
    Hud::CharacterView ViewOf(const FamilyState& state, Core::PixelSize screen) const
    {
        Hud::CharacterView seen;
        const Hud::CharacterPorts ports{.show = [&seen](const Hud::CharacterView& view)
                                        {
                                            seen = view;
                                            return std::optional<Kernel::CharacterLayout>();
                                        }};
        CharacterScene scene(m_data);
        const auto drawn = Tests::DrawTheCharacterState(scene, state, screen, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    // In every state, the corner (450, 0) and the layout the step had.
    void ExpectTheOriginalsPlace(Tests::CharacterDocuments& windows)
    {
        SCOPED_TRACE(std::format("{}x{}", windows.screen.width, windows.screen.height));
        for (const FamilyState& state : Tests::CharacterStates())
        {
            SCOPED_TRACE(state.name);
            const std::optional<Kernel::CharacterLayout> layout =
                windows.character->Show(ViewOf(state, windows.screen), windows.Right());
            ASSERT_TRUE(layout.has_value());
            EXPECT_EQ(*layout, Kernel::CharacterLayout{});
        }
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, Tests::BatchHandOff, std::less<>> m_handOffs;
};

TEST_F(Season1CharacterTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn(Xga);
}

TEST_F(Season1CharacterTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn(FullHd);
}

TEST_F(Season1CharacterTest, TheDocumentsLayoutIsTheOriginals)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::CharacterDocuments windows(screen);
        ASSERT_NE(windows.character, nullptr);
        ExpectTheOriginalsPlace(windows);
    }
}

// The fonts the ported drawing used (0x5ee2e0): a view with every text shown, each its own, so that each is told apart.
Hud::CharacterView ViewOfEveryText()
{
    Hud::CharacterView view;
    view.name = "name";
    view.className = "class";
    view.server = "server";
    view.darkLord = true;
    view.level = "level";
    view.experience = "experience";
    view.pointsLine = "points line";
    view.letters = "letters";
    view.stats = {
        {{.text = "strength"}, {.text = "agility"}, {.text = "vitality"}, {.text = "energy"}, {.text = "command"}}};
    view.damage = "damage";
    view.defense = "defense";
    view.speed = "speed";
    view.life = "life";
    view.mana = "mana";
    view.magic = "magic";
    view.skillDamage = "skill damage";
    view.pointsShown = true;
    view.points = "points";
    view.closeHelp = {.shown = true, .text = "close help"};
    return view;
}

TEST_F(Season1CharacterTest, EachTextHasThePortedWindowsFont)
{
    Tests::FontRecord fonts;
    Tests::SkinDocuments documents(Xga, fonts.Letters());
    const std::unique_ptr<CharacterWindows> window = documents.OpenWindows<CharacterWindows>();
    ASSERT_NE(window, nullptr);
    const Render::CanvasTransform right = Render::ScreenLayout::For(Xga).Transform(Render::Canvas::Right);

    ASSERT_TRUE(window->Show(ViewOfEveryText(), right).has_value());
    window->Draw(right, documents.list);

    EXPECT_EQ(fonts.Drawn(),
              (std::set<std::string>{"bold: name",           "bold: class",       "bold: server",    "bold: level",
                                     "normal: experience",   "bold: points line", "bold: strength",  "normal: damage",
                                     "bold: agility",        "normal: defense",   "normal: speed",   "bold: vitality",
                                     "normal: life",         "bold: energy",      "normal: mana",    "normal: magic",
                                     "normal: skill damage", "bold: points",      "normal: letters", "bold: command",
                                     "normal: close help"}));
}

TEST_F(Season1CharacterTest, TheLayoutFollowsAResize)
{
    Tests::CharacterDocuments windows(Xga);
    ASSERT_NE(windows.character, nullptr);
    ExpectTheOriginalsPlace(windows);

    windows.documents.host->Resize(Hd900);
    windows.screen = Hd900;

    ExpectTheOriginalsPlace(windows);
}

TEST_F(Season1CharacterTest, TheLayoutFollowsAnInterfaceSize)
{
    Tests::CharacterDocuments windows(FullHd);
    ASSERT_NE(windows.character, nullptr);
    ExpectTheOriginalsPlace(windows);

    const Tests::ScopedInterfaceScale larger(150);
    windows.documents.host->Resize(FullHd);

    ExpectTheOriginalsPlace(windows);
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the layout keeps the original's
// box.
TEST_F(Season1CharacterTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const std::vector<FamilyState> states = Tests::CharacterStates();
    const Hud::CharacterView view = ViewOf(states.front(), FullHd);
    Tests::GuiSkins hidden;
    hidden.Append("personaje.rcss", "#point-zone-0 { display: none; } #point-zone-1 { top: 180dp; } "
                                    "#close-zone { left: 30dp; }");
    Tests::CharacterDocuments windows(FullHd, &hidden);
    ASSERT_NE(windows.character, nullptr);

    const std::optional<Kernel::CharacterLayout> layout = windows.character->Show(view, windows.Right());

    ASSERT_TRUE(layout.has_value());
    EXPECT_EQ(layout->points[0], Kernel::CharacterLayout{}.points[0]);
    EXPECT_EQ(layout->points[1].top, 180);
    EXPECT_EQ(layout->close.left, 30);
    EXPECT_EQ(layout->window, Kernel::CharacterLayout{}.window);
}

// Every zone of season1's document moved by a rule, three units down (the window, which the others count from, three
// taller): a zone the document lacks would keep the original's box.
TEST_F(Season1CharacterTest, EveryZoneASkinMovesIsRead)
{
    const Hud::CharacterView view = ViewOf(Tests::CharacterStates().front(), FullHd);
    Tests::GuiSkins moved;
    moved.Append("personaje.rcss", "#window { height: 436dp; } #close-zone { top: 398dp; } "
                                   "#point-zone-0 { top: 118dp; } #point-zone-1 { top: 178dp; } "
                                   "#point-zone-2 { top: 238dp; } #point-zone-3 { top: 298dp; } "
                                   "#point-zone-4 { top: 358dp; }");
    Tests::CharacterDocuments windows(FullHd, &moved);
    ASSERT_NE(windows.character, nullptr);
    Kernel::CharacterLayout expected;
    expected.window.height += 3;
    expected.close.top += 3;
    for (Kernel::LayoutBox& point : expected.points)
        point.top += 3;

    const std::optional<Kernel::CharacterLayout> layout = windows.character->Show(view, windows.Right());

    EXPECT_EQ(layout, expected);
}
} // namespace
} // namespace Client::GameGui
