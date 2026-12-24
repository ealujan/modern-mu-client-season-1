#include "Gui/DocumentLayers.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/GuiColors.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Gui::GuiBox;

constexpr std::array<std::string_view, 2> Documents{"capa-uno", "capa-dos"};
constexpr std::uint32_t Red = 0xff0000ffu;
constexpr std::uint32_t Green = 0xff00ff00u;
// capa-uno.rml's zone `uno`: 20 × 20 dp at (10, 10); capa-dos.rml's `dos`: 30 × 20 at (50, 10); ajena's capa-uno.rml
// has its `uno` at (100, 10).
constexpr GuiBox UnoBox{.left = 10.0f, .top = 10.0f, .right = 30.0f, .bottom = 30.0f};
constexpr GuiBox DosBox{.left = 50.0f, .top = 10.0f, .right = 80.0f, .bottom = 30.0f};
constexpr GuiBox AjenaUnoBox{.left = 100.0f, .top = 10.0f, .right = 120.0f, .bottom = 30.0f};

class DocumentLayersTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model.Bind("colorUno", &m_colorUno);
        m_model.Bind("colorDos", &m_colorDos);
        m_model.Zone("uno");
        m_model.Zone("dos");
    }

    void UseSkin(std::string skin)
    {
        m_host.reset();
        auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = m_store,
                                                          .clock = m_clock,
                                                          .log = m_log,
                                                          .dataRoot = Tests::RepoDataDir(),
                                                          .skins = m_skins,
                                                          .skin = std::move(skin)},
                                         Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
    }

    void OpenLayers()
    {
        auto layers = DocumentLayers::Open(*m_host, m_model, Documents);
        ASSERT_TRUE(layers.HasValue()) << layers.Error();
        m_layers = std::move(layers).Value();
    }

    [[nodiscard]] Render::CanvasTransform Canvas() const
    {
        return Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center);
    }

    // The colors the layer draws.
    [[nodiscard]] std::vector<std::uint32_t> Drawn(std::size_t layer)
    {
        m_list.ClearCommands();
        m_layers->Draw(layer, Canvas(), m_list);
        std::vector<std::uint32_t> colors;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            for (const Render::GuiVertex& vertex : m_list.Vertices(command.mesh))
                colors.push_back(Tests::PackedBytesOf(vertex.color));
        }
        return colors;
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    Gui::FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    // Before the host and the layers, which they outlive.
    Render::GuiDrawList m_list;
    Gui::GuiModel m_model{"capas"};
    std::string m_colorUno;
    std::string m_colorDos;
    std::unique_ptr<Gui::GuiHost> m_host;
    std::unique_ptr<DocumentLayers> m_layers;
};

TEST_F(DocumentLayersTest, LayersShareOneModel)
{
    UseSkin(std::string(Gui::Season1Skin));
    OpenLayers();
    m_layers->Show(0, Canvas());
    m_layers->Show(1, Canvas());
    m_colorUno = "1 0 0 1";
    m_colorDos = "0 1 0 1";
    m_model.Changed("colorUno");
    m_model.Changed("colorDos");

    m_layers->Show(0, Canvas());
    EXPECT_EQ(Drawn(0), std::vector<std::uint32_t>(6, Red));
    // The second shows its field at its own Show: not before it.
    EXPECT_NE(Drawn(1), std::vector<std::uint32_t>(6, Green));
    m_layers->Show(1, Canvas());
    EXPECT_EQ(Drawn(1), std::vector<std::uint32_t>(6, Green));
    EXPECT_EQ(Drawn(0), std::vector<std::uint32_t>(6, Red));
}

TEST_F(DocumentLayersTest, ZonesAnswerAcrossTheLayers)
{
    UseSkin(std::string(Gui::Season1Skin));
    OpenLayers();
    m_layers->Show(0, Canvas());
    m_layers->Show(1, Canvas());

    EXPECT_EQ(m_layers->ZoneBox("uno"), UnoBox);
    EXPECT_EQ(m_layers->ZoneBox("dos"), DosBox);
    EXPECT_EQ(m_layers->ZoneBox("tres"), std::nullopt);
    static_cast<void>(m_host->MouseMove({20.0f, 20.0f}));
    EXPECT_TRUE(m_layers->InZone("uno"));
    EXPECT_FALSE(m_layers->InZone("dos"));
    static_cast<void>(m_host->MouseMove({60.0f, 20.0f}));
    EXPECT_TRUE(m_layers->InZone("dos"));
}

