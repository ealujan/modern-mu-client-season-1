#include "Combat/DamageNumberDrawing.h"
#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelVertex.h"
#include "support/DamageDocuments.h"
#include "support/DamageScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <glm/ext/vector_int4.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

// season1's damage numbers against the recorded ones (over the world Task 9): each glyph of the view is drawn as its
// rectangle of the atlas, with its color, as the ported quad read it.
namespace Client::Tests
{
namespace
{
class Season1DamageTest : public GoldenDataTest
{
};

std::uint32_t Bits(float value)
{
    return std::bit_cast<std::uint32_t>(value);
}

// The atlas's corners a recorded quad reads, in the batch's fan order: left-top, left-bottom, right-bottom, right-top.
void ExpectTheGlyph(const std::vector<DrawnVertex>& drawn, std::size_t first, const DamageQuad& quad,
                    const Combat::DamageGlyphView& glyph, int screenHeight, const std::string& name)
{
    const Render::ModelVertex& leftBottom = quad[0];
    const Render::ModelVertex& rightTop = quad[2];
    const float top = static_cast<float>(screenHeight) - glyph.top;
    // The two triangles of the fan: left-top, left-bottom, right-bottom; left-top, right-bottom, right-top.
    constexpr std::array<std::pair<bool, bool>, 6> Corners{
        {{true, true}, {true, false}, {false, false}, {true, true}, {false, false}, {false, true}}};
    for (std::size_t corner = 0; corner < Corners.size(); ++corner)
    {
        SCOPED_TRACE(std::format("corner {}", corner));
        const auto [isLeft, isTop] = Corners[corner];
        const DrawnVertex& vertex = drawn[first + corner];
        EXPECT_EQ(std::bit_cast<float>(vertex.bits[0]), isLeft ? glyph.left : glyph.left + glyph.width) << name;
        EXPECT_NEAR(std::bit_cast<float>(vertex.bits[1]), isTop ? top : top - glyph.height, 0.001f) << name;
        EXPECT_EQ(vertex.bits[2], Bits(isLeft ? leftBottom.uv.x : rightTop.uv.x)) << name;
        EXPECT_EQ(vertex.bits[3], Bits(isTop ? rightTop.uv.y : leftBottom.uv.y)) << name;
        EXPECT_EQ(vertex.color, (std::array{Bits(glyph.tint.red), Bits(glyph.tint.green), Bits(glyph.tint.blue),
                                            Bits(glyph.tint.alpha)}))
            << name;
        EXPECT_EQ(vertex.blend, Render::GuiBlend::Alpha) << name;
        EXPECT_NE(vertex.texture.find("FontTest"), std::string::npos) << name << ": " << vertex.texture;
    }
}

class Season1DamageScreenTest : public Season1DamageTest, public ::testing::WithParamInterface<Core::PixelSize>
{
};

TEST_P(Season1DamageScreenTest, EachGlyphIsItsRectangleOfTheAtlas)
{
    const Core::PixelSize screen = GetParam();
    DamageDocuments documents(screen);
    ASSERT_NE(documents.window, nullptr);
    std::size_t glyphs = 0;
    for (const DamageRecord& record : ReadDamageRecords())
    {
        if (record.screen != screen)
            continue;
        SCOPED_TRACE(record.name);
        const Combat::DamageView view = ViewOfTheRecord(record);
        const std::vector<DamageQuad> quads = QuadsTheCardDraws(record);
        const std::vector<DrawnVertex> drawn = documents.Draw(view, record.input.pass.viewport);
        ASSERT_EQ(view.glyphs.size(), quads.size());
        ASSERT_EQ(drawn.size(), view.glyphs.size() * 6);
        for (std::size_t at = 0; at < quads.size(); ++at)
            ExpectTheGlyph(drawn, at * 6, quads[at], view.glyphs[at], screen.height, record.name);
        glyphs += quads.size();
    }
    EXPECT_GT(glyphs, 0u);
    ExpectNoWarning(documents.skinned.sink);
}

TEST_P(Season1DamageScreenTest, AnEmptyViewDrawsNothing)
{
    const Core::PixelSize screen = GetParam();
    DamageDocuments documents(screen);
    ASSERT_NE(documents.window, nullptr);
    const glm::ivec4 whole{0, 0, screen.width, screen.height};
    EXPECT_TRUE(documents.Draw({}, whole).empty());
    // A list that shrinks to nothing draws nothing again.
    Combat::DamageView one;
    one.glyphs.push_back({.left = 10, .top = 10, .width = 16, .height = 16, .digit = 3, .tint = {1, 1, 1, 1}});
    EXPECT_EQ(documents.Draw(one, whole).size(), 6u);
    EXPECT_TRUE(documents.Draw({}, whole).empty());
}

TEST_P(Season1DamageScreenTest, TheGlyphsAreCutToTheWorldsViewport)
{
    const Core::PixelSize screen = GetParam();
    DamageDocuments documents(screen);
    ASSERT_NE(documents.window, nullptr);
    Combat::DamageView one;
    one.glyphs.push_back({.left = 10, .top = 10, .width = 16, .height = 16, .digit = 3, .tint = {1, 1, 1, 1}});
    // GL's viewport: 32 rows are left out at the top.
    documents.Show(one, {0, 0, screen.width, screen.height - 32});
    ASSERT_EQ(documents.skinned.list.Commands().size(), 1u);
    EXPECT_EQ(documents.skinned.list.Commands()[0].scissor,
              (Render::GuiScissor{.x = 0, .y = 32, .width = screen.width, .height = screen.height - 32}));
}

INSTANTIATE_TEST_SUITE_P(Screens, Season1DamageScreenTest,
                         ::testing::Values(DamageScreens[0], DamageScreens[1], CappedViewportScreen),
                         [](const auto& screen) { return std::format("At{}", screen.param.width); });
} // namespace
} // namespace Client::Tests
