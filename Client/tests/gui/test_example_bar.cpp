#include "Gui/BarWindows.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Ui/ChatLog.h"
#include "Ui/PanelRegistry.h"
#include "support/BarScenes.h"
#include "support/BarZoneWalk.h"
#include "support/ExampleBarZones.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/common.hpp>
#include <glm/vector_relational.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's bottom bar (skins Task 4): two documents, its own art and letters, and the bar's model and zones
// as season1's documents have them, the zones at the example's places.
namespace Client::GameGui
{
namespace
{
using Tests::OriginalBarZone;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize Hd{1600, 900};
// The art of season1's bar, which the example draws none of.
constexpr std::array<std::string_view, 7> Season1BarArt{
    "Menu01_new.jpg", "Menu02.jpg", "Menu03_new.jpg", "Menu_Red.jpg", "Menu_Green.jpg", "Menu_Blue.jpg", "Menu04.tga"};
// The game's atlases of skill icons, which the example draws none of either.
constexpr std::array<std::string_view, 3> GameSkillArt{"Skill.jpg", "skill2.jpg", "command.jpg"};
// Reference y from which the band of the bar starts.
constexpr float BandY = 432.0f;

Tests::SkinDocuments ExampleDocuments(Core::PixelSize screen)
{
    return Tests::SkinDocuments(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example));
}

// The files read by the window that read `document` of the example, none if no window did.
std::vector<std::string> FilesOf(const Gui::GuiHost& host, std::string_view document)
{
    const std::string path = std::format("skins/{}/{}.rml", Example, document);
    for (const Gui::GuiWindowFiles& window : host.OpenFiles())
    {
        if (std::ranges::find(window.skinFiles, path) != window.skinFiles.end())
            return window.skinFiles;
    }
    return {};
}

std::set<std::string> ArtOf(const Gui::GuiHost& host)
{
    std::set<std::string> art;
    for (const Gui::GuiWindowFiles& window : host.OpenFiles())
        art.insert(window.art.begin(), window.art.end());
    return art;
}

void ExpectNoProblem(const Tests::RecordingSink& sink)
{
    for (std::size_t line = 0; line < sink.lines.size(); ++line)
        EXPECT_FALSE(IsProblem(sink.levels[line])) << sink.lines[line];
}

class ExampleBarTest : public Tests::BarSceneTest
{
protected:
    // The busy state's bar: the list open with its 25 skills and the raven's orders.
    void SetUp() override
    {
        BarSceneTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto scene = NewScene(Xga);
        Tests::TheBusyState(*scene);
        const Hud::BarPorts ports = Tests::RecordingPorts(m_layers, scene->mouse);
        const auto drawn = Hud(*scene, &ports);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        ASSERT_EQ(m_layers.size(), 4u);
        m_view = m_layers.back().view;
        ASSERT_EQ(m_view.skillList.size(), 25u);
        ASSERT_EQ(m_view.ravenOrders.size(), 4u);
        m_zones = Tests::ExampleBarZones(m_view);
    }

    void ShowTheBar(BarWindows& windows, Core::PixelSize screen) const
    {
        for (const Tests::ShownLayer& shown : m_layers)
            windows.Show(shown.layer, shown.view, Tests::HudOf(screen));
    }

    // Each layer shown `view`, then drawn into documents.list, one layer's commands after the other.
    static void DrawTheBar(Tests::SkinDocuments& documents, BarWindows& windows, const Hud::BarView& view,
                           Core::PixelSize screen)
    {
        const Render::CanvasTransform hud = Tests::HudOf(screen);
        documents.list.ClearCommands();
        for (const Hud::BarLayer layer :
             {Hud::BarLayer::Fondo, Hud::BarLayer::Medidores, Hud::BarLayer::Barra, Hud::BarLayer::Frente})
        {
            windows.Show(layer, view, hud);
            windows.Draw(layer, hud, documents.list);
        }
    }

    // How many commands the layer draws.
    static std::size_t CommandsOf(Tests::SkinDocuments& documents, BarWindows& windows, Hud::BarLayer layer,
                                  const Hud::BarView& view)
    {
        const Render::CanvasTransform hud = Tests::HudOf(Xga);
        windows.Show(layer, view, hud);
        documents.list.ClearCommands();
        windows.Draw(layer, hud, documents.list);
        return documents.list.Commands().size();
    }

    std::vector<Tests::ShownLayer> m_layers;
    Hud::BarView m_view;
    std::vector<OriginalBarZone> m_zones;
};

// The gauges and the bar's own layer have nothing of theirs: the example draws them in its other two.
TEST_F(ExampleBarTest, TheBarIsInTwoDocuments)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    EXPECT_GT(CommandsOf(documents, *windows, Hud::BarLayer::Fondo, m_view), 0u);
    EXPECT_EQ(CommandsOf(documents, *windows, Hud::BarLayer::Medidores, m_view), 0u);
    EXPECT_EQ(CommandsOf(documents, *windows, Hud::BarLayer::Barra, m_view), 0u);
    EXPECT_GT(CommandsOf(documents, *windows, Hud::BarLayer::Frente, m_view), 0u);
    EXPECT_FALSE(FilesOf(*documents.host, "barra-fondo").empty());
    EXPECT_FALSE(FilesOf(*documents.host, "barra-frente").empty());
    ExpectNoProblem(documents.sink);
}

// Each window is of one skin whole: the example's where it has its document, season1's where not.
TEST_F(ExampleBarTest, AWindowIsTheExamplesOrSeason1s)
{
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Tests::FakeClock clock;
    Tests::FakeTextureStore store;
    const Gui::FolderSkinFiles skins{InterfaceRoot()};
    CountingTarget target;
    std::vector<std::string> texts;
    std::map<std::string, int> ems;
    const std::unique_ptr<WindowModel> options = ModelFor(OptionsWindow, target, log);
    const std::unique_ptr<WindowModel> keep = ModelFor(KeepWindow, target, log);
    auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = store,
                                                      .clock = clock,
                                                      .log = log,
                                                      .dataRoot = Tests::RepoDataDir(),
                                                      .skins = skins,
                                                      .skin = std::string(Example),
                                                      .fonts = RecordingFonts(texts),
                                                      .letters = RecordingSizedFonts(texts, ems)},
                                     FullHd);
    ASSERT_TRUE(host.HasValue()) << host.Error();

    ASSERT_TRUE(host.Value()->Open(OptionsWindow, options->Bound()).HasValue());
    ASSERT_TRUE(host.Value()->Open(KeepWindow, keep->Bound()).HasValue());

    for (const Gui::GuiWindowFiles& window : host.Value()->OpenFiles())
    {
        EXPECT_FALSE(window.fellBack);
        ASSERT_FALSE(window.skinFiles.empty());
        const std::filesystem::path document = window.skinFiles.front();
        const bool isTheExamples = std::filesystem::exists(ExampleRoot() / document.filename());
        const std::string folder = std::format("skins/{}/", isTheExamples ? Example : Gui::Season1Skin);
        EXPECT_TRUE(document.generic_string().starts_with(folder)) << document;
        EXPECT_TRUE(std::ranges::all_of(window.skinFiles,
                                        [&folder](const std::string& file) { return file.starts_with(folder); }))
            << document;
    }
    ExpectNoProblem(sink);
}

// At 1.6 pixels a unit every pixel of the band; at 1920 x 1080 and 100 % the edges and a seventh of the rest.
TEST_F(ExampleBarTest, ExampleZonesAreTheTablesRectangles)
{
    {
        Tests::SkinDocuments documents = ExampleDocuments(Xga);
        const auto windows = documents.OpenWindows<BarWindows>();
        ASSERT_NE(windows, nullptr);
        ShowTheBar(*windows, Xga);
        Tests::ExpectTheZones(documents, *windows, m_zones, Xga, [](int /*x*/, int /*y*/) { return true; });
    }
    Tests::SkinDocuments documents = ExampleDocuments(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, FullHd);
    Tests::ExpectTheZones(documents, *windows, m_zones, FullHd, Tests::EdgesAndSomeOf(FullHd, m_zones));
}

