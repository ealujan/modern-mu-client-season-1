#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/BarArt.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's front end, the login's documents and the selection's: every state of the ported game drawn by the
// skin, whose zones are season1's and lie on the buttons that the player sees.
namespace Client::GameGui
{
namespace
{
using Tests::DocumentsDrawn;
using Tests::DrawnZone;
using Tests::FrontEndState;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array Screens{Core::PixelSize{1024, 768}, Core::PixelSize{1280, 720}, FullHdScreen,
                             Core::PixelSize{2560, 1440}};
constexpr std::array<std::string_view, 13> Documents{
    "servidores",  "entrada", "barra-entrada",    "creditos",       "menu",     "aviso",         "seleccion",
    "crear-fondo", "crear",   "globos-seleccion", "entrada-textos", "cargando", "cargando-mundo"};
// What the game clicks: an art of the skin is under each.
constexpr std::array<std::string_view, 14> Pressed{"group",    "server", "ok",     "cancel", "account",
                                                   "password", "menu",   "credit", "create", "connect",
                                                   "delete",   "button", "class",  "close"};

bool IsPressed(const DrawnZone& zone)
{
    return std::ranges::find(Pressed, zone.name) != Pressed.end();
}

// `zone`'s place in the units of the drawn boxes.
Box BoxOf(const DrawnZone& zone, const Render::CanvasTransform& canvas)
{
    const auto onScreen = [&canvas](int x, int y)
    {
        return canvas.ToReference(glm::vec2(static_cast<float>(canvas.offsetX), static_cast<float>(canvas.offsetY)) +
                                  glm::vec2(static_cast<float>(x), static_cast<float>(y)) * canvas.magnification);
    };
    const glm::vec2 first = onScreen(zone.place.x, zone.place.y);
    const glm::vec2 last = onScreen(zone.place.x + zone.place.width, zone.place.y + zone.place.height);
    return {first.x, first.y, last.x, last.y};
}

class ExampleFrontEndTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        // The credits' illustrations and their logo are the game's.
        for (const Tests::FrontEndScreen group : {Tests::FrontEndScreen::Login, Tests::FrontEndScreen::Selection})
        {
            const Tests::BarArt art(Tests::RepoDataDir(), Tests::ArtEntriesOf(group));
            std::ranges::transform(art.Loaded(), std::back_inserter(m_art), &Data::Textures::LoadedTexture::texture);
        }
    }

    [[nodiscard]] DocumentsDrawn Draw(const FrontEndState& state, Core::PixelSize screen,
                                      const Gui::ISkinFiles* files = nullptr) const
    {
        DocumentsDrawn drawn =
            Tests::DrawnOnTheDocuments(state, screen, m_data, {.name = std::string(Example), .files = files});
        Tests::ExpectNoWarning(drawn.log);
        return drawn;
    }

    [[nodiscard]] DrawnWindow Read(const DocumentsDrawn& drawn, Core::PixelSize screen) const
    {
        const auto textureOf = [&drawn](Render::TextureSlot slot) -> std::optional<Data::Textures::LoadedTexture>
        {
            const auto found = std::ranges::find(drawn.textures, slot.value, &Data::Textures::LoadedTexture::slot);
            return found == drawn.textures.end() ? std::nullopt : std::optional(*found);
        };
        return ReadThePieces(drawn.pieces, textureOf, drawn.canvas, screen, {}, m_art);
    }

    // The same with what is under the texts and is not in the list as an art: the create window's panel, which is
    // another document's, the balloons' plates and, for a text over the 3D, the screen.
    [[nodiscard]] DrawnWindow ReadWithGrounds(const FrontEndState& state, const DocumentsDrawn& drawn,
                                              Core::PixelSize screen) const
    {
        DrawnWindow window = Read(drawn, screen);
        DrawnWindow under;
        if (state.name.starts_with("create-"))
        {
            const auto base = std::ranges::find(Tests::FrontEndStates(), "create-base", &FrontEndState::name);
            under = Read(Draw(*base, screen), screen);
        }
        if (state.name.starts_with("balloons-"))
            under.art = window.flats;
        under.art.push_back(DrawnPiece{.box = ScreenOf(drawn, screen)});
        window.art.insert(window.art.end(), under.art.begin(), under.art.end());
        return window;
    }

    [[nodiscard]] static Box ScreenOf(const DocumentsDrawn& drawn, Core::PixelSize screen)
    {
        const glm::vec2 start = drawn.canvas.ToReference({});
        const glm::vec2 end =
            drawn.canvas.ToReference(glm::vec2(static_cast<float>(screen.width), static_cast<float>(screen.height)));
        return {start.x, start.y, end.x, end.y};
    }

