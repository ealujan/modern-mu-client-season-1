#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionViews.h"
#include "Gui/SelectionWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/Button.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/BarArt.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SceneDataFiles.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"
#include "support/UiInput.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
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

// The inventory's buttons, 20 reference units high, in the pixels of the front end's area.
constexpr int ButtonHeight = 32;
// The ones of the servers' list, for a server's has its load under its name.
constexpr int ListButtonHeight = 40;

bool IsPressed(const DrawnZone& zone)
{
    return std::ranges::find(Pressed, zone.name) != Pressed.end();
}

bool IsAButton(const DrawnZone& zone)
{
    return IsPressed(zone) && zone.name != "account" && zone.name != "password";
}

const FrontEndState& StateOf(std::string_view name)
{
    const auto state = std::ranges::find(Tests::FrontEndStates(), name, &FrontEndState::name);
    EXPECT_NE(state, Tests::FrontEndStates().end()) << name;
    return *state;
}

// The place of the first zone `name`.
Box PlaceOf(std::string_view name, const DocumentsDrawn& drawn)
{
    const auto zone = std::ranges::find(drawn.zones, name, &DrawnZone::name);
    EXPECT_NE(zone, drawn.zones.end()) << name;
    return zone == drawn.zones.end() ? Box{} : BoxOf(zone->place, drawn.canvas);
}

// The selection's documents of the skin, for what no state of the ported game has.
struct SelectionScreen
{
    explicit SelectionScreen(Core::PixelSize screen, const Gui::ISkinFiles* files = nullptr)
        : skin(screen, Tests::SkinDocuments::FakeLetters, files, std::string(Example)),
          windows(skin.OpenWindows<SelectionWindows>()),
          canvas(Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene))
    {
    }

    template <typename Window, typename View> [[nodiscard]] DrawnWindow Draw(Window& window, const View& view)
    {
        window.Show(view, canvas);
        skin.list.ClearCommands();
        window.Draw(canvas, skin.list);
        return ReadTheList(skin, canvas, {}, art);
    }

    // Before the windows, which close in them.
    Tests::SkinDocuments skin;
    std::unique_ptr<SelectionWindows> windows;
    Render::CanvasTransform canvas;
    std::vector<Data::Textures::Texture> art = ExampleArt();
};

// How many letters each text of `notice` has over its button, with the game's `texts`.
std::vector<std::size_t> LettersOf(Ui::NoticeId notice, const std::map<std::size_t, std::string>& texts)
{
    SelectionScreen documents(FullHdScreen);
    const Tables::TextTable table = Tests::MakeTextTable(texts);
    Ui::NoticeWindow window(Tests::FakeTextureSizes({}), &table);
    window.Open(notice);
    const DrawnWindow drawn = documents.Draw(*documents.windows->notice, window.View(documents.canvas.area));
    const Ui::WindowZones zones = documents.windows->notice->Zones();
    const std::optional<Ui::Rect> box = zones("box", -1);
    const std::optional<Ui::Rect> ok = zones("ok", -1);
    EXPECT_TRUE(box.has_value() && ok.has_value());
    if (!box.has_value() || !ok.has_value())
        return {};
    Box plate = BoxOf(*box, documents.canvas);
    plate.bottom = BoxOf(*ok, documents.canvas).top;
    std::vector<std::size_t> letters;
    std::ranges::transform(TextsIn(drawn, plate), std::back_inserter(letters), &DrawnPiece::glyphs);
    return letters;
}