TEST_F(ExampleBarTest, ExampleZonesFollowAResize)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, Xga);

    documents.host->Resize(Hd);
    Tests::ExpectTheZones(documents, *windows, m_zones, Hd, Tests::EdgesAndSomeOf(Hd, m_zones));

    const Tests::ScopedInterfaceScale larger(150);
    documents.host->Resize(FullHd);
    Tests::ExpectTheZones(documents, *windows, m_zones, FullHd, Tests::EdgesAndSomeOf(FullHd, m_zones));
}

TEST_F(ExampleBarTest, TheExampleKeepsThePortedPiecesPlaces)
{
    const std::vector<OriginalBarZone> original = Tests::OriginalBarZones(m_view);
    for (const std::string_view name : {"quickSlot", "skill", "friends", "guild"})
    {
        const auto places = [name](const std::vector<OriginalBarZone>& zones)
        {
            std::vector<std::array<int, 5>> found;
            for (const OriginalBarZone& zone : zones)
            {
                if (zone.name == name)
                    found.push_back({zone.index, zone.left, zone.top, zone.right, zone.bottom});
            }
            return found;
        };
        EXPECT_FALSE(places(m_zones).empty()) << name;
        EXPECT_EQ(places(m_zones), places(original)) << name;
    }
}

// A box of `canvas` in the screen's pixels.
Box OnTheScreen(const Render::CanvasTransform& canvas, const Box& box)
{
    return {canvas.X(box.left), canvas.Y(box.top), canvas.X(box.right), canvas.Y(box.bottom)};
}

// The six screens and the five sizes of the interface where the skills' list is measured.
constexpr std::array<Core::PixelSize, 6> ListScreens{
    {Xga, {1280, 720}, {1280, 1024}, {1680, 1050}, FullHd, {2560, 1440}}};
constexpr std::array<int, 5> ListPercents{75, 100, 125, 150, 200};
// Up to the last of the first row, the first of the second and the busy state's.
constexpr std::array<std::size_t, 4> ListSizes{1, 6, 7, 25};
// The world's width with none, one and two windows open, and how far down they reach.
constexpr std::array<int, 3> WorldWidths{Ui::FullWorldWidth, Ui::OnePanelWorldWidth, Ui::TwoPanelWorldWidth};
constexpr float WindowsBottom = 433.0f;

// What the list has around it: the screen, the open windows and the chat, in its window or out of it.
struct ListPlace
{
    Render::ScreenLayout layout;
    int windows = 0;
    bool chatInItsWindow = true;

    // The chat's window goes to the left edge with two windows open.
    [[nodiscard]] Ui::ChatLogFrame Chat() const
    {
        Ui::ChatLogFrame chat;
        if (chatInItsWindow && windows == 2)
            chat.x = 0;
        return chat;
    }
};

// The boxes, in the screen's pixels, that the list and the raven's orders of `view` ask the mouse for.
std::vector<Box> ListZones(const BarWindows& windows, const Hud::BarView& view, const Render::CanvasTransform& hud)
{
    std::vector<Box> cells;
    const auto take = [&](std::string_view zone, int index)
    {
        const std::optional<Gui::GuiBox> box = windows.ZoneBox(zone, index);
        ASSERT_TRUE(box.has_value()) << zone << index;
        cells.push_back(OnTheScreen(hud, {box->left, box->top, box->right, box->bottom}));
    };
    for (const Hud::BarSkill& skill : view.skillList)
        take(Hud::BarZone::SkillList, skill.slot);
    for (const Hud::BarSkill& order : view.ravenOrders)
        take(Hud::BarZone::RavenOrder, order.column);
    return cells;
}

// Over no window ever, with the chat at its tallest (30 lines, F4); over the chat's only where neither of its sides has
// the room; apart and whole on the screen.
void ExpectTheListIsClear(const ListPlace& place, const Hud::BarView& view, const std::vector<Box>& cells)
{
    constexpr int WideList = 6 * 32;
    constexpr int NarrowList = 5 * 32;
    const Render::CanvasTransform left = place.layout.Transform(Render::Canvas::Left);
    const Render::CanvasTransform right = place.layout.Transform(Render::Canvas::Right);
    const Ui::ChatLogFrame chat = place.Chat();
    const Box chatBox = OnTheScreen(
        left, {static_cast<float>(chat.x), 10.0f, static_cast<float>(chat.x + chat.width), static_cast<float>(chat.y)});
    const Box windowsBox = OnTheScreen(
        right, {static_cast<float>(WorldWidths[static_cast<std::size_t>(place.windows)]), 0.0f, 640.0f, WindowsBottom});
    const bool noRoomBesideTheChat =
        view.chatRight + WideList >= view.worldRight && view.chatLeft - NarrowList < view.worldLeft;
    for (const Box& cell : cells)
    {
        EXPECT_FALSE(place.windows > 0 && Overlap(cell, windowsBox)) << testing::PrintToString(cell);
        EXPECT_FALSE(place.chatInItsWindow && !noRoomBesideTheChat && Overlap(cell, chatBox))
            << testing::PrintToString(cell);
    }
    const Render::CanvasTransform hud = place.layout.Transform(Render::Canvas::Hud);
    ExpectApartInside(cells, {0.0f, 0.0f, right.X(640.0f), hud.Y(BandY)});
}

// Where the skins' skill icons of `documents` were drawn, in the screen's pixels.
std::vector<Box> DrawnSkillIcons(const Tests::SkinDocuments& documents, const Render::CanvasTransform& hud,
                                 Core::PixelSize screen, std::span<const Data::Textures::Texture> atlases)
{
    std::map<std::uint32_t, bool> isAnAtlas;
    std::vector<Box> icons;
    for (const Tests::GuiPiece& piece : Tests::PiecesOf(documents.list))
    {
        const auto texture = piece.command.texture ? documents.store.Find(*piece.command.texture) : std::nullopt;
        if (!texture || piece.vertices.empty())
            continue;
        const auto [known, first] = isAnAtlas.try_emplace(piece.command.texture->value, false);
        if (first)
            known->second = IsOneOf(atlases, texture->texture);
        if (known->second)
            icons.push_back(OnTheScreen(hud, PieceOn(piece, hud, screen).box));
    }
    return icons;
}

// The skins' three atlases of skill icons.
std::vector<Data::Textures::Texture> SkillIconArt()
{
    std::vector<Data::Textures::Texture> art;
    for (const std::string_view file : {"habilidades.png", "habilidades-2.png", "habilidades-ordenes.png"})
    {
        if (auto png = ExampleArtOf(ExampleRoot() / file))
            art.push_back(std::move(*png));
    }
    return art;
}

// A skill of the list is chosen where it is drawn, and never where a window takes the click: with none, one and two
// windows open, the chat in its window or out of it, on every screen and at every size of the interface.
TEST_F(ExampleBarTest, TheSkillListIsNeverOverAWindow)
{
    const std::vector<Data::Textures::Texture> atlases = SkillIconArt();
    ASSERT_EQ(atlases.size(), 3u);
    for (const Core::PixelSize screen : ListScreens)
    {
        for (const int percent : ListPercents)
        {
            const Tests::ScopedInterfaceScale scaled(percent);
            ListPlace place{.layout = Render::ScreenLayout::For(screen)};
            const Render::CanvasTransform hud = place.layout.Transform(Render::Canvas::Hud);
            Tests::SkinDocuments documents = ExampleDocuments(screen);
            const auto windows = documents.OpenWindows<BarWindows>();
            ASSERT_NE(windows, nullptr);
            for (int state = 0; state < 6; ++state)
            {
                place.windows = state % 3;
                place.chatInItsWindow = state < 3;
                for (const std::size_t skills : ListSizes)
                {
                    SCOPED_TRACE(std::format("{} x {} at {} %, {} windows, chat {}, {} skills", screen.width,
                                             screen.height, percent, place.windows, place.chatInItsWindow, skills));
                    Hud::BarView view = m_view;
                    view.skillList.resize(skills);
                    Hud::PlaceTheChatAndTheWorld(view, place.layout, place.Chat(),
                                                 WorldWidths[static_cast<std::size_t>(place.windows)]);
                    documents.list.ClearCommands();
                    windows->Show(Hud::BarLayer::Frente, view, hud);
                    windows->Draw(Hud::BarLayer::Frente, hud, documents.list);

                    const std::vector<Box> cells = ListZones(*windows, view, hud);
                    ExpectTheListIsClear(place, view, cells);
                    // The hero's skill, which is drawn first, and one icon inside each zone, in their order.
                    const std::vector<Box> icons = DrawnSkillIcons(documents, hud, screen, atlases);
                    ASSERT_EQ(icons.size(), cells.size() + 1);
                    for (std::size_t cell = 0; cell < cells.size(); ++cell)
                        EXPECT_TRUE(IsInside(icons[cell + 1], cells[cell], 0.0f)) << cell;
                    if (HasFailure())
                        return;
                }
            }
        }
    }
}

