#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/PartyWindows.h"
#include "Gui/SkinFiles.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/PartySlot.h"
#include "Kernel/WindowLayouts.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PartyDocuments.h"
#include "support/PartyPieces.h"
#include "support/PartyScenes.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's party: its window, the list beside the world with the window closed and the bars over the heads.
// The window has a place for each of the five members, whose cross the game clicks where the document has it.
namespace Client::GameGui
{
namespace
{
using Kernel::LayoutBox;
using Party::PartyLayer;
using Tests::PartyPiece;
using Tests::PartyScene;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<std::string_view, 3> PartyFiles{"grupo", "grupo-lista", "grupo-vida"};
constexpr float WindowLeft = 450.0f;
constexpr Box TheWindow{0.0f, 0.0f, 190.0f, 433.0f};
// The member's place `slot` and its life's bar, whose fill starts 1 inside.
constexpr float PlaceStep = 78.0f;
constexpr float LifeWidth = 150.0f;
constexpr float ViewLife = 90.0f;

bool IsTheParties(PartyPiece piece)
{
    return piece == PartyPiece::Window || piece == PartyPiece::List || piece == PartyPiece::Life;
}

// A party of five, with the widest names and the longest numbers there are, led by the hero.
Party::PartyView TheFullParty()
{
    Party::PartyView view;
    view.open = true;
    view.title = "Party";
    for (std::size_t slot = 0; slot < Kernel::PartySlots; ++slot)
        view.members.push_back(Party::PartyMember{.name = "WWWWWWWWWW",
                                                  .map = "Land of Trials (No PvP)",
                                                  .cell = "255,255",
                                                  .numbers = "( 65535 / 65535 )",
                                                  .leader = slot == 0,
                                                  .life = ViewLife,
                                                  .kickShown = true,
                                                  .kickPressed = false,
                                                  .kickHelp = {}});
    return view;
}

class ExamplePartyTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // `state` drawn by the HUD into the documents, and the view it ended with. The mouse is where the state has it, or
    // at `mouse`.
    [[nodiscard]] Party::PartyView Draw(Tests::PartyDocuments& windows, const Tests::PartyState& state,
                                        const Ui::Point* mouse = nullptr) const
    {
        PartyScene scene(m_data);
        scene.sprites.Begin(windows.screen);
        state.setUp(scene);
        if (mouse != nullptr)
            scene.mouse = *mouse;
        Party::PartyView seen;
        Tests::PartyPortsSet ports = windows.Ports({});
        const auto show = ports.party.show;
        ports.party.show = [&seen, show](PartyLayer layer, const Party::PartyView& view)
        {
            seen = view;
            show(layer, view);
        };
        windows.documents.list.ClearCommands();
        Tests::DrawThePiece(scene, state, &ports);
        m_layout = scene.world.Hud().partyLayout;
        return seen;
    }

    [[nodiscard]] static Tests::PartyState StateOf(std::string_view name)
    {
        const auto state = std::ranges::find(Tests::PartyStates, name, &Tests::PartyState::name);
        EXPECT_NE(state, Tests::PartyStates.end()) << name;
        return state == Tests::PartyStates.end() ? Tests::PartyState{} : *state;
    }

    // `view` drawn by the window's document, with its places.
    [[nodiscard]] DrawnWindow Draw(Tests::PartyDocuments& windows, const Party::PartyView& view) const
    {
        const Render::CanvasTransform right = Tests::CanvasFor(windows.screen, Render::Canvas::Right);
        const auto place = windows.party->Place(view, right);
        EXPECT_TRUE(place.has_value());
        m_layout = place.value_or(Party::PartyPlace{}).layout;
        windows.party->Show(PartyLayer::Window, view, right);
        windows.documents.list.ClearCommands();
        windows.party->Draw(PartyLayer::Window, right, windows.documents.list);
        return Read(windows, {WindowLeft, 0.0f});
    }

