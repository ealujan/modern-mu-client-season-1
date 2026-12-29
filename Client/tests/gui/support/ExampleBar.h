#pragma once

#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/SkinWindows.h"
#include "support/GuiPieces.h"
#include "support/RecordingSink.h"
#include "support/SkinDocuments.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

// What the example skin's bar draws, piece by piece, for its tests.
namespace Client::GameGui
{
// Where a piece of the bar was drawn, its place in the draw order and, of an art, the UVs it takes.
struct SkinPiece
{
    std::size_t order = 0;
    Box box;
    // `box` as its scissor leaves it.
    Box seen;
    glm::vec2 from{0.0f};
    glm::vec2 to{0.0f};
    // The first vertex's tint.
    glm::vec4 color{0.0f};
};

// The pieces of `documents`' list drawn with a texture that `matches`, in draw order.
inline std::vector<SkinPiece> PiecesWith(const Tests::SkinDocuments& documents,
                                         const std::function<bool(const Data::Textures::LoadedTexture&)>& matches,
                                         Core::PixelSize screen = {1024, 768})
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
                       .seen = placed.seen,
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

inline std::vector<SkinPiece> PiecesOfTheSkins(const Tests::SkinDocuments& documents, std::string_view file,
                                               Core::PixelSize screen = {1024, 768})
{
    const auto png = ExampleArtOf(ExampleRoot() / file);
    if (!png)
        return {};
    return PiecesWith(
        documents, [&png](const Data::Textures::LoadedTexture& texture) { return IsThePicture(texture.texture, *png); },
        screen);
}

// RmlUi and the interface have warned of nothing.
inline void ExpectNoProblem(const Tests::RecordingSink& sink)
{
    for (std::size_t line = 0; line < sink.lines.size(); ++line)
        EXPECT_FALSE(IsProblem(sink.levels[line])) << sink.lines[line];
}
} // namespace Client::GameGui
