#include "Gui/BarWindows.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/SkinWindows.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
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
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

TEST_F(ExampleBarTest, TheOtherWindowsAreSeason1s)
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
        EXPECT_TRUE(std::ranges::all_of(window.skinFiles,
                                        [](const std::string& file) { return file.starts_with("skins/season1/"); }));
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
    for (const std::string_view name : {"quickSlot", "skill", "friends", "guild", "skillList", "ravenOrder"})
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

// `view` with one skill of `art` in each of the three places: the hero's at 304, 444, the list's one cell at 304, 370
// and a raven's order at 320, 330.
Hud::BarView WithThreeSkills(Hud::BarView view, std::string_view art, int cell, bool numbered)
{
    Hud::BarSkill skill{.art = std::string(art), .cell = cell, .number = 7, .numbered = numbered};
    view.skillShown = true;
    view.skill = skill;
    view.skillListOpen = true;
    view.skillListWidth = 1;
    view.skillList = {skill};
    skill.column = 2;
    view.ravenOrders = {skill};
    return view;
}

// The icons' places (20 x 28 inside their cell) and, below, the shade's (16 x 14 at 6, 18 of the cell): the hero's,
// the list's and the raven's order's.
constexpr std::array<Box, 3> IconPlaces{
    {{310.0f, 448.0f, 330.0f, 476.0f}, {310.0f, 374.0f, 330.0f, 402.0f}, {326.0f, 334.0f, 346.0f, 362.0f}}};
constexpr std::array<Box, 3> ShadePlaces{
    {{310.0f, 462.0f, 326.0f, 476.0f}, {310.0f, 388.0f, 326.0f, 402.0f}, {326.0f, 348.0f, 342.0f, 362.0f}}};

// Where a piece of the bar was drawn, its place in the draw order and, of an art, the UVs it takes.
struct SkinPiece
{
    std::size_t order = 0;
    Box box;
    glm::vec2 from{0.0f};
    glm::vec2 to{0.0f};
};

// The pieces of `documents`' list drawn with a texture that `matches`, in draw order.
std::vector<SkinPiece> PiecesWith(const Tests::SkinDocuments& documents,
                                  const std::function<bool(const Data::Textures::LoadedTexture&)>& matches)
{
    const Render::CanvasTransform hud = Tests::HudOf(Xga);
    const std::vector<Tests::GuiPiece> drawn = Tests::PiecesOf(documents.list);
    std::vector<SkinPiece> found;
    for (std::size_t order = 0; order < drawn.size(); ++order)
    {
        const Tests::GuiPiece& piece = drawn[order];
        const auto texture = piece.command.texture ? documents.store.Find(*piece.command.texture) : std::nullopt;
        if (!texture || piece.vertices.empty() || !matches(*texture))
            continue;
        SkinPiece skin{
            .order = order, .box = PieceOn(piece, hud, Xga).box, .from = glm::vec2(1.0e9f), .to = glm::vec2(-1.0e9f)};
        for (const Render::GuiVertex& vertex : piece.vertices)
        {
            skin.from = glm::min(skin.from, vertex.uv);
            skin.to = glm::max(skin.to, vertex.uv);
        }
        found.push_back(skin);
    }
    return found;
}

std::vector<SkinPiece> PiecesOfTheSkins(const Tests::SkinDocuments& documents, std::string_view file)
{
    const auto png = ExampleArtOf(ExampleRoot() / file);
    if (!png)
        return {};
    return PiecesWith(documents, [&png](const Data::Textures::LoadedTexture& texture)
                      { return IsOneOf(std::span(&*png, 1), texture.texture); });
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
    {{310.0f, 462.0f, 330.0f, 476.0f}, {310.0f, 388.0f, 330.0f, 402.0f}, {326.0f, 348.0f, 346.0f, 362.0f}}};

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
} // namespace
} // namespace Client::GameGui