// The textures of the commands in `list`, told apart: the skin's PNGs, pages RmlUi generated (its letters) and the
// game's art, which samples Nearest.
struct DrawnTextures
{
    std::size_t skinArt = 0;
    std::size_t pages = 0;
    std::size_t gameArt = 0;
};

DrawnTextures TexturesOf(const Render::GuiDrawList& list, const Tests::FakeTextureStore& store,
                         std::span<const Data::Textures::Texture> art)
{
    DrawnTextures drawn;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto texture = command.texture ? store.Find(*command.texture) : std::nullopt;
        if (!texture)
            continue;
        if (texture->sampling.filter == Data::Textures::Filter::Nearest)
            ++drawn.gameArt;
        else if (IsOneOf(art, texture->texture))
            ++drawn.skinArt;
        else
            ++drawn.pages;
    }
    return drawn;
}

TEST_F(ExampleBarTest, TheExampleDrawsWithItsOwnArtAndLetters)
{
    const std::vector<Data::Textures::Texture> own = ExampleArt();
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    for (const Hud::BarLayer layer : {Hud::BarLayer::Fondo, Hud::BarLayer::Frente})
    {
        static_cast<void>(CommandsOf(documents, *windows, layer, m_view));
        const DrawnTextures drawn = TexturesOf(documents.list, documents.store, own);
        EXPECT_GT(drawn.skinArt, 0u);
        EXPECT_GT(drawn.pages, 0u);
        EXPECT_EQ(drawn.gameArt, 0u) << "the skill icons are the skin's own";
    }
    const std::set<std::string> art = ArtOf(*documents.host);
    EXPECT_TRUE(art.contains("skins/ejemplo/panel.png"));
    for (const std::string& source : art)
    {
        for (const std::string_view bar : Season1BarArt)
            EXPECT_EQ(source.find(bar), std::string::npos) << source;
        for (const std::string_view icons : GameSkillArt)
            EXPECT_EQ(source.find(icons), std::string::npos) << source;
    }
    std::vector<std::string> files = FilesOf(*documents.host, "barra-fondo");
    const std::vector<std::string> front = FilesOf(*documents.host, "barra-frente");
    files.insert(files.end(), front.begin(), front.end());
    EXPECT_NE(std::ranges::find(files, "skins/ejemplo/letra-negrita.ttf"), files.end());
}

// The busy view with its values at their edges: a maximum of 0 (the life's missing fraction is NaN), an AG of 0 of 0,
// quick slots of 255 and an experience bar almost full.
Hud::BarView AtTheEdges(Hud::BarView view)
{
    view.life = {.value = 0, .maximum = 0, .missing = std::numeric_limits<float>::quiet_NaN(), .help = {}};
    view.mana = view.life;
    view.ag = 0;
    view.agMaximum = 0;
    view.agHeight = 0;
    view.quickSlotCounts = {255, 255, 255};
    view.experienceShown = true;
    view.experienceFraction = 0.999f;
    view.lifeNumber = 0;
    view.manaNumber = 0;
    return view;
}

TEST_F(ExampleBarTest, TheExampleTakesEdgeValuesWithoutWarnings)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    DrawTheBar(documents, *windows, AtTheEdges(m_view), Xga);
    // Each type has a name: MSVC does not read them written in the for.
    using Help = Hud::BarHelp Hud::BarView::*;
    using Orb = Hud::BarOrb Hud::BarView::*;
    for (const Help help :
         {&Hud::BarView::experienceHelp, &Hud::BarView::agHelp, &Hud::BarView::partyHelp, &Hud::BarView::characterHelp,
          &Hud::BarView::inventoryHelp, &Hud::BarView::commandsHelp, &Hud::BarView::guildHelp})
    {
        Hud::BarView view = AtTheEdges(m_view);
        view.*help = {.shown = true, .text = "Exp : 4294967295/4294967295"};
        DrawTheBar(documents, *windows, view, Xga);
    }
    for (const Orb orb : {&Hud::BarView::life, &Hud::BarView::mana})
    {
        Hud::BarView view = AtTheEdges(m_view);
        (view.*orb).help = {.shown = true, .text = "Vida: 0/0"};
        DrawTheBar(documents, *windows, view, Xga);
    }
    ExpectNoProblem(documents.sink);
}

// With the list closed, no raven and no help, nothing is drawn above the band.
TEST_F(ExampleBarTest, TheClosedBarLiesInItsBand)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    Hud::BarView view = AtTheEdges(m_view);
    view.skillListOpen = false;
    view.skillList.clear();
    view.ravenOrders.clear();
    view.partyOpen = true;
    view.characterOpen = true;
    view.inventoryOpen = true;
    view.commandsOpen = true;
    view.guildOpen = true;

    DrawTheBar(documents, *windows, view, Xga);

    ASSERT_FALSE(documents.list.Commands().empty());
    const float top = Tests::HudOf(Xga).Y(BandY);
    for (const Render::GuiDrawCommand& command : documents.list.Commands())
    {
        for (const Render::GuiVertex& vertex : documents.list.Vertices(command.mesh))
            EXPECT_GE(vertex.position.y + command.translation.y, top - 0.5f);
    }
}
// The example's atlases of skill icons (atlas-habilidades.py): eight cells of 80 x 112 texels a row. One cell of each.
struct SkillAtlas
{
    std::string_view art;
    std::string_view file;
    int rows = 0;
    int cell = 0;
};

constexpr int AtlasColumns = 8;
constexpr int CellWidth = 80;
constexpr int CellHeight = 112;
constexpr std::array<SkillAtlas, 3> SkillAtlases{{
    {Hud::SkillArt, "habilidades.png", 7, 41},
    {Hud::Skill2Art, "habilidades-2.png", 3, 9},
    {Hud::CommandArt, "habilidades-ordenes.png", 1, 4},
}};
constexpr std::string_view KeyShade = "sombra-tecla.png";

// `view` with one skill of `art` in each of the three places: the hero's at 304, 444, the list's one cell at 354, 370
// and a raven's order in the row over it, at 418, 324.
Hud::BarView WithThreeSkills(Hud::BarView view, std::string_view art, int cell, bool numbered)
{
    Hud::BarSkill skill{.art = std::string(art), .cell = cell, .number = 7, .numbered = numbered};
    view.skillShown = true;
    view.skill = skill;
    view.skillListOpen = true;
    view.skillListWidth = 1;
    view.chatRight = 351;
    view.worldRight = 640;
    view.skillList = {skill};
    skill.column = 2;
    view.ravenOrders = {skill};
    return view;
}

// The icons' places (20 x 28 inside their cell) and, below, the shade's (16 x 14 at 6, 18 of the cell): the hero's,
// the list's and the raven's order's.
constexpr std::array<Box, 3> IconPlaces{
    {{310.0f, 448.0f, 330.0f, 476.0f}, {360.0f, 374.0f, 380.0f, 402.0f}, {424.0f, 328.0f, 444.0f, 356.0f}}};
