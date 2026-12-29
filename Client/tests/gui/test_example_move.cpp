#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/DialogWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Tables/MoveRequirements.h"
#include "Ui/DialogZones.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's /move window: a row for each map in the look of the inventory, on a ground that hides what is
// behind it. The game takes the clicks where the document has the rows and the button.
namespace Client::GameGui
{
namespace
{
using Tests::DialogDocuments;
using Tests::DialogPiece;
using Tests::DialogScene;
using Tests::DialogState;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
// The game lays the window out for four widths: 640, 800, 1024 and more.
constexpr std::array Screens{Core::PixelSize{640, 480}, Core::PixelSize{800, 600}, Core::PixelSize{1024, 768},
                             FullHdScreen};
constexpr std::array<std::string_view, 1> MoveFiles{"mover"};
// A hero who can go to some of the game's maps and not to others.
constexpr std::uint16_t HeroLevel = 80;
constexpr std::uint32_t HeroZen = 5000;
// Between the last map and the button.
constexpr float LeastAir = 8.0f;
constexpr Ui::Rect NoPlace{.x = 0, .y = 0, .width = -1, .height = -1};

Box BoxAt(const Ui::Rect& place)
{
    const auto left = static_cast<float>(place.x);
    const auto top = static_cast<float>(place.y);
    return {left, top, left + static_cast<float>(place.width), top + static_cast<float>(place.height)};
}

class ExampleMoveTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        ASSERT_FALSE(m_data.moves.empty());
    }

    // The window with the game's own maps and the mouse at `mouse`, drawn twice: the second time with the places that
    // the document gave.
    [[nodiscard]] DrawnWindow Draw(DialogDocuments& windows, Ui::Point mouse) const
    {
        const auto state = std::ranges::find(Tests::DialogStates(), "move", &DialogState::name);
        EXPECT_NE(state, Tests::DialogStates().end());
        for (int frame = 0; frame < 2; ++frame)
        {
            DialogScene scene(m_data);
            scene.sprites.Begin(windows.screen);
            scene.Open(*state);
            scene.world.States().tables.moves = m_data.moves;
            scene.world.OwnCharacter().level = HeroLevel;
            scene.world.OwnCharacter().zen = HeroZen;
            scene.mouse = mouse;
            windows.documents.list.ClearCommands();
            const auto drawn = windows.DrawThePiece(scene, DialogPiece::Move);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        }
        return ReadTheList(windows.documents, Render::ScreenLayout::For(windows.screen).Transform(Render::Canvas::Left),
                           {}, m_exampleArt);
    }

    // The rows' places, and the button's at the end.
    [[nodiscard]] std::vector<Box> Places(const DialogDocuments& windows) const
    {
        const Ui::DialogZones& zones = windows.windows->MoveZones();
        std::vector<Box> places;
        for (std::size_t row = 0; row < m_data.moves.size(); ++row)
            places.push_back(BoxAt(zones.ZoneOr("fila", static_cast<int>(row), NoPlace)));
        places.push_back(BoxAt(zones.ZoneOr("cerrar", -1, NoPlace)));
        return places;
    }

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
};

// The first art is the window's ground, 10 wider on each side for its shadow.
Box WindowOf(const DrawnWindow& drawn)
{
    constexpr float Shadow = 10.0f;
    const Box& ground = drawn.art.front().box;
    return {ground.left + Shadow, ground.top + Shadow, ground.right - Shadow, ground.bottom - Shadow};
}

TEST_F(ExampleMoveTest, EachMapAndTheButtonHaveTheirPlaceInTheWindow)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        DialogDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        const DrawnWindow drawn = Draw(windows, {});
        const std::vector<Box> places = Places(windows);
        ExpectApartInside(places, WindowOf(drawn));
        for (std::size_t row = 0; row + 1 < places.size(); ++row)
            EXPECT_EQ(TextsIn(drawn, places[row]).size(), 3u) << row;
        EXPECT_NE(ArtOn(drawn, places.back()), nullptr);
        EXPECT_EQ(TextsIn(drawn, places.back()).size(), 1u);
        ExpectTheExamplesOwnFiles(*windows.documents.host, MoveFiles);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

