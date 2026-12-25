#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/GridNumbersWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/SkinDocuments.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The numbers of the shop family's grids drawn by season1's document are the ported numbers, pixel for pixel (the
// spec's "0 pixels of difference"): each state's recorded quads (data/shop/grids/quads.txt, as the batch held them) go
// through SpriteBatch on one frame, the document through the GUI on another, over a black world, on OpenGL and on SDL
// GPU, at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

std::filesystem::path PortedData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / "grids" / "quads.txt";
}

Render::Color ColorOf(const std::array<std::uint32_t, 4>& bits)
{
    return Render::Color{.red = std::bit_cast<float>(bits[0]),
                         .green = std::bit_cast<float>(bits[1]),
                         .blue = std::bit_cast<float>(bits[2]),
                         .alpha = std::bit_cast<float>(bits[3])};
}

Render::QuadCorner CornerOf(const DrawnVertex& vertex)
{
    return Render::QuadCorner{.x = std::bit_cast<float>(vertex.bits[0]),
                              .y = std::bit_cast<float>(vertex.bits[1]),
                              .u = std::bit_cast<float>(vertex.bits[2]),
                              .v = std::bit_cast<float>(vertex.bits[3])};
}

void SetBlend(Render::SpriteBatch& sprites, Render::GuiBlend blend)
{
    switch (blend)
    {
    case Render::GuiBlend::AlphaNoTest:
        sprites.SetBlendWithoutAlphaTest();
        return;
    case Render::GuiBlend::Opaque:
        sprites.SetBlend(Render::BlendMode::Opaque);
        return;
    case Render::GuiBlend::Additive:
        sprites.SetBlend(Render::BlendMode::Additive);
        return;
    case Render::GuiBlend::Alpha:
        sprites.SetBlend(Render::BlendMode::Alpha);
        return;
    case Render::GuiBlend::Premultiplied:
        ADD_FAILURE() << "the ported 2D has no premultiplied blend";
        return;
    }
}

class GridNumberPixelsTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, InventoryArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : ReadRecordedCases(PortedData()))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // The recorded quads of a state, on `sprites`. The numbers are art: there is no text.
    void DrawPorted(Render::SpriteBatch& sprites, const RecordedCase& ported) const
    {
        const std::vector<DrawnVertex>& vertices = ported.vertices;
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            SetBlend(sprites, quad.blend);
            const Render::Color color = ColorOf(quad.color);
            sprites.Append({CornerOf(vertices[first]), CornerOf(vertices[first + 1]), CornerOf(vertices[first + 2]),
                            CornerOf(vertices[first + 5])},
                           {color, color, color, color}, SlotOf(quad.texture));
        }
    }

    std::optional<Render::TextureSlot> SlotOf(const std::string& name) const
    {
        if (name.empty())
            return std::nullopt;
        const std::optional<std::uint16_t> art = m_art->SlotOfFile(name);
        EXPECT_TRUE(art.has_value()) << name;
        return Render::TextureSlot{art.value_or(0)};
    }

    // Both backends draw the ported quads and the document, and each draws the two alike: not a pixel apart.
    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<GameGui::GridNumbersWindows>();
        ASSERT_NE(windows, nullptr);
        for (const PieceState& state : GridStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ExpectTheSameFrames(targets, documents, *windows, screen, state);
        }
        targets.Close();
    }

    void ExpectTheSameFrames(ParityTargets& targets, SkinDocuments& documents, GameGui::GridNumbersWindows& windows,
                             Core::PixelSize screen, const PieceState& state)
    {
        const auto ported = m_ported.find(std::format("{}x{} {}", screen.width, screen.height, state.name));
        ASSERT_NE(ported, m_ported.end());
        ShopScene scene(m_data, screen);
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        windows.Show(DrawThePiece(scene, state).numbers, right);
        documents.list.ClearCommands();
        windows.Draw(right, documents.list);
        const std::vector<GuiPiece> pieces = PiecesOf(documents.list);
        ASSERT_TRUE(targets.Load(UploadedTo(documents.store)).HasValue());

        const ParityPictures drawnPorted =
            targets.Draw([&](Render::Frame::SceneCanvas& canvas) { DrawPorted(canvas.sprites, ported->second); });
        const ParityPictures drawn =
            targets.Draw([&pieces](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(pieces, canvas); });
        if (!ported->second.vertices.empty())
        {
            // The numbers are on both pictures: a black one would be "identical" too.
            EXPECT_NE(std::ranges::count(drawnPorted.openGl, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.openGl.size()));
            EXPECT_NE(std::ranges::count(drawnPorted.sdlGpu, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.sdlGpu.size()));
        }
        EXPECT_EQ(ComparePictures(drawn.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(drawn.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    TemporaryFolder m_folder{"grid-number-pixels"};
    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

TEST_F(GridNumberPixelsTest, TheDocumentDrawsTheNumbersOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga);
}

TEST_F(GridNumberPixelsTest, TheDocumentDrawsTheNumbersOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd);
}
} // namespace
} // namespace Client::Tests