constexpr std::array<Box, 3> ShadePlaces{
    {{310.0f, 462.0f, 326.0f, 476.0f}, {360.0f, 388.0f, 376.0f, 402.0f}, {424.0f, 342.0f, 440.0f, 356.0f}}};

// Where a piece of the bar was drawn, its place in the draw order and, of an art, the UVs it takes.
struct SkinPiece
{
    std::size_t order = 0;
    Box box;
    glm::vec2 from{0.0f};
    glm::vec2 to{0.0f};
    // The first vertex's tint.
    glm::vec4 color{0.0f};
};

// The pieces of `documents`' list drawn with a texture that `matches`, in draw order.
std::vector<SkinPiece> PiecesWith(const Tests::SkinDocuments& documents,
                                  const std::function<bool(const Data::Textures::LoadedTexture&)>& matches,
                                  Core::PixelSize screen = Xga)
{
    const Render::CanvasTransform hud = Tests::HudOf(screen);
    const std::vector<Tests::GuiPiece> drawn = Tests::PiecesOf(documents.list);
    std::vector<SkinPiece> found;
    for (std::size_t order = 0; order < drawn.size(); ++order)
    {
        const Tests::GuiPiece& piece = drawn[order];
        const auto texture = piece.command.texture ? documents.store.Find(*piece.command.texture) : std::nullopt;
        if (!texture || piece.vertices.empty() || !matches(*texture))
            continue;
        const DrawnPiece placed = PieceOn(piece, hud, screen);
        SkinPiece skin{.order = order,
                       .box = placed.box,
                       .from = glm::vec2(1.0e9f),
                       .to = glm::vec2(-1.0e9f),
                       .color = placed.color};
        for (const Render::GuiVertex& vertex : piece.vertices)
        {
            skin.from = glm::min(skin.from, vertex.uv);
            skin.to = glm::max(skin.to, vertex.uv);
        }
        found.push_back(skin);
    }
    return found;
}

std::vector<SkinPiece> PiecesOfTheSkins(const Tests::SkinDocuments& documents, std::string_view file,
                                        Core::PixelSize screen = Xga)
{
    const auto png = ExampleArtOf(ExampleRoot() / file);
    if (!png)
        return {};
    return PiecesWith(
        documents, [&png](const Data::Textures::LoadedTexture& texture) { return IsThePicture(texture.texture, *png); },
        screen);
}

// The game's art samples Nearest.
std::vector<SkinPiece> PiecesOfTheGames(const Tests::SkinDocuments& documents)
{
    return PiecesWith(documents, [](const Data::Textures::LoadedTexture& texture)
                      { return texture.sampling.filter == Data::Textures::Filter::Nearest; });
}

// The draw order of the plain colour quad that fills `box`, none without one.
std::optional<std::size_t> PlainQuadAt(const Tests::SkinDocuments& documents, const Box& box, float tolerance)
{
    const Render::CanvasTransform hud = Tests::HudOf(Xga);
    const std::vector<Tests::GuiPiece> drawn = Tests::PiecesOf(documents.list);
    for (std::size_t order = 0; order < drawn.size(); ++order)
    {
        const Tests::GuiPiece& piece = drawn[order];
        if (!piece.command.texture && !piece.vertices.empty() && AreNear(PieceOn(piece, hud, Xga).box, box, tolerance))
            return order;
    }
    return std::nullopt;
}

bool IsTheColor(const Render::GuiVertex& vertex, const glm::vec4& color)
{
    return glm::all(glm::lessThan(glm::abs(vertex.color - color), glm::vec4(1.0f / 255.0f)));
}

// Whether a triangle of an untextured piece covers `point`, in dp.
bool IsUnderAPlainColour(const Tests::SkinDocuments& documents, const glm::vec2& point)
{
    const Render::CanvasTransform hud = Tests::HudOf(Xga);
    const glm::vec2 at(hud.X(point.x), hud.Y(point.y));
    const auto side = [](const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
    { return ((b.x - a.x) * (p.y - a.y)) - ((b.y - a.y) * (p.x - a.x)); };
    for (const Tests::GuiPiece& piece : Tests::PiecesOf(documents.list))
    {
        if (piece.command.texture)
            continue;
        for (std::size_t index = 0; index + 2 < piece.indices.size(); index += 3)
        {
            const auto corner = [&piece, index](std::size_t of)
            { return piece.vertices[piece.indices[index + of]].position + piece.command.translation; };
            const float first = side(corner(0), corner(1), at);
            const float second = side(corner(1), corner(2), at);
            const float third = side(corner(2), corner(0), at);
            if ((first > 0.0f && second > 0.0f && third > 0.0f) || (first < 0.0f && second < 0.0f && third < 0.0f))
                return true;
        }
    }
    return false;
}

// The atlas's cell in the icons' three places.
void ExpectTheCells(const std::vector<SkinPiece>& icons, const SkillAtlas& atlas)
{
    ASSERT_EQ(icons.size(), IconPlaces.size());
    const glm::vec2 size(AtlasColumns * CellWidth, atlas.rows * CellHeight);
    const glm::vec2 corner((atlas.cell % AtlasColumns) * CellWidth, (atlas.cell / AtlasColumns) * CellHeight);
    const glm::vec2 from = corner / size;
    const glm::vec2 to = (corner + glm::vec2(CellWidth, CellHeight)) / size;
    for (std::size_t place = 0; place < icons.size(); ++place)
    {
        SCOPED_TRACE(place);
        EXPECT_TRUE(AreNear(icons[place].box, IconPlaces[place], 0.01f)) << testing::PrintToString(icons[place].box);
        EXPECT_NEAR(icons[place].from.x, from.x, 1.0e-5f);
        EXPECT_NEAR(icons[place].from.y, from.y, 1.0e-5f);
        EXPECT_NEAR(icons[place].to.x, to.x, 1.0e-5f);
        EXPECT_NEAR(icons[place].to.y, to.y, 1.0e-5f);
    }
}

TEST_F(ExampleBarTest, TheSkillsAreDrawnFromTheSkinsAtlases)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    for (const SkillAtlas& atlas : SkillAtlases)
    {
        SCOPED_TRACE(atlas.art);
        DrawTheBar(documents, *windows, WithThreeSkills(m_view, atlas.art, atlas.cell, true), Xga);
        ExpectTheCells(PiecesOfTheSkins(documents, atlas.file), atlas);
        EXPECT_TRUE(PiecesOfTheGames(documents).empty());
    }
    ExpectNoProblem(documents.sink);
}

TEST_F(ExampleBarTest, ASkillWithoutAKnownAtlasDrawsNoIconAndWarnsNothing)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    DrawTheBar(documents, *windows, WithThreeSkills(m_view, "otro", 0, true), Xga);

    for (const SkillAtlas& atlas : SkillAtlases)
        EXPECT_TRUE(PiecesOfTheSkins(documents, atlas.file).empty()) << atlas.file;
    EXPECT_TRUE(PiecesOfTheGames(documents).empty());
    ExpectNoProblem(documents.sink);
}

// The number's letters are drawn after the shade and over it: the pages of the skin's letters, which are neither the
// skin's PNGs nor the game's art.
TEST_F(ExampleBarTest, ANumberedSkillHasAShadeUnderItsNumber)
{
    const std::vector<Data::Textures::Texture> own = ExampleArt();
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    const float pixel = 2.0f * HalfAPixelOn(Tests::HudOf(Xga));

    DrawTheBar(documents, *windows, WithThreeSkills(m_view, Hud::SkillArt, 0, true), Xga);
    const std::vector<SkinPiece> shades = PiecesOfTheSkins(documents, KeyShade);
    const std::vector<SkinPiece> icons = PiecesOfTheSkins(documents, SkillAtlases.front().file);
    const std::vector<SkinPiece> letters = PiecesWith(
        documents, [&own](const Data::Textures::LoadedTexture& texture)
        { return texture.sampling.filter != Data::Textures::Filter::Nearest && !IsOneOf(own, texture.texture); });

    ASSERT_EQ(shades.size(), ShadePlaces.size());
    ASSERT_EQ(icons.size(), ShadePlaces.size());
    for (std::size_t place = 0; place < shades.size(); ++place)
    {
        SCOPED_TRACE(place);
        const SkinPiece& shade = shades[place];
        EXPECT_TRUE(AreNear(shade.box, ShadePlaces[place], pixel)) << testing::PrintToString(shade.box);
        EXPECT_LT(icons[place].order, shade.order);
        EXPECT_TRUE(std::ranges::any_of(letters, [&shade](const SkinPiece& text)
                                        { return text.order > shade.order && Overlap(text.box, shade.box); }));
    }
    ExpectNoProblem(documents.sink);
}