// Two documents of a family may stand on two canvases (the guild's window and its war score): showing one does not lay
// the other out again on a canvas that is not its own, which would cost both layouts in every frame.
TEST_F(DocumentLayersTest, ShowingADocumentLeavesTheOthersOnTheirCanvas)
{
    UseSkin(std::string(Gui::Season1Skin));
    OpenLayers();
    Render::CanvasTransform moved = Canvas();
    moved.offsetX += 200;
    m_layers->Show(0, Canvas());
    m_layers->Show(1, moved);

    static_cast<void>(m_host->MouseMove({20.0f, 20.0f}));
    EXPECT_TRUE(m_layers->InZone("uno"));
    static_cast<void>(m_host->MouseMove({260.0f, 20.0f}));
    EXPECT_TRUE(m_layers->InZone("dos"));
}

// ajena has capa-uno.rml and lacks capa-dos.rml: the family is ajena's, and the second draws nothing and names no zone.
TEST_F(DocumentLayersTest, ASkinBringsTheFamilyWhole)
{
    UseSkin("ajena");
    OpenLayers();
    m_layers->Show(0, Canvas());
    m_layers->Show(1, Canvas());

    EXPECT_EQ(m_layers->ZoneBox("uno"), AjenaUnoBox);
    EXPECT_EQ(m_layers->ZoneBox("dos"), std::nullopt);
    EXPECT_FALSE(Drawn(0).empty());
    EXPECT_TRUE(Drawn(1).empty());
}

TEST_F(DocumentLayersTest, ADocumentThatDoesNotOpenIsTheError)
{
    UseSkin(std::string(Gui::Season1Skin));
    constexpr std::array<std::string_view, 2> missing{"capa-uno", "no-existe"};

    const auto layers = DocumentLayers::Open(*m_host, m_model, missing);

    ASSERT_FALSE(layers.HasValue());
    EXPECT_NE(layers.Error().find("no-existe"), std::string::npos) << layers.Error();
    EXPECT_TRUE(m_host->OpenFiles().empty());
}

// capa-uno.rml's `uno` is 20 × 20 dp at (10, 10): reference units in a Reference window, and pixels of the canvas's
// area in an AreaPixels one, where the mouse's pixel on a grown canvas is divided by the magnification and nothing
// else.
TEST_F(DocumentLayersTest, LayersOpenInTheirUnits)
{
    constexpr Core::PixelSize FullHd{1920, 1080};
    UseSkin(std::string(Gui::Season1Skin));
    m_host->Resize(FullHd);
    const Render::CanvasTransform scene = Render::ScreenLayout::For(FullHd).Grown(Render::Canvas::Scene);
    ASSERT_GT(scene.magnification, 1.0f);
    // The screen pixel of area pixel 20 on the row of area pixel 20.
    const glm::vec2 pixel{std::ceil(20.0f * scene.magnification) + static_cast<float>(scene.offsetX),
                          std::ceil(20.0f * scene.magnification) + static_cast<float>(scene.offsetY)};
    ASSERT_EQ(std::floor((pixel.x - static_cast<float>(scene.offsetX)) / scene.magnification), 20.0f);

    auto inPixels = DocumentLayers::Open(*m_host, m_model, Documents, Gui::GuiUnits::AreaPixels);
    ASSERT_TRUE(inPixels.HasValue()) << inPixels.Error();
    inPixels.Value()->Show(0, scene);
    EXPECT_EQ(inPixels.Value()->ZoneBox("uno"), UnoBox);
    static_cast<void>(m_host->MouseMove(pixel));
    EXPECT_TRUE(inPixels.Value()->InZone("uno"));
    inPixels.Value().reset();

    auto inReference = DocumentLayers::Open(*m_host, m_model, Documents);
    ASSERT_TRUE(inReference.HasValue()) << inReference.Error();
    inReference.Value()->Show(0, scene);
    EXPECT_EQ(inReference.Value()->ZoneBox("uno"), UnoBox);
    // The same pixel is reference unit 9.4 of that canvas, left of the zone.
    static_cast<void>(m_host->MouseMove(pixel));
    EXPECT_FALSE(inReference.Value()->InZone("uno"));
}

TEST_F(DocumentLayersTest, ClosingTheLayersLeavesNoWindowOpen)
{
    UseSkin(std::string(Gui::Season1Skin));
    OpenLayers();
    ASSERT_EQ(m_host->OpenFiles().size(), 2u);

    m_layers.reset();

    EXPECT_TRUE(m_host->OpenFiles().empty());
}
} // namespace
} // namespace Client::GameGui