// The create window in the middle of `screen`, with the five classes and the second one's numbers.
FrontEnd::CreateView CreateViewOf(Core::PixelSize screen)
{
    const Core::PixelSize area = Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene).area;
    const FrontEnd::CreateWindowLayout layout = FrontEnd::LayoutCreateWindow(area, 1);
    FrontEnd::CreateView view;
    view.left = layout.box.x;
    view.top = layout.box.y;
    constexpr std::array<std::string_view, FrontEnd::CreatableClassCount> Names{"Dark Wizard", "Dark Knight", "Elf",
                                                                                "Magic Gladiator", "Dark Lord"};
    for (std::size_t index = 0; index < Names.size(); ++index)
        view.classes[index].label = Names[index];
    for (const std::string_view value : {"28", "20", "25", "10"})
        view.attributes.push_back({.value = std::string(value), .label = {}});
    return view;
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
            under = Read(Draw(StateOf("create-base"), screen), screen);
        }
        if (state.name.starts_with("balloons-"))
            under.art = window.flats;
        under.art.push_back(DrawnPiece{.box = ScreenOf(drawn, screen)});
        window.art.insert(window.art.end(), under.art.begin(), under.art.end());
        return window;
    }

    // Whether the art over `place`, the last drawn, is `picture`, a file of the skin's.
    [[nodiscard]] bool Shows(const DocumentsDrawn& drawn, Core::PixelSize screen, const Box& place,
                             std::string_view picture) const
    {
        const DrawnWindow window = Read(drawn, screen);
        const DrawnPiece* const art = ArtOn(window, place);
        const auto file = ExampleArtOf(ExampleRoot() / picture);
        if (art == nullptr || !art->texture.has_value() || !file.has_value())
            return false;
        const auto texture =
            std::ranges::find(drawn.textures, art->texture->value, &Data::Textures::LoadedTexture::slot);
        return texture != drawn.textures.end() && IsThePicture(texture->texture, *file);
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
                places.push_back(BoxOf(zone.place, drawn.canvas));
                EXPECT_NE(ArtOn(window, places.back()), nullptr) << zone.name << " " << zone.index;
            }
            ExpectApartInside(places, ScreenOf(drawn, screen));
        }
    }
}

TEST_F(ExampleFrontEndTest, EveryButtonIsAsHighAsItsKind)
{
    for (const FrontEndState& state : Tests::FrontEndStates())
    {
        SCOPED_TRACE(state.name);
        const DocumentsDrawn drawn = Draw(state, FullHdScreen);
        for (const DrawnZone& zone : drawn.zones | std::views::filter(IsAButton))
        {
            const bool isOfTheList = zone.name == "group" || zone.name == "server";
            EXPECT_EQ(zone.place.height, isOfTheList ? ListButtonHeight : ButtonHeight)
                << zone.name << " " << zone.index;
        }
    }
}

// The servers' list and the window that takes its place have the same middle, where the original has the window's.
TEST_F(ExampleFrontEndTest, TheServersAreWhereTheAccountIsAsked)
{
    for (const Core::PixelSize screen : Screens)
    {
        const glm::vec2 account = MiddleOf(PlaceOf("window", Draw(StateOf("login-empty"), screen)));
        for (const std::string_view name : {"list-no-group", "list-group-20", "list-group-3"})
        {
            SCOPED_TRACE(std::format("{} at {}", name, screen.width));
            const glm::vec2 servers = MiddleOf(PlaceOf("window", Draw(StateOf(name), screen)));
            EXPECT_NEAR(servers.x, account.x, 1.0f);
            EXPECT_NEAR(servers.y, account.y, 1.0f);
        }
    }
}

TEST_F(ExampleFrontEndTest, NoGroupMovesWhenAnotherIsChosen)
{
    const auto groupsOf = [this](std::string_view name)
    {
        const DocumentsDrawn drawn = Draw(StateOf(name), FullHdScreen);
        std::vector<Ui::Rect> places;
        for (const DrawnZone& zone : drawn.zones)
        {
            if (zone.name == "group")
                places.push_back(zone.place);
        }
        return places;
    };
    const std::vector<Ui::Rect> places = groupsOf("list-no-group");
    ASSERT_FALSE(places.empty());
    for (const std::string_view name :
         {"list-group-20", "list-group-1-server", "list-group-12", "list-group-3", "list-group-0"})
        EXPECT_EQ(groupsOf(name), places) << name;
}