// A wide screen's list before the chat's window starts off the bar's canvas, where RmlUi leaves out the texts.
TEST_F(ExampleBarTest, ANumberOffTheBarsCanvasIsDrawn)
{
    const std::vector<Data::Textures::Texture> own = ExampleArt();
    Tests::SkinDocuments documents = ExampleDocuments(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    const ListPlace place{.layout = Render::ScreenLayout::For(FullHd), .windows = 2, .chatInItsWindow = false};
    Hud::BarView view = WithThreeSkills(m_view, Hud::SkillArt, 0, true);
    Hud::PlaceTheChatAndTheWorld(view, place.layout, place.Chat(), Ui::TwoPanelWorldWidth);

    DrawTheBar(documents, *windows, view, FullHd);
    const std::vector<SkinPiece> shades = PiecesOfTheSkins(documents, KeyShade, FullHd);
    const std::vector<SkinPiece> letters = PiecesWith(
        documents, [&own](const Data::Textures::LoadedTexture& texture)
        { return texture.sampling.filter != Data::Textures::Filter::Nearest && !IsOneOf(own, texture.texture); },
        FullHd);

    ASSERT_EQ(shades.size(), ShadePlaces.size());
    EXPECT_LT(shades[1].box.right, 0.0f);
    EXPECT_LT(shades[2].box.right, 0.0f);
    for (const SkinPiece& shade : shades)
        EXPECT_TRUE(
            std::ranges::any_of(letters, [&shade](const SkinPiece& text) { return Overlap(text.box, shade.box); }))
            << testing::PrintToString(shade.box);
    ExpectNoProblem(documents.sink);
}

// `view` with its three skills unusable and halfway through their delay.
Hud::BarView Waiting(Hud::BarView view)
{
    for (Hud::BarSkill* skill : {&view.skill, &view.skillList.front(), &view.ravenOrders.front()})
    {
        skill->unusable = true;
        skill->delay = 0.5f;
    }
    return view;
}

// The lower halves of the icons' places, which a delay of a half still covers.
constexpr std::array<Box, 3> DelayPlaces{
    {{310.0f, 462.0f, 330.0f, 476.0f}, {360.0f, 388.0f, 380.0f, 402.0f}, {424.0f, 342.0f, 444.0f, 356.0f}}};

// The shade lies on the painting and under what says whether the skill is ready: the red veil and the delay.
TEST_F(ExampleBarTest, TheShadeDoesNotHideTheVeilNorTheDelay)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    const float pixel = 2.0f * HalfAPixelOn(Tests::HudOf(Xga));

    DrawTheBar(documents, *windows, Waiting(WithThreeSkills(m_view, Hud::SkillArt, 0, true)), Xga);
    const std::vector<SkinPiece> shades = PiecesOfTheSkins(documents, KeyShade);
    const std::vector<SkinPiece> icons = PiecesOfTheSkins(documents, SkillAtlases.front().file);

    ASSERT_EQ(shades.size(), ShadePlaces.size());
    ASSERT_EQ(icons.size(), ShadePlaces.size());
    for (std::size_t place = 0; place < shades.size(); ++place)
    {
        SCOPED_TRACE(place);
        const auto veil = PlainQuadAt(documents, IconPlaces[place], pixel);
        const auto delay = PlainQuadAt(documents, DelayPlaces[place], pixel);
        ASSERT_TRUE(veil.has_value());
        ASSERT_TRUE(delay.has_value());
        EXPECT_LT(icons[place].order, shades[place].order);
        EXPECT_LT(shades[place].order, *veil);
        EXPECT_LT(shades[place].order, *delay);
    }
    ExpectNoProblem(documents.sink);
}

TEST_F(ExampleBarTest, ASkillWithoutANumberHasNoShade)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    DrawTheBar(documents, *windows, WithThreeSkills(m_view, Hud::SkillArt, 0, false), Xga);

    EXPECT_EQ(PiecesOfTheSkins(documents, SkillAtlases.front().file).size(), IconPlaces.size());
    EXPECT_TRUE(PiecesOfTheSkins(documents, KeyShade).empty());
    ExpectNoProblem(documents.sink);
}

// Whether the atlas's cell at `corner` is painted all over or transparent all over.
bool IsWholeOrEmpty(const Data::Textures::Texture& atlas, int left, int top)
{
    constexpr std::size_t Channels = 4;
    const auto alphaAt = [&atlas](int x, int y)
    { return atlas.pixels[(static_cast<std::size_t>(y * atlas.width + x) * Channels) + Channels - 1]; };
    const std::uint8_t first = alphaAt(left, top);
    for (int y = top; y < top + CellHeight; ++y)
    {
        for (int x = left; x < left + CellWidth; ++x)
        {
            if (alphaAt(x, y) != first)
                return false;
        }
    }
    return first == 0 || first == 255;
}

// A wrong atlas fails here and not in the game: the size its cells need, each cell painted or transparent.
TEST(ExampleSkillArtTest, TheAtlasesHoldTheirCells)
{
    for (const SkillAtlas& atlas : SkillAtlases)
    {
        SCOPED_TRACE(atlas.file);
        const auto png = ExampleArtOf(ExampleRoot() / atlas.file);
        ASSERT_TRUE(png.has_value());
        ASSERT_EQ(png->width, AtlasColumns * CellWidth);
        ASSERT_EQ(png->height, atlas.rows * CellHeight);
        for (int cell = 0; cell < atlas.rows * AtlasColumns; ++cell)
        {
            EXPECT_TRUE(IsWholeOrEmpty(*png, (cell % AtlasColumns) * CellWidth, (cell / AtlasColumns) * CellHeight))
                << cell;
        }
    }
    const auto shade = ExampleArtOf(ExampleRoot() / KeyShade);
    ASSERT_TRUE(shade.has_value());
    EXPECT_EQ(shade->width, 64);
    EXPECT_EQ(shade->height, 56);
}

// The gauges' pictures, at the places of the skin's table.
struct Placed
{
    std::string_view file;
    Box box;
};

constexpr Box LifeFill{22.0f, 444.5f, 196.0f, 454.0f};
constexpr Box ManaFill{22.0f, 460.0f, 196.0f, 469.5f};
constexpr Box AgFill{350.0f, 460.25f, 460.0f, 469.75f};
// The dp the frame's ring and gems cover: a fill above 0 is that long before it grows.
constexpr float RingCovers = 12.0f;
constexpr float GemsCover = 4.0f;

// Where a fill at `fraction` of its maximum ends, `covered` dp of it under the frame.
float FillEnd(const Box& fill, float covered, float fraction)
{
    return fill.left + covered + (fill.Width() - covered) * fraction;
}
constexpr Placed LifeTrough{"barras-canal.png", {0.0f, 438.0f, 208.0f, 478.0f}};
constexpr Placed AgTrough{"ag-canal.png", {340.0f, 455.0f, 470.0f, 475.0f}};
constexpr Placed LifeFrame{"barras-marco.png", LifeTrough.box};
constexpr Placed AgFrame{"ag-marco.png", AgTrough.box};
// The frame's ring and claws again, over the hovered line.
constexpr Placed LifeEnds{"barras-adornos.png", LifeTrough.box};
constexpr Placed AgEnds{"ag-adornos.png", AgTrough.box};
constexpr std::string_view Edge = "filo.png";
constexpr float EdgeWidth = 0.75f;
// The hovered gauge's line, around the fill's whole box.
constexpr float LineWidth = 1.0f;
// Its colour, #ffe9a8: brighter than the rail it lies on.
constexpr glm::vec4 LineColor{1.0f, 233.0f / 255.0f, 168.0f / 255.0f, 1.0f};