    [[nodiscard]] DrawnWindow Read(Tests::PartyDocuments& windows, glm::vec2 corner) const
    {
        return ReadTheList(windows.documents, Tests::CanvasFor(windows.screen, Render::Canvas::Right), corner,
                           m_exampleArt);
    }

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
    // The layout of the last Draw.
    mutable Kernel::PartyLayout m_layout;
};

// How many texts the window has for `view`: its title, what its members or the empty party say, the helps and its own
// words (how many they are, the leader and each free place). A life's numbers are over its bar, drawn twice: their
// outline and themselves; what an empty party says is two paragraphs.
std::size_t TextCount(const Party::PartyView& view)
{
    const std::size_t helps = view.closeHelp.shown ? 1 : 0;
    if (view.emptyParty)
        return 1 + 2 + helps;
    constexpr std::size_t PerMember = 5;
    const auto kicks = static_cast<std::size_t>(std::ranges::count_if(
        view.members, [](const Party::PartyMember& member) { return member.kickShown && member.kickHelp.shown; }));
    const std::size_t free = Kernel::PartySlots - view.members.size();
    return 1 + 1 + PerMember * view.members.size() + 1 + free + kicks + helps;
}

TEST_F(ExamplePartyTest, EveryStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Tests::PartyScreens)
    {
        Tests::PartyDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (const Tests::PartyState& state : Tests::PartyStates)
        {
            if (!IsTheParties(state.piece))
                continue;
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));

            const Party::PartyView view = Draw(windows, state);
            const DrawnWindow drawn = Read(windows, {WindowLeft, 0.0f});

            if (state.piece == PartyPiece::Window)
            {
                EXPECT_EQ(drawn.texts.size(), TextCount(view));
                EXPECT_NE(ArtOn(drawn, BoxOf(m_layout.close)), nullptr);
            }
            if (state.piece == PartyPiece::List)
            {
                EXPECT_EQ(drawn.texts.size(), view.list.size());
            }
        }
        ExpectTheExamplesOwnFiles(*windows.documents.host, PartyFiles);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

// The cross and each member's, apart and in the window, and a member's only for who may use it.
TEST_F(ExamplePartyTest, EachPressHasItsOwnPlaceInTheWindow)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    Party::PartyView view = TheFullParty();
    view.members[1].kickShown = false;
    const DrawnWindow window = Draw(windows, view);

    std::vector<Box> places{BoxOf(m_layout.close)};
    EXPECT_NE(ArtOn(window, places.front()), nullptr);
    for (std::size_t slot = 0; slot < m_layout.kick.size(); ++slot)
    {
        places.push_back(BoxOf(m_layout.kick[slot]));
        EXPECT_EQ(ArtOn(window, places.back()) != nullptr, view.members[slot].kickShown) << slot;
    }
    ExpectApartInside(places, TheWindow);
}

// The whole way of a hover: the game looks for the mouse in the places that the document has.
TEST_F(ExamplePartyTest, TheMouseOnACrossSaysWhatItDoes)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Tests::PartyState leading = StateOf("leading");
    const std::size_t quiet = [&]
    {
        static_cast<void>(Draw(windows, leading));
        return Read(windows, {}).texts.size();
    }();
    const Kernel::PartyLayout layout = m_layout;
    for (std::size_t slot = 0; slot < 3; ++slot)
    {
        SCOPED_TRACE(slot);
        const glm::vec2 middle = MiddleOf(BoxOf(layout.kick[slot]));
        const Ui::Point mouse{static_cast<std::int32_t>(WindowLeft + middle.x), static_cast<std::int32_t>(middle.y)};

        const Party::PartyView view = Draw(windows, leading, &mouse);

        for (std::size_t member = 0; member < view.members.size(); ++member)
            EXPECT_EQ(view.members[member].kickHelp.shown, member == slot);
        EXPECT_EQ(Read(windows, {}).texts.size(), quiet + 1);
    }
}

