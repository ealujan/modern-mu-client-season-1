#pragma once

#include "Data/Textures/TextureSet.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

// A recording's ported quads drawn again through a sprite batch, to compare their pixels with the documents' (chat
// Tasks 9 and 11).
namespace Client::Tests
{
inline Render::Color ColorOf(const std::array<std::uint32_t, 4>& bits)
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

inline void SetPortedBlend(Render::SpriteBatch& sprites, Render::GuiBlend blend)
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

inline std::optional<Render::TextureSlot> PortedSlotOf(const std::string& name,
                                                       const std::map<std::string, Render::TextureSlot>& texts,
                                                       const BarArt& art)
    {
        if (name.empty())
            return std::nullopt;
        const auto text = texts.find(name);
        if (text != texts.end())
            return text->second;
        const std::optional<std::uint16_t> file = art.SlotOfFile(name);
        EXPECT_TRUE(file.has_value()) << name;
        return Render::TextureSlot{file.value_or(0)};
    }

// A recorded case's quads, on `sprites`; each text in the slot `texts` has for its name.
inline void DrawPortedQuads(Render::SpriteBatch& sprites, const RecordedCase& ported,
                            const std::map<std::string, Render::TextureSlot>& texts, const BarArt& art)
    {
        const std::vector<DrawnVertex>& vertices = ported.vertices;
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            SetPortedBlend(sprites, quad.blend);
            const Render::Color color = ColorOf(quad.color);
            sprites.Append({CornerOf(vertices[first]), CornerOf(vertices[first + 1]), CornerOf(vertices[first + 2]),
                            CornerOf(vertices[first + 5])},
                           {color, color, color, color}, PortedSlotOf(quad.texture, texts, art));
        }
    }

// The texts the documents drew, each as a texture of the ported side under its name, in the game's text slots.
inline void KeepTheTexts(const SkinDocuments& documents, const std::vector<GuiPiece>& pieces,
                         std::map<std::string, Render::TextureSlot>& texts,
                         std::vector<Data::Textures::LoadedTexture>& textures)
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
} // namespace Client::Tests
