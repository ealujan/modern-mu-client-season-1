#include "Gui/BarWindows.h"
#include "gui/support/SkinWindows.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/PngImage.h"
#include "Data/Textures/Sampling.h"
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
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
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

constexpr std::string_view Example = "ejemplo";
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize Hd{1600, 900};
// The art of season1's bar, which the example draws none of.
constexpr std::array<std::string_view, 7> Season1BarArt{
    "Menu01_new.jpg", "Menu02.jpg", "Menu03_new.jpg", "Menu_Red.jpg", "Menu_Green.jpg", "Menu_Blue.jpg", "Menu04.tga"};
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

TEST_F(ExampleBarTest, TheExampleBringsOnlyTheBar)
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

// The size of each of the example's PNGs.
std::set<std::pair<int, int>> ArtSizes()
{
    std::set<std::pair<int, int>> sizes;
    for (const std::filesystem::directory_entry& file :
         std::filesystem::directory_iterator(InterfaceRoot() / "skins" / Example))
    {
        if (file.path().extension() != ".png")
            continue;
        const std::optional<std::vector<char>> bytes = Tests::ReadFileBytes(file.path());
        EXPECT_TRUE(bytes.has_value()) << file.path();
        if (!bytes.has_value())
            continue;
        const auto decoded = Data::Textures::DecodePng(std::as_bytes(std::span(*bytes)));
        EXPECT_TRUE(decoded.HasValue()) << file.path();
        if (decoded.HasValue())
            sizes.emplace(decoded.Value().width, decoded.Value().height);
    }
    return sizes;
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
                         const std::set<std::pair<int, int>>& artSizes)
{
    DrawnTextures drawn;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto texture = command.texture ? store.Find(*command.texture) : std::nullopt;
        if (!texture)
            continue;
        if (texture->sampling.filter == Data::Textures::Filter::Nearest)
            ++drawn.gameArt;
        else if (artSizes.contains({texture->texture.width, texture->texture.height}))
            ++drawn.skinArt;
        else
            ++drawn.pages;
    }
    return drawn;
}

TEST_F(ExampleBarTest, TheExampleDrawsWithItsOwnArtAndLetters)
{
    const std::set<std::pair<int, int>> sizes = ArtSizes();
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    for (const Hud::BarLayer layer : {Hud::BarLayer::Fondo, Hud::BarLayer::Frente})
    {
        static_cast<void>(CommandsOf(documents, *windows, layer, m_view));
        const DrawnTextures drawn = TexturesOf(documents.list, documents.store, sizes);
        EXPECT_GT(drawn.skinArt, 0u);
        EXPECT_GT(drawn.pages, 0u);
        EXPECT_EQ(drawn.gameArt > 0, layer == Hud::BarLayer::Frente) << "only the skill icons are the game's";
    }
    const std::set<std::string> art = ArtOf(*documents.host);
    EXPECT_TRUE(art.contains("skins/ejemplo/panel.png"));
    for (const std::string& source : art)
    {
        for (const std::string_view bar : Season1BarArt)
            EXPECT_EQ(source.find(bar), std::string::npos) << source;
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
    using Member = Hud::BarHelp Hud::BarView::*;
    for (const Member help :
         {&Hud::BarView::experienceHelp, &Hud::BarView::agHelp, &Hud::BarView::partyHelp, &Hud::BarView::characterHelp,
          &Hud::BarView::inventoryHelp, &Hud::BarView::commandsHelp, &Hud::BarView::guildHelp})
    {
        Hud::BarView view = AtTheEdges(m_view);
        view.*help = {.shown = true, .text = "Exp : 4294967295/4294967295"};
        DrawTheBar(documents, *windows, view, Xga);
    }
    for (Hud::BarOrb Hud::BarView::*orb : {&Hud::BarView::life, &Hud::BarView::mana})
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
} // namespace
} // namespace Client::GameGui
