#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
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
#include "support/FriendDocuments.h"
#include "support/FriendScenes.h"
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

// The old windows (friends, chats, letters, the window list and the bar's friends icons) drawn by season1's documents
// are the ported windows, pixel for pixel (the spec's "0 pixels of difference"): each recorded state's quads
// (data/friends/quads.txt, as the batch held them) go through SpriteBatch on one frame, the documents (walked as the
// stage walks them) through the GUI on another,
// over a black world, on OpenGL and on SDL GPU, at both sizes. The vertex checks of test_season1_guild cannot see it
// when the GUI places or colors the same vertices a hair apart: a letter's column on a texel's edge, a color a level
// off.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
std::filesystem::path PortedData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "friends" / "quads.txt";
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

class FriendPixelsTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, FriendArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : ReadRecordedCases(PortedData()))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // The recorded quads, on `sprites`; each text in the slot `texts` has for its name.
    void DrawPorted(Render::SpriteBatch& sprites, const std::vector<DrawnVertex>& vertices,
                    const std::map<std::string, Render::TextureSlot>& texts) const
    {
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            SetBlend(sprites, quad.blend);
            const Render::Color color = ColorOf(quad.color);
            sprites.Append({CornerOf(vertices[first]), CornerOf(vertices[first + 1]), CornerOf(vertices[first + 2]),
                            CornerOf(vertices[first + 5])},
                           {color, color, color, color}, SlotOf(quad.texture, texts));
        }
    }

    std::optional<Render::TextureSlot> SlotOf(const std::string& name,
                                              const std::map<std::string, Render::TextureSlot>& texts) const
    {
        if (name.empty())
            return std::nullopt;
        const auto text = texts.find(name);
        if (text != texts.end())
            return text->second;
        // A mark or a color's square the game painted: "painted <slot> <pixels>", in the slot it was painted in.
        if (name.starts_with("painted "))
            return Render::TextureSlot{static_cast<std::uint16_t>(std::stoi(name.substr(8)))};
        const std::optional<std::uint16_t> art = m_art->SlotOfFile(name);
        EXPECT_TRUE(art.has_value()) << name;
        return Render::TextureSlot{art.value_or(0)};
    }

    // Both backends draw the ported quads and the documents, and each draws the two alike: not a pixel apart.
    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        std::size_t compared = 0;
        for (const FriendCase& state : FriendStates())
        {
            SCOPED_TRACE(std::format("{} {} at {}", state.name, PieceName(state.piece), screen.width));
            FriendScene scene(m_data, screen);
            state.setUp(scene);
            FriendDocuments documents(screen);
            ASSERT_TRUE(documents.Opened());
            std::vector<GuiPiece> pieces;
            std::vector<DrawnVertex> ported;
            if (state.piece == FriendPiece::Icons)
            {
                documents.DrawTheIcons(scene, *m_art, state.frames);
                pieces = PiecesOf(documents.documents.list);
                ported = RecordedVertices(screen, std::format("{} icons", state.name));
            }
            else
            {
                documents.pieces = &pieces;
                const FriendDocuments::Drawn drawn = documents.DrawTheWindows(scene, *m_art);
                ported = RecordedVertices(screen, std::format("{} windows", state.name), drawn.cuts.size() + 1);
            }
            if (HasFatalFailure())
                return;
            ExpectTheSameFrames(targets, documents.documents, screen, pieces, ported);
            ++compared;
        }
        EXPECT_GT(compared, 0U);
        targets.Close();
    }

    // The recorded vertices of a state: its one case, or its parts one after the other.
    std::vector<DrawnVertex> RecordedVertices(Core::PixelSize screen, const std::string& name, std::size_t parts = 1)
    {
        std::vector<DrawnVertex> vertices;
        for (std::size_t part = 0; part < parts; ++part)
        {
            const auto found = m_ported.find(std::format("{}x{} {}", screen.width, screen.height,
                                                         parts == 1 ? name : std::format("{} part {}", name, part)));
            EXPECT_NE(found, m_ported.end()) << name;
            if (found != m_ported.end())
                vertices.insert(vertices.end(), found->second.vertices.begin(), found->second.vertices.end());
        }
        return vertices;
    }

    void ExpectTheSameFrames(ParityTargets& targets, SkinDocuments& documents, Core::PixelSize /*screen*/,
                             const std::vector<GuiPiece>& pieces, const std::vector<DrawnVertex>& vertices)
    {
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        KeepTheTexts(documents, pieces, texts, textures);
        for (Data::Textures::LoadedTexture& texture : UploadedTo(documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(textures).HasValue());

        const ParityPictures drawnPorted =
            targets.Draw([&](Render::Frame::SceneCanvas& canvas) { DrawPorted(canvas.sprites, vertices, texts); });
        const ParityPictures drawn =
            targets.Draw([&pieces](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(pieces, canvas); });
        if (!vertices.empty())
        {
            // The piece is on both pictures: a black one would be "identical" too.
            EXPECT_NE(std::ranges::count(drawnPorted.openGl, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.openGl.size()));
            EXPECT_NE(std::ranges::count(drawnPorted.sdlGpu, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.sdlGpu.size()));
        }
        EXPECT_EQ(ComparePictures(drawn.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(drawn.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    // The texts the layer drew, each as a texture of the ported side under its name, in the game's text slots.
    void KeepTheTexts(const SkinDocuments& documents, const std::vector<GuiPiece>& pieces,
                      std::map<std::string, Render::TextureSlot>& texts,
                      std::vector<Data::Textures::LoadedTexture>& textures) const
    {
        for (const GuiPiece& piece : pieces)
        {
            const Render::GuiDrawCommand& command = piece.command;
            if (!command.texture.has_value() || !IsGuiText(*command.texture))
                continue;
            const std::string name = TextNamed(documents.store, *command.texture);
            if (texts.contains(name))
                continue;
            Data::Textures::LoadedTexture text = *documents.store.Find(*command.texture);
            const Render::TextureSlot slot{
                static_cast<std::uint16_t>(Render::FirstTextTextureSlot.value + texts.size())};
            text.slot = slot.value;
            texts.emplace(name, slot);
            textures.push_back(std::move(text));
        }
    }

    TemporaryFolder m_folder{"friend-pixels"};
    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

TEST_F(FriendPixelsTest, TheDocumentsDrawTheOldWindowsOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga);
}

TEST_F(FriendPixelsTest, TheDocumentsDrawTheOldWindowsOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd);
}
} // namespace
} // namespace Client::Tests
