#include "Gui/BarWindows.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/BarDocuments.h"
#include "support/BarScenes.h"
#include "support/OriginalBarZones.h"
#include "support/PortedBar.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <vector>

// season1's bar documents against the ported drawing (bar Tasks 5 and 7): each layer, shown a view of the HUD's frame
// and drawn, gives the quads Hud::BarDrawing gave for it, with the colors, the art and the blends, as recorded before
// it was deleted (data/bar/ported-layers.txt).
namespace Client::GameGui
{
namespace
{
using Hud::BarLayer;
using Tests::BarState;
using Tests::BarStates;
using Tests::DrawnVertex;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

std::filesystem::path PortedData()
{
    return std::filesystem::path(MU_CLIENT_BAR_DATA_DIR) / "ported-layers.txt";
}

// How many helps the view shows: a help state's last layer shows its one.
std::ptrdiff_t HelpsShown(const Hud::BarView& view)
{
    const std::array<const Hud::BarHelp*, 9> helps{&view.experienceHelp, &view.agHelp,       &view.life.help,
                                                   &view.mana.help,      &view.partyHelp,    &view.characterHelp,
                                                   &view.inventoryHelp,  &view.commandsHelp, &view.guildHelp};
    return std::ranges::count_if(helps, [](const Hud::BarHelp* help) { return help->shown; });
}

// A layer at its point of the HUD's frame, with the view as the frame filled it there.
struct LayerAtItsPoint
{
    BarLayer layer = BarLayer::Fondo;
    Hud::BarView view;
};

class Season1BarTest : public Tests::BarSceneTest
{
protected:
    void SetUp() override
    {
        BarSceneTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        m_art.emplace(m_dataRoot);
        ASSERT_FALSE(HasFailure());
        m_ported = Tests::ReadPortedLayers(PortedData());
        ASSERT_FALSE(m_ported.empty());
    }