Box Around(const Box& box)
{
    return {box.left - LineWidth, box.top - LineWidth, box.right + LineWidth, box.bottom + LineWidth};
}

Box EdgeOf(const Box& fill, float right)
{
    return {right - EdgeWidth, fill.top, right, fill.bottom};
}

// Every gauge at `numerator` / `denominator` of its maximum.
Hud::BarView GaugesAt(Hud::BarView view, int numerator, int denominator, bool hovered)
{
    view.life.maximum = 3512;
    view.mana.maximum = 604;
    view.agMaximum = 2636;
    view.life.value = view.life.maximum * numerator / denominator;
    view.mana.value = view.mana.maximum * numerator / denominator;
    view.ag = view.agMaximum * numerator / denominator;
    view.poisoned = false;
    view.life.help = {.shown = hovered, .text = "Vida: 1/2"};
    view.mana.help = {.shown = hovered, .text = "Mana: 1/2"};
    view.agHelp = {.shown = hovered, .text = "AG : 1/2"};
    return view;
}

class ExampleGaugesTest : public ExampleBarTest
{
protected:
    void SetUp() override
    {
        ExampleBarTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        // Built in place: a SkinDocuments is not to be moved.
        m_documents = std::make_unique<Tests::SkinDocuments>(Xga, Tests::SkinDocuments::FakeLetters, nullptr,
                                                             std::string(Example));
        m_windows = m_documents->OpenWindows<BarWindows>();
        ASSERT_NE(m_windows, nullptr);
        m_pixel = 2.0f * HalfAPixelOn(Tests::HudOf(Xga));
    }

    void Draw(const Hud::BarView& view)
    {
        DrawTheBar(*m_documents, *m_windows, view, Xga);
    }

    // The draw orders of the pictures of `placed.file` at its box, in draw order.
    [[nodiscard]] std::vector<std::size_t> OrdersAt(const Placed& placed) const
    {
        std::vector<std::size_t> orders;
        for (const SkinPiece& piece : PiecesOfTheSkins(*m_documents, placed.file))
        {
            if (AreNear(piece.box, placed.box, m_pixel))
                orders.push_back(piece.order);
        }
        return orders;
    }

    // The one picture of `placed.file` at its box; 0 and a failure without it.
    [[nodiscard]] std::size_t OrderOf(const Placed& placed) const
    {
        const std::vector<std::size_t> orders = OrdersAt(placed);
        EXPECT_EQ(orders.size(), 1u) << placed.file << " " << testing::PrintToString(placed.box);
        return orders.empty() ? 0u : orders.front();
    }

    // The drawn widths of a fill: none, or a picture of `file` from the fill's left edge.
    void ExpectTheFill(std::string_view file, const Box& fill, float covered, float fraction) const
    {
        SCOPED_TRACE(file);
        const Box expected{fill.left, fill.top, FillEnd(fill, covered, fraction), fill.bottom};
        std::vector<Box> drawn;
        for (const SkinPiece& piece : PiecesOfTheSkins(*m_documents, file))
        {
            if (!IsEmpty(piece.box) && std::abs(piece.box.top - fill.top) <= m_pixel)
                drawn.push_back(piece.box);
        }
        if (fraction == 0.0f)
        {
            EXPECT_TRUE(drawn.empty());
            return;
        }
        ASSERT_EQ(drawn.size(), 1u);
        EXPECT_TRUE(AreNear(drawn.front(), expected, m_pixel)) << testing::PrintToString(drawn.front());
    }

    // The bright edges drawn, left to right.
    [[nodiscard]] std::vector<Box> Edges() const
    {
        std::vector<Box> edges;
        for (const SkinPiece& piece : PiecesOfTheSkins(*m_documents, Edge))
            edges.push_back(piece.box);
        std::ranges::sort(edges, {}, [](const Box& box) { return std::pair(box.left, box.top); });
        return edges;
    }

    std::unique_ptr<Tests::SkinDocuments> m_documents;
    std::unique_ptr<BarWindows> m_windows;
    float m_pixel = 0.0f;
};

TEST_F(ExampleGaugesTest, TheTroughsAndFramesLieAtTheirPlacesUnderAndOverTheFills)
{
    Draw(GaugesAt(m_view, 1, 1, false));

    const std::size_t lifeTrough = OrderOf(LifeTrough);
    const std::size_t agTrough = OrderOf(AgTrough);
    const std::size_t lifeFrame = OrderOf(LifeFrame);
    const std::size_t agFrame = OrderOf(AgFrame);
    const std::array<std::pair<Placed, std::pair<std::size_t, std::size_t>>, 3> gauges{
        {{{"relleno-vida.png", LifeFill}, {lifeTrough, lifeFrame}},
         {{"relleno-mana.png", ManaFill}, {lifeTrough, lifeFrame}},
         {{"relleno-ag.png", AgFill}, {agTrough, agFrame}}}};
    for (const auto& [fill, between] : gauges)
    {
        SCOPED_TRACE(fill.file);
        const std::size_t drawn = OrderOf(fill);
        const std::size_t edge = OrderOf({Edge, EdgeOf(fill.box, fill.box.right)});
        EXPECT_LT(between.first, drawn);
        EXPECT_LT(drawn, edge);
        EXPECT_LT(edge, between.second);
    }
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleGaugesTest, TheFillsFollowTheirValuesAndTheEdgeSitsOnTheirEnd)
{
    for (const int halves : {0, 1, 2})
    {
        SCOPED_TRACE(halves);
        const float fraction = static_cast<float>(halves) / 2.0f;
        Draw(GaugesAt(m_view, halves, 2, false));

        ExpectTheFill("relleno-vida.png", LifeFill, RingCovers, fraction);
        ExpectTheFill("relleno-mana.png", ManaFill, RingCovers, fraction);
        ExpectTheFill("relleno-ag.png", AgFill, GemsCover, fraction);
        const std::vector<Box> edges = Edges();
        ASSERT_EQ(edges.size(), halves == 0 ? 0u : 3u);
        if (halves == 0)
            continue;
        const std::array<std::pair<Box, float>, 3> fills{
            {{LifeFill, RingCovers}, {ManaFill, RingCovers}, {AgFill, GemsCover}}};
        for (std::size_t gauge = 0; gauge < fills.size(); ++gauge)
        {
            const auto& [fill, covered] = fills[gauge];
            const Box expected = EdgeOf(fill, FillEnd(fill, covered, fraction));
            EXPECT_TRUE(AreNear(edges[gauge], expected, m_pixel)) << testing::PrintToString(edges[gauge]);
        }
    }
    ExpectNoProblem(m_documents->sink);
}

