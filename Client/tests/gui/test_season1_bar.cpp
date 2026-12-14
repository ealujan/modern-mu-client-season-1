#include "Gui/BarWindows.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/BarScenes.h"
#include "support/OriginalBarZones.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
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

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

std::filesystem::path PortedData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "bar" / "ported-layers.txt";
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
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<BarWindows>();
        ASSERT_NE(windows, nullptr);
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
                windows->Show(at.layer, at.view, hud);
                documents.list.ClearCommands();
                windows->Draw(at.layer, hud, documents.list);
                const auto ported = m_ported.find(key);
                ASSERT_NE(ported, m_ported.end());
                // Every layer draws: the bar's pieces, the AG's number, the orbs and the numbers.
                EXPECT_FALSE(ported->second.vertices.empty());
                Tests::ExpectTheSameVertices(Tests::GuiVertices(documents.list, documents.store, *m_art),
                                             ported->second.vertices);
            }
        }
        Tests::ExpectNoWarning(documents.sink);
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
        EXPECT_EQ(read->second.handOff, layer.handOff) << key;
    }
}
} // namespace
} // namespace Client::GameGui
