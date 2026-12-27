#pragma once

#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/SkinDocuments.h"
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
#include <span>
#include <string>
#include <utility>
#include <vector>

// The pixel check of a family's documents against its ported drawing (character Tasks 7 and 8).
namespace Client::Tests
{
inline Render::Color ColorOfBits(const std::array<std::uint32_t, 4>& bits)
{
    return Render::Color{.red = std::bit_cast<float>(bits[0]),
                         .green = std::bit_cast<float>(bits[1]),
                         .blue = std::bit_cast<float>(bits[2]),
                         .alpha = std::bit_cast<float>(bits[3])};
}

inline Render::QuadCorner CornerOf(const DrawnVertex& vertex)
{
    return Render::QuadCorner{.x = std::bit_cast<float>(vertex.bits[0]),
                              .y = std::bit_cast<float>(vertex.bits[1]),
                              .u = std::bit_cast<float>(vertex.bits[2]),
                              .v = std::bit_cast<float>(vertex.bits[3])};
}

inline void SetBlend(Render::SpriteBatch& sprites, Render::GuiBlend blend)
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

// A case that draws nothing: without quads, or with every one under the alpha test (GL_GREATER 0.25, 0x620a00), as the
// map banner's first step at 0.215.
inline bool PassesNoTexel(const RecordedCase& recorded)
{
    return std::ranges::all_of(
        recorded.vertices, [](const DrawnVertex& vertex)
        { return vertex.blend == Render::GuiBlend::Alpha && ColorOfBits(vertex.color).alpha <= 0.25f; });
}

// The quads of a family's ported windows (data/<family>/quads.txt, as the batch held them) go through SpriteBatch on
// one frame and its documents through the GUI on another, over a black world, on OpenGL and on SDL GPU: the two alike.
class PortedPixelsTest : public GoldenDataTest
{
protected:
    // The recording in `folder` (a family's data, named by the test: a header has no data folder) and the art its
    // documents draw.
    void Load(const std::filesystem::path& folder, std::span<const std::uint16_t> artSlots)
    {
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, artSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : ReadRecordedCases(folder / "quads.txt"))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // The recorded quads of the case `key`, on `sprites`; each text in the slot `texts` has for its name.
    void DrawPorted(Render::SpriteBatch& sprites, const RecordedCase& ported,
                    const std::map<std::string, Render::TextureSlot>& texts) const
    {
        const std::vector<DrawnVertex>& vertices = ported.vertices;
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            SetBlend(sprites, quad.blend);
            const Render::Color color = ColorOfBits(quad.color);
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
        const auto painted = m_painted.find(name);
        if (painted != m_painted.end())
            return painted->second;
        const std::optional<std::uint16_t> art = m_art->SlotOfFile(name);
        EXPECT_TRUE(art.has_value()) << name;
        return Render::TextureSlot{art.value_or(0)};
    }

    // The documents draw `key` (they show and draw into `documents.list` when `show` runs), and the recorded quads of
    // the case are drawn: not a pixel apart, and something is drawn.
    void ExpectTheSameFrames(ParityTargets& targets, SkinDocuments& documents, const std::string& key,
                             const std::function<void()>& show)
    {
        const auto ported = m_ported.find(key);
        ASSERT_NE(ported, m_ported.end()) << key;
        documents.list.ClearCommands();
        show();
        const std::vector<GuiPiece> pieces = PiecesOf(documents.list);
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        KeepTheTexts(documents, texts, textures);
        for (Data::Textures::LoadedTexture& texture : UploadedTo(documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(textures).HasValue());

        const ParityPictures drawnPorted = targets.Draw([&](Render::Frame::SceneCanvas& canvas)
                                                        { DrawPorted(canvas.sprites, ported->second, texts); });
        const ParityPictures drawn =
            targets.Draw([&pieces](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(pieces, canvas); });
        // A recorded case with quads is on both pictures: a black one would be "identical" too.
        if (!PassesNoTexel(ported->second))
        {
            EXPECT_NE(std::ranges::count(drawnPorted.openGl, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.openGl.size()));
            EXPECT_NE(std::ranges::count(drawnPorted.sdlGpu, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.sdlGpu.size()));
        }
        EXPECT_EQ(ComparePictures(drawn.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(drawn.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    // The texts the layer drew, each as a texture of the ported side under its name, in the game's text slots.
    void KeepTheTexts(const SkinDocuments& documents, std::map<std::string, Render::TextureSlot>& texts,
                      std::vector<Data::Textures::LoadedTexture>& textures) const
    {
        for (const Render::GuiDrawCommand& command : documents.list.Commands())
        {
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

    TemporaryFolder m_folder{"ported-pixels"};
    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
    // What the game painted itself (a guild's mark): the slot the documents' textures have it in, by its recorded name.
    std::map<std::string, Render::TextureSlot> m_painted;
};

} // namespace Client::Tests