// The ring and the gems cover the start of the fills: what is left, however little, must show past them.
TEST_F(ExampleGaugesTest, ALowGaugeStillShowsPastTheFramesEnd)
{
    Hud::BarView view = GaugesAt(m_view, 1, 1, false);
    const std::array<std::array<int, 3>, 4> levels{
        {{1, 1, 1},
         {view.life.maximum / 20, view.mana.maximum / 20, view.agMaximum / 20},
         {view.life.maximum / 2, view.mana.maximum / 2, view.agMaximum / 2},
         {view.life.maximum, view.mana.maximum, view.agMaximum}}};
    for (const auto& [life, mana, ag] : levels)
    {
        SCOPED_TRACE(life);
        view.life.value = life;
        view.mana.value = mana;
        view.ag = ag;
        Draw(view);

        const std::array<std::pair<Placed, std::pair<float, float>>, 3> gauges{
            {{{"relleno-vida.png", LifeFill},
              {RingCovers, static_cast<float>(life) / static_cast<float>(view.life.maximum)}},
             {{"relleno-mana.png", ManaFill},
              {RingCovers, static_cast<float>(mana) / static_cast<float>(view.mana.maximum)}},
             {{"relleno-ag.png", AgFill}, {GemsCover, static_cast<float>(ag) / static_cast<float>(view.agMaximum)}}}};
        const std::vector<Box> edges = Edges();
        ASSERT_EQ(edges.size(), gauges.size());
        for (std::size_t gauge = 0; gauge < gauges.size(); ++gauge)
        {
            const auto& [fill, length] = gauges[gauge];
            ExpectTheFill(fill.file, fill.box, length.first, length.second);
            const Box expected = EdgeOf(fill.box, FillEnd(fill.box, length.first, length.second));
            EXPECT_TRUE(AreNear(edges[gauge], expected, m_pixel)) << testing::PrintToString(edges[gauge]);
        }
    }
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleGaugesTest, WithoutAMaximumThereIsNoFillNorEdge)
{
    Hud::BarView view = AtTheEdges(m_view);
    view.life.value = 1;
    view.mana.value = 1;
    view.ag = 1;
    for (const bool poisoned : {false, true})
    {
        SCOPED_TRACE(poisoned);
        view.poisoned = poisoned;
        Draw(view);

        for (const std::string_view file :
             {"relleno-vida.png", "relleno-veneno.png", "relleno-mana.png", "relleno-ag.png"})
        {
            for (const SkinPiece& piece : PiecesOfTheSkins(*m_documents, file))
                EXPECT_TRUE(IsEmpty(piece.box)) << file;
        }
        EXPECT_TRUE(Edges().empty());
    }
    ExpectNoProblem(m_documents->sink);
}

// Every piece drawn but the life's two fills, in order: its picture and its box.
std::vector<std::pair<int, std::array<float, 4>>> AllButTheLifesFill(const Tests::SkinDocuments& documents)
{
    const auto healthy = ExampleArtOf(ExampleRoot() / "relleno-vida.png");
    const auto poisoned = ExampleArtOf(ExampleRoot() / "relleno-veneno.png");
    std::vector<std::pair<int, std::array<float, 4>>> pieces;
    for (const Tests::GuiPiece& piece : Tests::PiecesOf(documents.list))
    {
        if (piece.vertices.empty())
            continue;
        const auto texture = piece.command.texture ? documents.store.Find(*piece.command.texture) : std::nullopt;
        if (texture && (IsThePicture(texture->texture, *healthy) || IsThePicture(texture->texture, *poisoned)))
            continue;
        const Box box = PieceOn(piece, Tests::HudOf(Xga), Xga).box;
        const int picture = piece.command.texture ? static_cast<int>(piece.command.texture->value) : -1;
        pieces.push_back({picture, {box.left, box.top, box.right, box.bottom}});
    }
    return pieces;
}

TEST_F(ExampleGaugesTest, PoisonSwapsTheLifesFillAndNothingElse)
{
    for (const int halves : {0, 1, 2})
    {
        SCOPED_TRACE(halves);
        const float fraction = static_cast<float>(halves) / 2.0f;
        Hud::BarView view = GaugesAt(m_view, halves, 2, false);
        Draw(view);
        const auto healthy = AllButTheLifesFill(*m_documents);
        ExpectTheFill("relleno-vida.png", LifeFill, RingCovers, fraction);
        ExpectTheFill("relleno-veneno.png", LifeFill, RingCovers, 0.0f);

        view.poisoned = true;
        Draw(view);

        EXPECT_EQ(AllButTheLifesFill(*m_documents), healthy);
        ExpectTheFill("relleno-vida.png", LifeFill, RingCovers, 0.0f);
        ExpectTheFill("relleno-veneno.png", LifeFill, RingCovers, fraction);
        ExpectTheFill("relleno-mana.png", ManaFill, RingCovers, fraction);
    }
    ExpectNoProblem(m_documents->sink);
}

// The line is over the frame and under the texts; the ring and the claws cover it as they cover the fill.
TEST_F(ExampleGaugesTest, AHoveredGaugeHasALineAroundItsFillsWholeBox)
{
    struct Hovered
    {
        Box fill;
        Placed frame;
        Placed ends;
    };
    const std::array<Hovered, 3> gauges{
        {{LifeFill, LifeFrame, LifeEnds}, {ManaFill, LifeFrame, LifeEnds}, {AgFill, AgFrame, AgEnds}}};

    Draw(GaugesAt(m_view, 1, 2, false));
    for (const Hovered& gauge : gauges)
    {
        EXPECT_FALSE(PlainQuadAt(*m_documents, Around(gauge.fill), 2.0f * m_pixel).has_value());
        EXPECT_TRUE(OrdersAt(gauge.ends).empty());
    }

    Draw(GaugesAt(m_view, 1, 2, true));
    const std::vector<Data::Textures::Texture> own = ExampleArt();
    const std::vector<SkinPiece> letters = PiecesWith(
        *m_documents, [&own](const Data::Textures::LoadedTexture& texture)
        { return texture.sampling.filter != Data::Textures::Filter::Nearest && !IsOneOf(own, texture.texture); });
    for (const Hovered& gauge : gauges)
    {
        SCOPED_TRACE(testing::PrintToString(gauge.fill));
        // Twice the tolerance: RmlUi puts a box and its border on whole pixels, each edge on its own.
        const auto line = PlainQuadAt(*m_documents, Around(gauge.fill), 2.0f * m_pixel);
        ASSERT_TRUE(line.has_value());
        const std::vector<Tests::GuiPiece> pieces = Tests::PiecesOf(m_documents->list);
        for (const Render::GuiVertex& vertex : pieces[*line].vertices)
            EXPECT_TRUE(IsTheColor(vertex, LineColor));
        // A little off the middle: a quad's two triangles meet on its diagonal.
        const glm::vec2 inside((gauge.fill.left + gauge.fill.right) / 2.0f + 0.3f,
                               (gauge.fill.top + gauge.fill.bottom) / 2.0f + 0.1f);
        EXPECT_FALSE(IsUnderAPlainColour(*m_documents, inside));
        const std::size_t ends = OrderOf(gauge.ends);
        EXPECT_LT(OrderOf(gauge.frame), *line);
        EXPECT_LT(*line, ends);
        EXPECT_TRUE(std::ranges::any_of(letters, [&gauge, ends](const SkinPiece& text)
                                        { return text.order > ends && Overlap(text.box, gauge.fill); }));
    }
    ExpectNoProblem(m_documents->sink);
}

// Each help's point under the middle of its gauge's zone.
TEST_F(ExampleGaugesTest, TheHelpsPointAtTheMiddleOfTheirGauges)
{
    Draw(GaugesAt(m_view, 1, 2, true));

    std::vector<float> lefts;
    for (const SkinPiece& piece : PiecesOfTheSkins(*m_documents, "punta.png"))
        lefts.push_back(piece.box.left);
    for (const float left : {109.0f, 401.0f})
    {
        EXPECT_TRUE(std::ranges::any_of(lefts, [this, left](float drawn) { return std::abs(drawn - left) <= m_pixel; }))
            << left;
    }
    ExpectNoProblem(m_documents->sink);
}

TEST(ExampleGaugeArtTest, ThePiecesHoldFourPixelsAUnitAndTheOldOnesAreGone)
{
    struct Picture
    {
        std::string_view file;
        int width = 0;
        int height = 0;
    };
    constexpr std::array<Picture, 11> Pictures{{{"barras-canal.png", 832, 160},
                                                {"barras-marco.png", 832, 160},
                                                {"barras-adornos.png", 832, 160},
                                                {"ag-canal.png", 520, 80},
                                                {"ag-marco.png", 520, 80},
                                                {"ag-adornos.png", 520, 80},
                                                {"relleno-vida.png", 696, 38},
                                                {"relleno-veneno.png", 696, 38},
                                                {"relleno-mana.png", 696, 38},
                                                {"relleno-ag.png", 440, 38},
                                                {"filo.png", 3, 38}}};
    for (const Picture& picture : Pictures)
    {
        SCOPED_TRACE(picture.file);
        const auto png = ExampleArtOf(ExampleRoot() / picture.file);
        ASSERT_TRUE(png.has_value());
        EXPECT_EQ(png->width, picture.width);
        EXPECT_EQ(png->height, picture.height);
    }
    for (const std::string_view old : {"marcas.png", "marcas-ag.png", "marco.png", "marco-ag.png"})
        EXPECT_FALSE(std::filesystem::exists(ExampleRoot() / old)) << old;
}