// Solid gold while it can be pressed, and off, as any other, while it cannot.
TEST_F(ExampleFrontEndTest, TheMainActionIsGoldAndTheOthersAreNot)
{
    struct Action
    {
        std::string_view state;
        std::string_view zone;
        std::string_view picture;
    };
    constexpr std::string_view Gold = "mision-cumplir.png";
    for (const Action& action :
         {Action{"selection-bar-chosen", "connect", Gold}, Action{"selection-bar-connect-hover", "connect", Gold},
          Action{"selection-bar-none", "connect", "boton-apagado.png"},
          Action{"selection-bar-chosen", "create", "boton.png"}, Action{"selection-bar-chosen", "menu", "boton.png"},
          Action{"login-empty", "ok", Gold}, Action{"login-empty", "cancel", "boton.png"},
          Action{"login-ok-pressed", "ok", "mision-cumplir-apretado.png"}, Action{"create-class-1", "ok", Gold},
          Action{"create-class-1", "cancel", "boton.png"}})
    {
        SCOPED_TRACE(std::format("{} {}", action.state, action.zone));
        const DocumentsDrawn drawn = Draw(StateOf(action.state), FullHdScreen);
        EXPECT_TRUE(Shows(drawn, FullHdScreen, PlaceOf(action.zone, drawn), action.picture));
    }
}

TEST_F(ExampleFrontEndTest, TheChosenClassHasTheChosenOnesEdge)
{
    constexpr int Classes = 5;
    for (int chosen = 0; chosen < Classes; ++chosen)
    {
        const DocumentsDrawn drawn = Draw(StateOf(std::format("create-class-{}", chosen)), FullHdScreen);
        for (const DrawnZone& zone : drawn.zones)
        {
            if (zone.name != "class")
                continue;
            SCOPED_TRACE(std::format("{} of {}", zone.index, chosen));
            EXPECT_EQ(Shows(drawn, FullHdScreen, BoxOf(zone.place, drawn.canvas), "boton-encima.png"),
                      zone.index == chosen);
        }
    }
}

// The one on show that the account may not create is the chosen one too, and the others stay off.
TEST_F(ExampleFrontEndTest, AChosenClassThatMayNotBeCreatedHasTheEdgeToo)
{
    SelectionScreen documents(FullHdScreen);
    ASSERT_NE(documents.windows, nullptr);
    FrontEnd::CreateView view = CreateViewOf(FullHdScreen);
    view.classes[1].state = Ui::ButtonState::CheckedDisabled;
    view.classes[2].state = Ui::ButtonState::Disabled;
    const DrawnWindow drawn = documents.Draw(*documents.windows->create, view);
    const auto pictureOn = [&documents, &drawn](int index) -> std::optional<Data::Textures::Texture>
    {
        const auto place = documents.windows->create->Zones()("class", index);
        EXPECT_TRUE(place.has_value());
        const DrawnPiece* const art = place ? ArtOn(drawn, BoxOf(*place, documents.canvas)) : nullptr;
        const auto texture = art == nullptr || !art->texture ? std::nullopt : documents.skin.store.Find(*art->texture);
        return texture ? std::optional(texture->texture) : std::nullopt;
    };
    const auto chosen = pictureOn(1);
    const auto off = pictureOn(2);
    ASSERT_TRUE(chosen.has_value() && off.has_value());
    EXPECT_TRUE(IsThePicture(*chosen, *ExampleArtOf(ExampleRoot() / "boton-encima.png")));
    EXPECT_TRUE(IsThePicture(*off, *ExampleArtOf(ExampleRoot() / "boton-apagado.png")));
}

