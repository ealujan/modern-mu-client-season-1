#include "Gui/GuiMerge.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

// A window's draws joined in as few commands as their order allows: what each pixel gets is what it got.
namespace Client::Gui
{
namespace
{
constexpr Render::TextureSlot Letters{100};
constexpr Render::TextureSlot Art{101};
constexpr float Side = 10.0f;

// A square of 10 pixels, by its number.
struct Square
{
    std::uint64_t number = 0;
    glm::vec2 at{};
    std::optional<Render::TextureSlot> texture{};
    std::optional<Render::GuiScissor> scissor{};
};

class GuiMergeTest : public ::testing::Test
{
protected:
    // A frame that draws `squares` in this order, joined.
    void DrawAFrame(std::initializer_list<Square> squares)
    {
        m_list.ClearCommands();
        m_merge.Begin();
        for (const Square& square : squares)
            Add(square);
        m_merge.DrawInto(m_list);
        m_merge.End();
    }

    void Add(const Square& square)
    {
        m_merge.Add({.geometry = square.number,
                     .vertices = m_vertices,
                     .indices = m_indices,
                     .least = {0.0f, 0.0f},
                     .most = {Side, Side},
                     .at = square.at,
                     .texture = square.texture,
                     .scissor = square.scissor});
    }

    // The left top corners of the squares that the command at `index` draws, in its order.
    [[nodiscard]] std::vector<glm::vec2> CornersOf(std::size_t index) const
    {
        const Render::GuiDrawCommand& command = m_list.Commands()[index];
        const auto vertices = m_list.Vertices(command.mesh);
        const auto indices = m_list.Indices(command.mesh);
        std::vector<glm::vec2> corners;
        for (std::size_t first = 0; first < indices.size(); first += m_indices.size())
            corners.push_back(vertices[indices[first]].position + command.translation);
        return corners;
    }

    const std::vector<Render::GuiVertex> m_vertices{{.position = {0.0f, 0.0f}, .uv = {0.0f, 0.0f}},
                                                    {.position = {Side, 0.0f}, .uv = {1.0f, 0.0f}},
                                                    {.position = {Side, Side}, .uv = {1.0f, 1.0f}},
                                                    {.position = {0.0f, Side}, .uv = {0.0f, 1.0f}}};
    const std::vector<std::uint32_t> m_indices{0, 1, 2, 0, 2, 3};
    // Before the merge, which releases its meshes from it.
    Render::GuiDrawList m_list;
    GuiMerge m_merge;
};

TEST_F(GuiMergeTest, PlatesAndTextsApartAreOneCommandEach)
{
    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}},
                {.number = 2, .at = {0.0f, 0.0f}, .texture = Letters},
                {.number = 3, .at = {50.0f, 5.0f}},
                {.number = 4, .at = {50.0f, 5.0f}, .texture = Letters}});

    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(m_list.Commands()[0].texture, std::nullopt);
    EXPECT_EQ(CornersOf(0), (std::vector<glm::vec2>{{0.0f, 0.0f}, {50.0f, 5.0f}}));
    EXPECT_EQ(m_list.Commands()[1].texture, Letters);
    EXPECT_EQ(CornersOf(1), (std::vector<glm::vec2>{{0.0f, 0.0f}, {50.0f, 5.0f}}));
}

// The second plate covers part of the first one's text, which must not come out over it.
TEST_F(GuiMergeTest, APlateOverATextStaysOverIt)
{
    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}},
                {.number = 2, .at = {0.0f, 0.0f}, .texture = Letters},
                {.number = 3, .at = {8.0f, 8.0f}},
                {.number = 4, .at = {8.0f, 8.0f}, .texture = Letters}});

    ASSERT_EQ(m_list.Commands().size(), 4u);
    EXPECT_EQ(m_list.Commands()[2].texture, std::nullopt);
    EXPECT_EQ(CornersOf(2), (std::vector<glm::vec2>{{8.0f, 8.0f}}));
}

// Two squares that share a side share no pixel.
TEST_F(GuiMergeTest, APlateBesideATextJoinsTheOthers)
{
    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}},
                {.number = 2, .at = {0.0f, 0.0f}, .texture = Letters},
                {.number = 3, .at = {Side, 0.0f}}});

    EXPECT_EQ(m_list.Commands().size(), 2u);
}

TEST_F(GuiMergeTest, AnotherTextureOrAnotherScissorIsAnotherCommand)
{
    const Render::GuiScissor cut{.x = 0, .y = 0, .width = 5, .height = 5};
    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}, .texture = Letters},
                {.number = 2, .at = {50.0f, 0.0f}, .texture = Art},
                {.number = 3, .at = {0.0f, 50.0f}, .texture = Letters, .scissor = cut}});

    ASSERT_EQ(m_list.Commands().size(), 3u);
    EXPECT_EQ(m_list.Commands()[1].texture, Art);
    EXPECT_EQ(m_list.Commands()[2].scissor, cut);
}

TEST_F(GuiMergeTest, TheSameFrameKeepsItsMeshesAndAMovedOneMakesThemAgain)
{
    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}}, {.number = 2, .at = {0.0f, 0.0f}, .texture = Letters}});
    const Render::GuiMeshId plate = m_list.Commands()[0].mesh;
    const Render::GuiMeshId text = m_list.Commands()[1].mesh;

    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}}, {.number = 2, .at = {0.0f, 0.0f}, .texture = Letters}});
    EXPECT_EQ(m_list.Commands()[0].mesh, plate);
    EXPECT_EQ(m_list.Commands()[1].mesh, text);

    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}}, {.number = 2, .at = {1.0f, 0.0f}, .texture = Letters}});
    EXPECT_EQ(m_list.Commands()[0].mesh, plate);
    EXPECT_NE(m_list.Commands()[1].mesh, text);
    EXPECT_TRUE(m_list.Vertices(text).empty()) << "the mesh of the other place is released";
}

TEST_F(GuiMergeTest, AFrameWithLessReleasesTheMeshesItDoesNotUse)
{
    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}}, {.number = 2, .at = {0.0f, 0.0f}, .texture = Letters}});
    const Render::GuiMeshId text = m_list.Commands()[1].mesh;
    EXPECT_EQ(m_merge.List(), &m_list);

    DrawAFrame({{.number = 1, .at = {0.0f, 0.0f}}});
    EXPECT_TRUE(m_list.Vertices(text).empty());

    DrawAFrame({});
    EXPECT_EQ(m_merge.List(), nullptr) << "nothing is left in the list";
}

// What is drawn apart in the middle of a frame goes over what was added before it, and nothing joins it across.
TEST_F(GuiMergeTest, WhatIsAddedAfterADrawGoesOverIt)
{
    m_merge.Begin();
    Add({.number = 1, .at = {0.0f, 0.0f}});
    EXPECT_TRUE(m_merge.Holds(1));
    m_merge.DrawInto(m_list);
    EXPECT_FALSE(m_merge.Holds(1));
    Add({.number = 2, .at = {50.0f, 0.0f}});
    m_merge.DrawInto(m_list);
    m_merge.End();

    ASSERT_EQ(m_list.Commands().size(), 2u);
    EXPECT_EQ(CornersOf(1), (std::vector<glm::vec2>{{50.0f, 0.0f}}));
}
} // namespace
} // namespace Client::Gui