    void ExpectWholeTexts(Core::PixelSize screen, const Gui::ISkinFiles* files) const
    {
        for (const FrontEndState& state : Tests::FrontEndStates())
        {
            // A notice over the create window, which is behind it: other states have each alone.
            if (state.name == "create-with-notice")
                continue;
            SCOPED_TRACE(std::format("{} at {} x {}, {}", state.name, screen.width, screen.height,
                                     files == nullptr ? "its" : "longer"));
            const DrawnWindow window = ReadWithGrounds(state, Draw(state, screen, files), screen);
            ExpectTextsInTheirBoxes(window);
            ExpectTextsApart(window);
        }
    }

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

TEST_F(ExampleFrontEndTest, TheSkinBringsEveryDocument)
{
    for (const std::string_view document : Documents)
        EXPECT_TRUE(std::filesystem::exists(ExampleRoot() / std::format("{}.rml", document))) << document;
}

TEST_F(ExampleFrontEndTest, EachZoneOfSeason1IsTheSkinsUnderTheButtonThatThePlayerSees)
{
    for (const FrontEndState& state : Tests::FrontEndStates())
    {
        for (const Core::PixelSize screen : Screens)
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const DocumentsDrawn drawn = Draw(state, screen);
            const DocumentsDrawn season1 = Tests::DrawnOnTheDocuments(state, screen, m_data);
            const auto nameOf = [](const DrawnZone& zone) { return std::pair(zone.name, zone.index); };
            ASSERT_TRUE(std::ranges::equal(drawn.zones, season1.zones, {}, nameOf, nameOf));
            const DrawnWindow window = Read(drawn, screen);
            std::vector<Box> places;
            for (const DrawnZone& zone : drawn.zones)
            {
                if (!IsPressed(zone))
                    continue;
                places.push_back(BoxOf(zone, drawn.canvas));
                EXPECT_NE(ArtOn(window, places.back()), nullptr) << zone.name << " " << zone.index;
            }
            ExpectApartInside(places, ScreenOf(drawn, screen));
        }
    }
}

TEST_F(ExampleFrontEndTest, NoTextLeavesItsBoxNorIsOverAnother)
{
    Tests::GuiSkins longer;
    longer.Append("portada.rcss", std::string(LongerTexts));
    for (const Core::PixelSize screen : Screens)
    {
        ExpectWholeTexts(screen, nullptr);
        ExpectWholeTexts(screen, &longer);
    }
    for (const int percent : {75, 150, 200})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        ExpectWholeTexts(FullHdScreen, &longer);
    }
}

// The game's data has no text for the numbers of a class, and season1 shows them alone: the skin names each.
TEST_F(ExampleFrontEndTest, EachNumberOfAClassHasItsName)
{
    constexpr std::size_t DarkLord = 4;
    for (std::size_t number = 0; number <= DarkLord; ++number)
    {
        const std::string name = std::format("create-class-{}", number);
        SCOPED_TRACE(name);
        const auto state = std::ranges::find(Tests::FrontEndStates(), name, &FrontEndState::name);
        ASSERT_NE(state, Tests::FrontEndStates().end());
        const DocumentsDrawn drawn = Draw(*state, FullHdScreen);
        const auto last = std::ranges::find_if(drawn.zones, [](const DrawnZone& zone)
                                               { return zone.name == "class" && zone.index == int{DarkLord}; });
        const auto ok = std::ranges::find(drawn.zones, "ok", &DrawnZone::name);
        ASSERT_NE(last, drawn.zones.end());
        ASSERT_NE(ok, drawn.zones.end());
        // The numbers are under the last class and over the buttons.
        Box numbers = BoxOf(*last, drawn.canvas);
        numbers.top = numbers.bottom;
        numbers.bottom = BoxOf(*ok, drawn.canvas).top;
        const std::size_t rows = number == DarkLord ? 5 : 4;
        const std::vector<DrawnPiece> texts = TextsIn(Read(drawn, FullHdScreen), numbers);
        EXPECT_EQ(texts.size(), rows * 2);
        EXPECT_EQ(std::ranges::count_if(texts, [&numbers](const DrawnPiece& text)
                                        { return text.box.left < MiddleOf(numbers).x && text.glyphs > 2; }),
                  static_cast<std::ptrdiff_t>(rows));
    }
}
} // namespace
} // namespace Client::GameGui