    // The layers of a HUD frame in `state`, at their four points.
    std::vector<LayerAtItsPoint> LayersOf(const BarState& state)
    {
        auto scene = NewScene(Xga);
        state.setUp(*scene);
        scene->mouse = state.mouse;
        std::vector<LayerAtItsPoint> layers;
        const Tests::OriginalBarPorts original(scene->mouse);
        const Hud::BarPorts ports{.inZone = original.Ports()->inZone,
                                  .show = [&layers](BarLayer layer, const Hud::BarView& view)
                                  { layers.push_back({.layer = layer, .view = view}); }};
        const auto drawn = Hud(*scene, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return layers;
    }

    // Each layer of each state, shown and drawn by the documents on `screen`, against the recorded ported drawing.
    void ExpectTheBarOn(Core::PixelSize screen)
    {
        Tests::BarDocuments documents(screen);
        ASSERT_NE(documents.windows, nullptr);
        const Render::CanvasTransform hud = Tests::HudOf(screen);
        for (const BarState& state : BarStates)
        {
            const std::vector<LayerAtItsPoint> layers = LayersOf(state);
            ASSERT_EQ(layers.size(), 4U) << state.name;
            EXPECT_EQ(HelpsShown(layers.back().view), state.mouse == Ui::Point{} ? 0 : 1) << state.name;
            for (const LayerAtItsPoint& at : layers)
            {
                const std::string key = Tests::PortedLayerKey(screen, state.name, at.layer);
                SCOPED_TRACE(key);
                documents.windows->Show(at.layer, at.view, hud);
                documents.list.ClearCommands();
                documents.windows->Draw(at.layer, hud, documents.list);
                const auto ported = m_ported.find(key);
                ASSERT_NE(ported, m_ported.end());
                // Every layer draws: the bar's pieces, the AG's number, the orbs and the numbers.
                EXPECT_FALSE(ported->second.vertices.empty());
                ExpectTheSameVertices(Tests::GuiVertices(documents.list, documents.store, *m_art),
                                      ported->second.vertices);
            }
        }
        ExpectNoWarning(documents.sink);
    }

    static void ExpectNoWarning(const Tests::RecordingSink& sink)
    {
        const auto warning = std::ranges::find(sink.levels, Core::LogLevel::Warning);
        if (warning == sink.levels.end())
            return;
        ADD_FAILURE() << std::ranges::count(sink.levels, Core::LogLevel::Warning) << " warnings, the first: "
                      << sink.lines[static_cast<std::size_t>(warning - sink.levels.begin())];
    }

    static void ExpectTheSameVertices(const std::vector<DrawnVertex>& drawn, const std::vector<DrawnVertex>& ported)
    {
        const auto [first, other] = std::ranges::mismatch(drawn, ported);
        if (first == drawn.end() && other == ported.end())
            return;
        const auto at = static_cast<std::size_t>(first - drawn.begin());
        ADD_FAILURE() << std::format("{} vertices drawn, {} ported; the first that differs is {}:\n  drawn  ",
                                     drawn.size(), ported.size(), at)
                      << (first != drawn.end() ? ::testing::PrintToString(*first) : std::string("none"))
                      << "\n  ported "
                      << (other != ported.end() ? ::testing::PrintToString(*other) : std::string("none"));
    }

    std::optional<Tests::BarArt> m_art;
    Tests::PortedLayers m_ported;
};

// The four layers of the states (the helps one at a time) at both sizes: the same vertices, colors, art and blends
// as the ported drawing, which started from the batch as the HUD's frame left it at each layer's point.
TEST_F(Season1BarTest, EachLayerDrawsAsThePortedBar)
{
    ExpectTheBarOn(Xga);
    ExpectTheBarOn(FullHd);
}

// A Windows checkout (core.autocrlf) gives the recording CRLF line ends: it reads the same layers.
TEST(PortedLayersDataTest, ACrlfCopyReadsTheSameLayers)
{
    const Tests::PortedLayers recorded = Tests::ReadPortedLayers(PortedData());
    ASSERT_FALSE(recorded.empty());
    const Tests::TemporaryFolder folder("bar-ported");
    const std::filesystem::path copy = folder.Path() / "ported-layers.txt";
    {
        std::ifstream lf(PortedData(), std::ios::binary);
        std::ofstream crlf(copy, std::ios::binary);
        for (std::string line; std::getline(lf, line);)
            crlf << line << "\r\n";
    }

    const Tests::PortedLayers fromCrlf = Tests::ReadPortedLayers(copy);

    ASSERT_EQ(fromCrlf.size(), recorded.size());
    for (const auto& [key, layer] : recorded)
    {
        const auto read = fromCrlf.find(key);
        ASSERT_NE(read, fromCrlf.end()) << key;
        EXPECT_EQ(read->second.vertices, layer.vertices) << key;
        EXPECT_EQ(read->second.leaves, layer.leaves) << key;
    }
}

// The bar is one set: a skin that brings one of its documents brings the bar, and the ones it lacks draw nothing and
// name no zone (it is not season1's mixed with it).
TEST(SkinBarSetTest, ASkinsBarIsOneSet)
{
    const Tests::TemporaryFolder folder("bar-set");
    const std::filesystem::path interface = Tests::RepoDataDir().parent_path() / "Interface";
    std::filesystem::create_directories(folder.Path() / "skins");
    std::filesystem::copy(interface / "skins" / "season1", folder.Path() / "skins" / "season1",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directories(folder.Path() / "skins" / "parcial");
    std::ofstream(folder.Path() / "skins" / "parcial" / "barra-frente.rml")
        << R"(<rml><body data-model="bar" style="pointer-events: none;">)"
           R"(<div style="position: absolute; left: 0dp; top: 0dp; width: 10dp; height: 10dp;" mu-zone="skill"></div>)"
           R"(</body></rml>)";
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Tests::FakeClock clock;
    Tests::FakeTextureStore store;
    const Gui::FolderSkinFiles skins{folder.Path()};
    Render::GuiDrawList list;
    auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = store,
                                                      .clock = clock,
                                                      .log = log,
                                                      .dataRoot = Tests::RepoDataDir(),
                                                      .skins = skins,
                                                      .skin = "parcial"},
                                     Xga);
    ASSERT_TRUE(host.HasValue()) << host.Error();
    const Render::CanvasTransform hud = Tests::HudOf(Xga);

    auto bar = BarWindows::Open(*host.Value());
    ASSERT_TRUE(bar.HasValue()) << bar.Error();
    bar.Value()->Show(BarLayer::Frente, Hud::BarView{}, hud);
    static_cast<void>(host.Value()->MouseMove({hud.X(5.0f), hud.Y(5.0f)}));
    bar.Value()->Draw(BarLayer::Fondo, hud, list);
    EXPECT_TRUE(bar.Value()->InZone("skill"));

    // Season1's life place: the zone is not parcial's, and the mouse is in the middle of where it would be.
    const std::vector<Tests::OriginalBarZone> original = Tests::OriginalBarZones(Hud::BarView{});
    const auto life = std::ranges::find(original, "life", &Tests::OriginalBarZone::name);
    ASSERT_NE(life, original.end());
    static_cast<void>(host.Value()->MouseMove({hud.X(static_cast<float>(life->left + life->right) / 2.0f),
                                               hud.Y(static_cast<float>(life->top + life->bottom) / 2.0f)}));
    EXPECT_FALSE(bar.Value()->InZone("life"));
    EXPECT_TRUE(list.Commands().empty());
    EXPECT_EQ(std::ranges::count(sink.levels, Core::LogLevel::Warning), 0);
    bar.Value().reset();
}
} // namespace
} // namespace Client::GameGui