TEST_F(ExamplePartyTest, NoTextLeavesTheWindowNorIsCut)
{
    Tests::GuiSkins unlimited;
    unlimited.Append("grupo.rcss", ".letra { overflow: visible; text-overflow: clip; }");
    const auto expectWhole = [&](Core::PixelSize screen)
    {
        std::vector<Party::PartyView> views{TheFullParty()};
        for (Party::PartyMember& member : views.front().members)
            member.kickHelp = {.shown = true, .text = "Retirar"};
        std::vector<DrawnWindow> limited;
        std::vector<DrawnWindow> whole;
        // One host at a time: the process has one RmlUi.
        {
            Tests::PartyDocuments windows(screen, nullptr, std::string(Example));
            ASSERT_TRUE(windows.Opened());
            // The empty party with the game's own words, and its help.
            views.push_back(Draw(windows, StateOf("empty")));
            views.back().closeHelp = {.shown = true, .text = "Cerrar Ventana de Party (P) "};
            for (const Party::PartyView& view : views)
                limited.push_back(Draw(windows, view));
        }
        Tests::PartyDocuments windows(screen, &unlimited, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (std::size_t view = 0; view < views.size(); ++view)
        {
            SCOPED_TRACE(view);
            ExpectWholeTexts(limited[view], Draw(windows, views[view]), TheWindow);
        }
    };
    for (const Core::PixelSize screen : Tests::PartyScreens)
        expectWhole(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}

// The widths of the lives' fills, from the top one: the art of the pet's life.
std::vector<float> LifeFills(const DrawnWindow& window)
{
    constexpr float FillHeight = 13.0f;
    constexpr float FillLeft = 20.0f;
    std::vector<float> fills;
    for (const DrawnPiece& piece : window.art)
    {
        if (std::abs(piece.box.Height() - FillHeight) < 1.0f && std::abs(piece.box.left - FillLeft) < 1.0f &&
            piece.box.Width() < LifeWidth + 1.0f)
            fills.push_back(piece.box.Width());
    }
    return fills;
}

TEST_F(ExamplePartyTest, TheLifesBarFollowsTheLife)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    Party::PartyView view = TheFullParty();
    view.members[1].life = ViewLife / 2.0f;
    view.members[2].life = ViewLife / 10.0f;

    const std::vector<float> fills = LifeFills(Draw(windows, view));

    ASSERT_EQ(fills.size(), Kernel::PartySlots);
    EXPECT_NEAR(fills[0], LifeWidth, HalfAPixel);
    EXPECT_NEAR(fills[1], LifeWidth / 2.0f, HalfAPixel);
    EXPECT_NEAR(fills[2], LifeWidth / 10.0f, HalfAPixel);
}

// A member that the server sent no maximum for: 0 over 0 is what the original divides.
TEST_F(ExamplePartyTest, ALifeWithoutAMaximumIsAnEmptyBar)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    Party::PartyView view = TheFullParty();
    view.members[1].life = std::numeric_limits<float>::quiet_NaN();
    view.members[2].life = 0.0f;

    const DrawnWindow window = Draw(windows, view);

    const std::vector<float> fills = LifeFills(window);
    EXPECT_EQ(std::ranges::count_if(fills, [](float width) { return width > HalfAPixel; }), 3);
    Tests::ExpectNoWarning(windows.documents.sink);
}

// The first place has the leader's border and color, whoever is in it.
TEST_F(ExamplePartyTest, TheLeaderStandsOut)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Party::PartyView view = TheFullParty();
    const DrawnWindow window = Draw(windows, view);
    const auto nameOf = [&window](std::size_t slot)
    {
        const float top = 31.0f + PlaceStep * static_cast<float>(slot);
        const std::vector<DrawnPiece> texts = TextsIn(window, {11.0f, top, 160.0f, top + 22.0f});
        EXPECT_EQ(texts.size(), slot == 0 ? 2u : 1u) << slot;
        return texts.empty() ? DrawnPiece{} : texts.front();
    };

    const DrawnPiece leader = nameOf(0);
    for (std::size_t slot = 1; slot < view.members.size(); ++slot)
    {
        EXPECT_NE(nameOf(slot).color, leader.color) << slot;
        EXPECT_EQ(nameOf(slot).color, nameOf(1).color) << slot;
    }
}