// What the game says of a class, which its data may not have: over the foot of the class's picture, whole, and with
// nothing left empty under the picture.
TEST_F(ExampleFrontEndTest, AClasssDescriptionIsOverItsPicture)
{
    constexpr float Gap = 14.0f;
    Tests::GuiSkins longer;
    longer.Append("portada.rcss", std::string(LongerTexts));
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SelectionScreen documents(screen, &longer);
        ASSERT_NE(documents.windows, nullptr);
        FrontEnd::CreateView view = CreateViewOf(screen);
        const std::size_t without = documents.Draw(*documents.windows->create, view).texts.size();
        // As long as the game cuts them.
        view.description = {"Un guerrero que pelea de cerca con espadas, hachas y mazas de dos manos y ",
                            "aguanta los golpes mejor que las otras clases con su defensa y con su vida"};
        const DrawnWindow drawn = documents.Draw(*documents.windows->create, view);
        const auto picture = documents.windows->create->Zones()("vista", -1);
        const auto ok = documents.windows->create->Zones()("ok", -1);
        ASSERT_TRUE(picture.has_value() && ok.has_value());
        const Box place = BoxOf(*picture, documents.canvas);
        EXPECT_LE(BoxOf(*ok, documents.canvas).top - place.bottom, Gap);
        const std::vector<DrawnPiece> said = TextsIn(drawn, place);
        EXPECT_GT(drawn.texts.size(), without);
        ASSERT_FALSE(said.empty());
        for (const DrawnPiece& row : said)
            EXPECT_TRUE(IsInside(row.box, place, 0.0f)) << ::testing::PrintToString(row.box);
        ExpectTextsApart(drawn);
    }
}

// What the server says at the selection is as long as the server wants: it is whole in the bar's left half, over the
// buttons, and does not run over the line at the right.
TEST_F(ExampleFrontEndTest, ALongServersNoticeStaysInItsHalf)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        SelectionScreen documents(screen);
        ASSERT_NE(documents.windows, nullptr);
        const FrontEnd::SelectionBarLayout layout = FrontEnd::LayoutSelectionBar(documents.canvas.area);
        FrontEnd::SelectionBarView view;
        view.left = layout.bar.x;
        view.top = layout.bar.y;
        view.width = layout.bar.width;
        const auto textsOver = [&documents](const FrontEnd::SelectionBarView& shown)
        {
            const DrawnWindow drawn = documents.Draw(*documents.windows->bar, shown);
            const Box bar = BoxOf(*documents.windows->bar->Zones()("bar", -1), documents.canvas);
            return std::pair(TextsIn(drawn, {bar.left, 0.0f, bar.right, bar.top}), bar);
        };
        view.serverNotice = "Aviso";
        const auto [alone, bar] = textsOver(view);
        ASSERT_EQ(alone.size(), 1u);
        view.rightText = "Un texto a la derecha";
        for (int more = 0; more < 24; ++more)
            view.serverNotice += " del servidor";
        const std::vector<DrawnPiece> both = textsOver(view).first;
        ASSERT_EQ(both.size(), 2u);
        const float middle = MiddleOf(bar).x;
        const std::array<Box, 2> halves{{{bar.left, 0.0f, middle, bar.top}, {middle, 0.0f, bar.right, bar.top}}};
        for (std::size_t half = 0; half < halves.size(); ++half)
        {
            EXPECT_TRUE(IsInside(both[half].box, halves[half], 0.0f)) << ::testing::PrintToString(both[half].box);
            EXPECT_TRUE(AreNear(both[half].box, both[half].seen, 0.0f)) << "cut";
        }
        EXPECT_GT(both[0].box.Height(), 2.0f * alone[0].box.Height()) << "in rows";
        // The last row is where a single one is, but for its letters' feet.
        EXPECT_NEAR(both[0].box.bottom, alone[0].box.bottom, 3.0f);
    }
}

