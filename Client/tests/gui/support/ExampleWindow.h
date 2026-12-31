#pragma once

#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "support/GuiPieces.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// What the tests of the example skin's party, commands and guild share: what a document drew, told apart in art, texts
// and squares of one color, and the checks on its places and its texts.
namespace Client::GameGui
{
// How far an edge may be from where the document has it: a letter and a border fall on whole pixels, and at 1024x768
// half a pixel is a third of a unit.
inline constexpr float HalfAPixel = 0.35f;

// The box of `layout`, a place from its window's corner.
inline Box BoxOf(const Kernel::LayoutBox& layout)
{
    const auto left = static_cast<float>(layout.left);
    const auto top = static_cast<float>(layout.top);
    return {left, top, left + static_cast<float>(layout.width), top + static_cast<float>(layout.height)};
}

// `place`, a zone's, in the units of the drawn boxes.
inline Box BoxOf(const Ui::Rect& place, const Render::CanvasTransform& canvas)
{
    const auto onScreen = [&canvas](int x, int y)
    {
        return canvas.ToReference(glm::vec2(static_cast<float>(canvas.offsetX), static_cast<float>(canvas.offsetY)) +
                                  glm::vec2(static_cast<float>(x), static_cast<float>(y)) * canvas.magnification);
    };
    const glm::vec2 first = onScreen(place.x, place.y);
    const glm::vec2 last = onScreen(place.x + place.width, place.y + place.height);
    return {first.x, first.y, last.x, last.y};
}

inline glm::vec2 MiddleOf(const Box& box)
{
    return {(box.left + box.right) / 2.0f, (box.top + box.bottom) / 2.0f};
}

// An art's middle is its zone's.
inline bool IsCentredOn(const Box& art, const Box& zone)
{
    constexpr float Near = 1.0f;
    const glm::vec2 one = MiddleOf(art);
    const glm::vec2 other = MiddleOf(zone);
    return std::abs(one.x - other.x) < Near && std::abs(one.y - other.y) < Near;
}

// What a document drew, in its order, from a corner.
struct DrawnWindow
{
    std::vector<DrawnPiece> art;
    std::vector<DrawnPiece> texts;
    std::vector<DrawnPiece> flats;
};

// What `pieces` have, drawn on a screen of `screen` with the textures that `textureOf` gives. A piece with a texture is
// `art`'s, one of the slots from `firstGameSlot` (the game's own paintings) or a text.
template <typename TextureOf>
DrawnWindow ReadThePieces(std::span<const Tests::GuiPiece> pieces, const TextureOf& textureOf,
                          const Render::CanvasTransform& canvas, Core::PixelSize screen, glm::vec2 corner,
                          std::span<const Data::Textures::Texture> art, std::uint16_t firstGameSlot = 0,
                          std::uint16_t endOfGameSlots = 0)
{
    DrawnWindow window;
    for (const Tests::GuiPiece& drawn : pieces)
    {
        if (drawn.vertices.empty())
            continue;
        DrawnPiece piece = PieceOn(drawn, canvas, screen, corner);
        if (!drawn.command.texture.has_value())
        {
            window.flats.push_back(std::move(piece));
            continue;
        }
        const std::uint16_t slot = drawn.command.texture->value;
        const auto texture = textureOf(*drawn.command.texture);
        const bool isArt =
            (slot >= firstGameSlot && slot < endOfGameSlots) || !texture.has_value() || IsOneOf(art, texture->texture);
        piece.kind = isArt ? PieceKind::Art : PieceKind::Letters;
        (isArt ? window.art : window.texts).push_back(std::move(piece));
    }
    return window;
}

// What `documents`' list has.
inline DrawnWindow ReadTheList(Tests::SkinDocuments& documents, const Render::CanvasTransform& canvas, glm::vec2 corner,
                               std::span<const Data::Textures::Texture> art, std::uint16_t firstGameSlot = 0,
                               std::uint16_t endOfGameSlots = 0)
{
    const std::vector<Tests::GuiPiece> pieces = Tests::PiecesOf(documents.list);
    return ReadThePieces(
        pieces, [&documents](Render::TextureSlot slot) { return documents.store.Find(slot); }, canvas,
        documents.screenOf, corner, art, firstGameSlot, endOfGameSlots);
}

// The art drawn with its middle on `zone`'s, the last, which covers the others.
inline const DrawnPiece* ArtOn(const DrawnWindow& window, const Box& zone)
{
    const DrawnPiece* top = nullptr;
    for (const DrawnPiece& piece : window.art)
    {
        if (IsCentredOn(piece.box, zone))
            top = &piece;
    }
    return top;
}

// The texts whose middle is inside `box`.
inline std::vector<DrawnPiece> TextsIn(const DrawnWindow& window, const Box& box)
{
    std::vector<DrawnPiece> texts;
    std::ranges::copy_if(window.texts, std::back_inserter(texts),
                         [&box](const DrawnPiece& piece)
                         {
                             const glm::vec2 middle = MiddleOf(piece.box);
                             return middle.x >= box.left && middle.x <= box.right && middle.y >= box.top &&
                                    middle.y <= box.bottom;
                         });
    return texts;
}

// Each of `places` is inside `window` and over no other.
inline void ExpectApartInside(std::span<const Box> places, const Box& window)
{
    for (std::size_t one = 0; one < places.size(); ++one)
    {
        EXPECT_TRUE(IsInside(places[one], window, 0.0f)) << ::testing::PrintToString(places[one]);
        for (std::size_t other = one + 1; other < places.size(); ++other)
            EXPECT_FALSE(Overlap(places[one], places[other]))
                << ::testing::PrintToString(places[one]) << " and " << ::testing::PrintToString(places[other]);
    }
}

// No text of `drawn` is over another: for a window without labels over it and without glows, which are texts too.
inline void ExpectTextsApart(const DrawnWindow& drawn)
{
    for (std::size_t one = 0; one < drawn.texts.size(); ++one)
    {
        for (std::size_t other = one + 1; other < drawn.texts.size(); ++other)
            EXPECT_FALSE(Overlap(drawn.texts[one].seen, drawn.texts[other].seen))
                << ::testing::PrintToString(drawn.texts[one].seen) << " and "
                << ::testing::PrintToString(drawn.texts[other].seen);
    }
}

// Each text of `drawn` is inside `window` and as long as in `whole`, the same drawing without limits.
inline void ExpectWholeTexts(const DrawnWindow& drawn, const DrawnWindow& whole, const Box& window)
{
    ASSERT_EQ(drawn.texts.size(), whole.texts.size());
    for (std::size_t text = 0; text < drawn.texts.size(); ++text)
    {
        SCOPED_TRACE(std::format("text {} at {}", text, ::testing::PrintToString(drawn.texts[text].seen)));
        EXPECT_TRUE(IsInside(drawn.texts[text].seen, window, HalfAPixel));
        EXPECT_NEAR(drawn.texts[text].seen.right, whole.texts[text].box.right, HalfAPixel);
        EXPECT_NEAR(drawn.texts[text].seen.left, whole.texts[text].box.left, HalfAPixel);
    }
}

// A rule for the sheets of the example skin that cuts each text at its box where the box has a fixed height. The text
// goes to the box's top, for RmlUi does not cut what overflows a centred box.
inline constexpr std::string_view CutAtFixedBoxes = " .renglones { align-items: flex-start; overflow: hidden; }";

// No line of `drawn`, drawn with CutAtFixedBoxes, is out of its box.
inline void ExpectNoLineCut(const DrawnWindow& drawn)
{
    for (const DrawnPiece& text : drawn.texts)
    {
        SCOPED_TRACE(::testing::PrintToString(text.box));
        EXPECT_NEAR(text.seen.top, text.box.top, HalfAPixel);
        EXPECT_NEAR(text.seen.bottom, text.box.bottom, HalfAPixel);
    }
}

// The smallest art of `drawn` that has the middle of `text`: the button, the field or the panel it is written on.
inline const DrawnPiece* ArtUnder(const DrawnWindow& drawn, const DrawnPiece& text)
{
    const glm::vec2 middle = MiddleOf(text.box);
    const DrawnPiece* under = nullptr;
    for (const DrawnPiece& art : drawn.art)
    {
        const bool holds = middle.x >= art.box.left && middle.x <= art.box.right && middle.y >= art.box.top &&
                           middle.y <= art.box.bottom;
        const float size = art.box.Width() * art.box.Height();
        if (holds && (under == nullptr || size < under->box.Width() * under->box.Height()))
            under = &art;
    }
    return under;
}

// No text of `drawn` is cut, nor leaves the button, the field or the panel that it is written on.
inline void ExpectTextsInTheirBoxes(const DrawnWindow& drawn)
{
    for (const DrawnPiece& text : drawn.texts)
    {
        SCOPED_TRACE(::testing::PrintToString(text.box));
        EXPECT_TRUE(AreNear(text.seen, text.box, HalfAPixel)) << "seen " << ::testing::PrintToString(text.seen);
        const DrawnPiece* const under = ArtUnder(drawn, text);
        ASSERT_NE(under, nullptr);
        EXPECT_TRUE(IsInside(text.box, under->box, HalfAPixel)) << "in " << ::testing::PrintToString(under->box);
    }
}

// A rule for a skin's sheet that makes its texts 40 % longer: a letter is about half as wide as it is high.
inline constexpr std::string_view LongerTexts = "body { letter-spacing: 0.2em; }";
} // namespace Client::GameGui