// The closed window's rows are where the game puts them, down to the world's right edge.
TEST_F(ExamplePartyTest, TheListIsInItsPlace)
{
    constexpr float RowWidth = 50.0f;
    constexpr float RowStep = 19.0f;
    for (const Core::PixelSize screen : Tests::PartyScreens)
    {
        Tests::PartyDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (const std::string_view name : {"closed-list", "list-with-inventory"})
        {
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, name));
            const Party::PartyView view = Draw(windows, StateOf(name));
            const DrawnWindow list = Read(windows, {});

            ASSERT_FALSE(view.list.empty());
            const Box place{view.listLeft, view.list.front().top, view.listLeft + RowWidth, view.listEnd};
            for (const DrawnPiece& piece : list.texts)
                EXPECT_TRUE(IsInside(piece.seen, place, HalfAPixel)) << ::testing::PrintToString(piece.seen);
            for (std::size_t row = 0; row < view.list.size(); ++row)
            {
                const float top = view.list[row].top;
                EXPECT_EQ(TextsIn(list, {place.left, top, place.right, top + RowStep}).size(), 1u) << row;
            }
        }
    }
}

// A name of ten ordinary letters is whole in the closed window's row: only very wide ones are cut.
TEST_F(ExamplePartyTest, AnOrdinaryTenLetterNameIsWholeInTheList)
{
    constexpr std::string_view Name = "Mburucuyam";
    Tests::GuiSkins unlimited;
    unlimited.Append("grupo.rcss", ".letra { overflow: visible; text-overflow: clip; }");
    for (const Core::PixelSize screen : Tests::PartyScreens)
    {
        SCOPED_TRACE(std::format("{}x{}", screen.width, screen.height));
        const auto nameWidth = [this, screen, Name](const Gui::ISkinFiles* files)
        {
            Tests::PartyDocuments windows(screen, files, std::string(Example));
            EXPECT_TRUE(windows.Opened());
            Party::PartyView view = Draw(windows, StateOf("closed-list"));
            view.list.front().name = Name;
            const Render::CanvasTransform right = Tests::CanvasFor(windows.screen, Render::Canvas::Right);
            windows.party->Show(PartyLayer::List, view, right);
            windows.documents.list.ClearCommands();
            windows.party->Draw(PartyLayer::List, right, windows.documents.list);
            const DrawnWindow list = Read(windows, {});
            const Box row{view.listLeft, view.list.front().top, view.listLeft + 50.0f, view.list.front().top + 19.0f};
            const std::vector<DrawnPiece> texts = TextsIn(list, row);
            return texts.size() == 1 ? texts.front().seen.right - texts.front().seen.left : 0.0f;
        };

        const float whole = nameWidth(&unlimited);

        EXPECT_GT(whole, 0.0f);
        EXPECT_NEAR(nameWidth(nullptr), whole, HalfAPixel);
    }
}

TEST_F(ExamplePartyTest, TheBarsOverTheHeadsFollowTheTenths)
{
    Tests::PartyDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const auto widthsOf = [&](std::string_view state)
    {
        const Party::PartyView view = Draw(windows, StateOf(state));
        std::vector<std::pair<int, float>> widths;
        const DrawnWindow drawn = Read(windows, {});
        for (const Party::PartyLifeBar& bar : view.life)
        {
            const auto fill = std::ranges::find_if(
                drawn.art, [&bar](const DrawnPiece& piece)
                { return std::abs(piece.box.left - bar.left) < 2.0f && std::abs(piece.box.top - bar.top) < 3.0f; });
            widths.emplace_back(bar.tenths, fill == drawn.art.end() ? 0.0f : fill->box.Width());
        }
        return widths;
    };
    const auto half = widthsOf("life-bars");
    const auto full = widthsOf("life-bars-full");
    ASSERT_EQ(half.size(), 2u);
    ASSERT_EQ(full.size(), 2u);
    EXPECT_EQ(half.front().first, 5);
    EXPECT_EQ(full.front().first, 10);
    EXPECT_NEAR(half.front().second * 2.0f, full.front().second, 2.0f * HalfAPixel);
    EXPECT_NEAR(half.back().second, 0.0f, HalfAPixel);
}
} // namespace
} // namespace Client::GameGui
