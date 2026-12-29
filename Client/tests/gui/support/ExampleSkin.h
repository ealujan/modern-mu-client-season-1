#pragma once

#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "gui/support/ExampleArt.h"
#include "support/GuiPieces.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What the tests of the example skin's windows share: the rectangles they compare, the meshes a document drew and the
// check that a window reads only the example's files.
namespace Client::GameGui
{
// A rectangle in a canvas's reference units.
struct Box
{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    [[nodiscard]] float Width() const
    {
        return right - left;
    }
    [[nodiscard]] float Height() const
    {
        return bottom - top;
    }
};

inline void PrintTo(const Box& box, std::ostream* out)
{
    *out << std::format("({:.2f}, {:.2f}) to ({:.2f}, {:.2f})", box.left, box.top, box.right, box.bottom);
}

// Every edge at most `margin` from the other's.
inline bool AreNear(const Box& box, const Box& other, float margin)
{
    return std::abs(box.left - other.left) <= margin && std::abs(box.top - other.top) <= margin &&
           std::abs(box.right - other.right) <= margin && std::abs(box.bottom - other.bottom) <= margin;
}

inline bool IsInside(const Box& box, const Box& outer, float margin)
{
    return box.left >= outer.left - margin && box.top >= outer.top - margin && box.right <= outer.right + margin &&
           box.bottom <= outer.bottom + margin;
}

inline bool Overlap(const Box& box, const Box& other)
{
    return box.left < other.right && other.left < box.right && box.top < other.bottom && other.top < box.bottom;
}

inline Box Cut(const Box& box, const Box& to)
{
    return {std::max(box.left, to.left), std::max(box.top, to.top), std::min(box.right, to.right),
            std::min(box.bottom, to.bottom)};
}

inline bool IsEmpty(const Box& box)
{
    return box.Width() <= 0.0f || box.Height() <= 0.0f;
}

// Half a screen pixel in the canvas's units: what a letter or a border may be off, which fall on whole pixels.
inline float HalfAPixelOn(const Render::CanvasTransform& canvas)
{
    return 0.5f * (canvas.ToReference({1.0f, 0.0f}).x - canvas.ToReference({0.0f, 0.0f}).x);
}

enum class PieceKind : std::uint8_t
{
    Flat, // no texture
    Art,
    Letters,
};

// One mesh a document drew.
struct DrawnPiece
{
    PieceKind kind = PieceKind::Flat;
    // The file of season1's art, where a test tells them apart.
    std::string art{};
    std::optional<Render::TextureSlot> texture{};
    Box box{};
    // `box` as its scissor leaves it.
    Box seen{};
    // The first vertex's.
    glm::vec4 color{0.0f};
    // Of letters, how many.
    std::size_t glyphs = 0;
};

// Where `drawn` is on `canvas`, from `corner`: its box, what its scissor leaves, its texture and its color. The test
// says its kind. `drawn` has vertices.
inline DrawnPiece PieceOn(const Tests::GuiPiece& drawn, const Render::CanvasTransform& canvas, Core::PixelSize screen,
                          glm::vec2 corner = {})
{
    constexpr std::size_t GlyphVertices = 4;
    const float down = Render::UsesSpriteSpace(drawn.command.blend) ? static_cast<float>(screen.height) : 0.0f;
    glm::vec2 least{1.0e9f};
    glm::vec2 most{-1.0e9f};
    for (const Render::GuiVertex& vertex : drawn.vertices)
    {
        const glm::vec2 at = vertex.position + drawn.command.translation + glm::vec2(0.0f, down);
        least = glm::min(least, at);
        most = glm::max(most, at);
    }
    const auto boxOf = [&canvas, corner](glm::vec2 from, glm::vec2 to)
    {
        const glm::vec2 first = canvas.ToReference(from) - corner;
        const glm::vec2 last = canvas.ToReference(to) - corner;
        return Box{first.x, first.y, last.x, last.y};
    };
    DrawnPiece piece{.texture = drawn.command.texture,
                     .box = boxOf(least, most),
                     .color = drawn.vertices.front().color,
                     .glyphs = drawn.vertices.size() / GlyphVertices};
    piece.seen = piece.box;
    if (const auto& scissor = drawn.command.scissor)
    {
        const glm::vec2 from(static_cast<float>(scissor->x), static_cast<float>(scissor->y));
        const glm::vec2 size(static_cast<float>(scissor->width), static_cast<float>(scissor->height));
        piece.seen = Cut(piece.box, boxOf(from, from + size));
    }
    return piece;
}

// Each of `documents` is open from the example's file, and reads no file and draws no art but the example's and
// `gameArt`, a file of the game's or a folder of them.
inline void ExpectTheExamplesOwnFiles(const Gui::GuiHost& host, std::span<const std::string_view> documents,
                                      std::string_view gameArt = {})
{
    const std::vector<Gui::GuiWindowFiles> windows = host.OpenFiles();
    for (const std::string_view name : documents)
    {
        SCOPED_TRACE(name);
        const std::string path = std::format("skins/{}/{}.rml", Example, name);
        const auto window =
            std::ranges::find_if(windows, [&path](const Gui::GuiWindowFiles& files)
                                 { return std::ranges::find(files.skinFiles, path) != files.skinFiles.end(); });
        ASSERT_NE(window, windows.end());
        EXPECT_FALSE(window->fellBack);
        const auto isTheExamples = [](const std::string& file) { return file.starts_with("skins/ejemplo/"); };
        EXPECT_TRUE(std::ranges::all_of(window->skinFiles, isTheExamples));
        EXPECT_TRUE(
            std::ranges::all_of(window->art, [&isTheExamples, gameArt](const std::string& file)
                                { return isTheExamples(file) || (!gameArt.empty() && file.starts_with(gameArt)); }));
    }
}
} // namespace Client::GameGui