// A map that the hero can go to lights under the mouse, and one that they cannot does not and is in other colors.
TEST_F(ExampleMoveTest, OnlyAMapToGoToLightsUnderTheMouse)
{
    DialogDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const DrawnWindow quiet = Draw(windows, {});
    const std::vector<Box> places = Places(windows);
    const auto lightOn = [this, &windows, &places](std::size_t row)
    {
        const glm::vec2 middle = MiddleOf(places[row]);
        const DrawnWindow drawn =
            Draw(windows, {static_cast<std::int32_t>(middle.x), static_cast<std::int32_t>(middle.y)});
        return std::ranges::any_of(drawn.flats, [&places, row](const DrawnPiece& piece)
                                   { return AreNear(piece.box, places[row], 1.0f); });
    };
    const auto isOpen = [](const Tables::MoveRequirement& move)
    { return move.level <= HeroLevel && move.zen <= HeroZen; };
    const auto open = std::ranges::count_if(m_data.moves, isOpen);
    ASSERT_GT(open, 0);
    ASSERT_LT(open, static_cast<std::ptrdiff_t>(m_data.moves.size()));
    for (std::size_t row = 0; row < m_data.moves.size(); ++row)
    {
        SCOPED_TRACE(m_data.moves[row].name);
        EXPECT_EQ(lightOn(row), isOpen(m_data.moves[row]));
    }
    for (const Box& place : places)
        EXPECT_TRUE(std::ranges::none_of(quiet.flats, [&place](const DrawnPiece& piece)
                                         { return AreNear(piece.box, place, 1.0f); }));
}

// The last map is not stuck to the button: there is air, with a thin line in its middle; and the maps' places, one
// under another, leave no gap where a click is nobody's.
TEST_F(ExampleMoveTest, TheButtonIsApartFromTheMapsUnderALine)
{
    const auto expectApart = [this](Core::PixelSize screen)
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        DialogDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        const DrawnWindow drawn = Draw(windows, {});
        const std::vector<Box> places = Places(windows);
        const Box& button = places.back();
        for (std::size_t row = 0; row + 2 < places.size(); ++row)
            EXPECT_EQ(places[row].bottom, places[row + 1].top) << row;
        const Box& last = places[places.size() - 2];
        const std::vector<DrawnPiece> letters = TextsIn(drawn, last);
        ASSERT_FALSE(letters.empty());
        EXPECT_GE(button.top - last.bottom, LeastAir);
        const auto line =
            std::ranges::find_if(drawn.flats, [&button](const DrawnPiece& piece)
                                 { return piece.box.Height() < 1.5f && piece.box.Width() > button.Width(); });
        ASSERT_NE(line, drawn.flats.end());
        for (const DrawnPiece& text : letters)
            EXPECT_GT(line->box.top - text.box.bottom, LeastAir / 2.0f - 0.5f);
        EXPECT_GT(button.top - line->box.bottom, LeastAir / 2.0f - 0.5f);
        EXPECT_TRUE(IsInside(line->box, WindowOf(drawn), 0.0f));
    };
    for (const Core::PixelSize screen : Screens)
        expectApart(screen);
    expectApart({1280, 720});
}

TEST_F(ExampleMoveTest, NoTextLeavesItsBoxNorIsOverAnother)
{
    Tests::GuiSkins longer;
    longer.Append("mover.rcss", std::string(LongerTexts));
    const auto expectWhole = [this, &longer](Core::PixelSize screen)
    {
        for (const Gui::ISkinFiles* const files :
             {static_cast<const Gui::ISkinFiles*>(nullptr), static_cast<const Gui::ISkinFiles*>(&longer)})
        {
            SCOPED_TRACE(std::format("{} x {}, {}", screen.width, screen.height, files == nullptr ? "its" : "longer"));
            DialogDocuments windows(screen, files, std::string(Example));
            ASSERT_TRUE(windows.Opened());
            const DrawnWindow drawn = Draw(windows, {});
            ExpectTextsInTheirBoxes(drawn);
            ExpectTextsApart(drawn);
        }
    };
    for (const Core::PixelSize screen : Screens)
        expectWhole(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}
} // namespace
} // namespace Client::GameGui