// A plate is as wide as what it says, so that two characters that stand close do not hide each other's name, and stays
// over its character.
TEST_F(ExampleFrontEndTest, ACharactersPlateIsAsWideAsItsTexts)
{
    SelectionScreen documents(FullHdScreen);
    ASSERT_NE(documents.windows, nullptr);
    documents.canvas = Render::ScreenLayout::For(FullHdScreen).Grown(Render::Canvas::Projected);
    constexpr int Apart = 300;
    FrontEnd::BalloonsView view;
    const auto put = [&view](std::size_t slot, std::string_view name, std::string_view classAndLevel)
    {
        FrontEnd::BalloonView& balloon = view.balloons[slot];
        balloon.shown = true;
        balloon.left = Apart * (static_cast<int>(slot) + 1);
        balloon.top = Apart;
        balloon.name = name;
        balloon.classAndLevel = classAndLevel;
    };
    put(0, "Ana", "Elf 1");
    put(1, "Guerrera10", "Magic Gladiator 400");
    const DrawnWindow drawn = documents.Draw(*documents.windows->balloons, view);
    ASSERT_EQ(drawn.flats.size(), 2u);
    const Box& little = drawn.flats[0].box;
    const Box& wide = drawn.flats[1].box;
    EXPECT_LT(little.Width(), wide.Width() * 0.75f);
    EXPECT_NEAR(little.bottom, wide.bottom, HalfAPixel);
    const float unit = documents.canvas.ToReference({documents.canvas.magnification, 0.0f}).x;
    EXPECT_NEAR(MiddleOf(wide).x - MiddleOf(little).x, static_cast<float>(Apart) * unit, 1.0f);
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

// The game's data has no text for the question on deleting a character nor for its code, and season1 shows them blank:
// the skin asks with its own words.
TEST_F(ExampleFrontEndTest, TheDeletionsQuestionsSayWhatTheyAsk)
{
    for (const std::string_view name : {"notice-confirm-deletion", "notice-deletion-code"})
    {
        SCOPED_TRACE(name);
        const DocumentsDrawn drawn = Draw(StateOf(name), FullHdScreen);
        Box said = PlaceOf("box", drawn);
        said.bottom = PlaceOf("ok", drawn).top;
        EXPECT_FALSE(TextsIn(Read(drawn, FullHdScreen), said).empty());
    }
}

// The game's data has no text for four notices of the selection, which would be a plate with only its button: the skin
// says what happened, in other words for each, and the game's text wins where it is there.
TEST_F(ExampleFrontEndTest, EachNoticeWithoutATextSaysWhatHappened)
{
    struct Untold
    {
        Ui::NoticeId notice;
        std::size_t text;
    };
    constexpr std::array<Untold, 4> Notices{{{Ui::HighLevelNotice, 1711},
                                             {Ui::CharacterDeletedNotice, 1714},
                                             {Ui::ForbiddenNameNotice, 1715},
                                             {Ui::CreateRefusedNotice, 1716}}};
    std::set<std::vector<std::size_t>> said;
    for (const Untold& untold : Notices)
    {
        SCOPED_TRACE(untold.text);
        const std::vector<std::size_t> own = LettersOf(untold.notice, {});
        EXPECT_FALSE(own.empty());
        said.insert(own);
        EXPECT_EQ(LettersOf(untold.notice, {{untold.text, "Texto"}}),
                  (std::vector<std::size_t>{std::string_view("Texto").size()}));
    }
    EXPECT_EQ(said.size(), Notices.size());
}

// The game's data has no text for the numbers of a class, and season1 shows them alone: the skin names each.
TEST_F(ExampleFrontEndTest, EachNumberOfAClassHasItsName)
{
    constexpr std::size_t DarkLord = 4;
    for (std::size_t number = 0; number <= DarkLord; ++number)
    {
        const std::string name = std::format("create-class-{}", number);
        SCOPED_TRACE(name);
        const DocumentsDrawn drawn = Draw(StateOf(name), FullHdScreen);
        const auto last = std::ranges::find_if(drawn.zones, [](const DrawnZone& zone)
                                               { return zone.name == "class" && zone.index == int{DarkLord}; });
        const auto ok = std::ranges::find(drawn.zones, "ok", &DrawnZone::name);
        ASSERT_NE(last, drawn.zones.end());
        ASSERT_NE(ok, drawn.zones.end());
        // The numbers are under the last class and over the buttons.
        Box numbers = BoxOf(last->place, drawn.canvas);
        numbers.top = numbers.bottom;
        numbers.bottom = BoxOf(ok->place, drawn.canvas).top;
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