// The red, green and blue of a row's first texel.
int LightOfRow(const Data::Textures::Texture& picture, int row)
{
    const std::size_t at = static_cast<std::size_t>(row * picture.width) * 4;
    return picture.pixels[at] + picture.pixels[at + 1] + picture.pixels[at + 2];
}

// The rail above a fill shades its first dp, over which the thin shine comes out; a fill is stretched to its value, so
// its columns are all the same.
TEST(ExampleGaugeArtTest, TheFillsAreShadedUnderTheRail)
{
    for (const std::string_view file : {"relleno-vida.png", "relleno-veneno.png", "relleno-mana.png", "relleno-ag.png"})
    {
        SCOPED_TRACE(file);
        const auto png = ExampleArtOf(ExampleRoot() / file);
        ASSERT_TRUE(png.has_value());
        int brightest = 0;
        for (int row = 0; row < png->height; ++row)
            brightest = std::max(brightest, LightOfRow(*png, row));
        EXPECT_LT(LightOfRow(*png, 3), brightest / 2);
        const std::size_t width = static_cast<std::size_t>(png->width) * 4;
        for (std::size_t at = 0; at < png->pixels.size(); ++at)
        {
            const std::size_t first = (at / width * width) + (at % 4);
            ASSERT_EQ(png->pixels[at], png->pixels[first]) << at;
        }
    }
}

// The four menu icons: 11 x 11 in the middle of their discs, each a picture of its own.
struct MenuIcon
{
    std::string_view file;
    std::string_view lit;
    Box box;
    bool Hud::BarView::*open = nullptr;
    Hud::BarHelp Hud::BarView::*help = nullptr;
};

const std::array<MenuIcon, 4> MenuIcons{{{"menu-grupo.png",
                                          "menu-grupo-dorado.png",
                                          {479.5f, 452.5f, 490.5f, 463.5f},
                                          &Hud::BarView::partyOpen,
                                          &Hud::BarView::partyHelp},
                                         {"menu-personaje.png",
                                          "menu-personaje-dorado.png",
                                          {505.5f, 452.5f, 516.5f, 463.5f},
                                          &Hud::BarView::characterOpen,
                                          &Hud::BarView::characterHelp},
                                         {"menu-inventario.png",
                                          "menu-inventario-dorado.png",
                                          {531.5f, 452.5f, 542.5f, 463.5f},
                                          &Hud::BarView::inventoryOpen,
                                          &Hud::BarView::inventoryHelp},
                                         {"menu-comandos.png",
                                          "menu-comandos-dorado.png",
                                          {557.5f, 452.5f, 568.5f, 463.5f},
                                          &Hud::BarView::commandsOpen,
                                          &Hud::BarView::commandsHelp}}};

class ExampleMenuTest : public ExampleGaugesTest
{
protected:
    // No button open nor hovered.
    [[nodiscard]] Hud::BarView AtRest() const
    {
        Hud::BarView view = m_view;
        for (const MenuIcon& icon : MenuIcons)
        {
            view.*icon.open = false;
            (view.*icon.help).shown = false;
        }
        return view;
    }

    // The pictures of `file` drawn, the lowest first: all at the icon's place.
    [[nodiscard]] std::vector<SkinPiece> Drawn(const MenuIcon& icon, std::string_view file) const
    {
        std::vector<SkinPiece> pieces = PiecesOfTheSkins(*m_documents, file);
        for (const SkinPiece& piece : pieces)
            EXPECT_TRUE(AreNear(piece.box, icon.box, m_pixel)) << file << testing::PrintToString(piece.box);
        return pieces;
    }
};

// The PNGs carry their gold: untinted is as painted.
bool IsUntinted(const SkinPiece& piece)
{
    return piece.color.r == 1.0f && piece.color.g == 1.0f && piece.color.b == 1.0f;
}

TEST_F(ExampleMenuTest, AtRestEachIconIsDrawnOnceAsPainted)
{
    Draw(AtRest());

    for (const MenuIcon& icon : MenuIcons)
    {
        SCOPED_TRACE(icon.file);
        const std::vector<SkinPiece> drawn = Drawn(icon, icon.file);
        ASSERT_EQ(drawn.size(), 1u);
        EXPECT_TRUE(IsUntinted(drawn.front()));
        EXPECT_TRUE(Drawn(icon, icon.lit).empty());
    }
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleMenuTest, AHoveredIconIsDrawnLit)
{
    for (const MenuIcon& hovered : MenuIcons)
    {
        SCOPED_TRACE(hovered.file);
        Hud::BarView view = AtRest();
        (view.*hovered.help) = {.shown = true, .text = "Ayuda"};
        Draw(view);

        for (const MenuIcon& icon : MenuIcons)
            EXPECT_EQ(Drawn(icon, icon.lit).size(), icon.file == hovered.file ? 1u : 0u) << icon.lit;
    }
    ExpectNoProblem(m_documents->sink);
}

// The open window's ring lies between the two.
TEST_F(ExampleMenuTest, AnOpenWindowsIconIsLitOverItsRing)
{
    for (const MenuIcon& open : MenuIcons)
    {
        SCOPED_TRACE(open.file);
        Hud::BarView view = AtRest();
        view.*open.open = true;
        Draw(view);

        const std::vector<SkinPiece> resting = Drawn(open, open.file);
        const std::vector<SkinPiece> lit = Drawn(open, open.lit);
        const std::vector<SkinPiece> rings = PiecesOfTheSkins(*m_documents, "disco-abierto.png");
        ASSERT_EQ(resting.size(), 1u);
        ASSERT_EQ(lit.size(), 1u);
        ASSERT_EQ(rings.size(), 1u);
        EXPECT_LT(resting.front().order, rings.front().order);
        EXPECT_LT(rings.front().order, lit.front().order);
    }
    ExpectNoProblem(m_documents->sink);
}

// The lit icon has the resting one's shape and is clearly lighter.
TEST(ExampleMenuArtTest, TheLitIconsHaveTheSameShapeAndAreLighter)
{
    for (const MenuIcon& icon : MenuIcons)
    {
        SCOPED_TRACE(icon.lit);
        const auto resting = ExampleArtOf(ExampleRoot() / icon.file);
        const auto lit = ExampleArtOf(ExampleRoot() / icon.lit);
        ASSERT_TRUE(resting.has_value());
        ASSERT_TRUE(lit.has_value());
        ASSERT_EQ(lit->pixels.size(), resting->pixels.size());
        int gained = 0;
        int painted = 0;
        for (std::size_t at = 0; at < lit->pixels.size(); at += 4)
        {
            ASSERT_EQ(lit->pixels[at + 3], resting->pixels[at + 3]);
            if (resting->pixels[at + 3] < 128)
                continue;
            gained += (lit->pixels[at] + lit->pixels[at + 1] + lit->pixels[at + 2]) -
                      (resting->pixels[at] + resting->pixels[at + 1] + resting->pixels[at + 2]);
            ++painted;
        }
        ASSERT_GT(painted, 0);
        EXPECT_GT(gained / painted, 60);
    }
}

TEST(ExampleMenuArtTest, TheIconsHoldFourPixelsAUnitAndTheOldOnesAreGone)
{
    for (const MenuIcon& icon : MenuIcons)
    {
        const auto png = ExampleArtOf(ExampleRoot() / icon.file);
        ASSERT_TRUE(png.has_value()) << icon.file;
        EXPECT_EQ(png->width, 44) << icon.file;
        EXPECT_EQ(png->height, 44) << icon.file;
    }
    for (const std::string_view old : {"grupo.png", "personaje.png", "inventario.png", "comandos.png"})
        EXPECT_FALSE(std::filesystem::exists(ExampleRoot() / old)) << old;
}
} // namespace
} // namespace Client::GameGui
