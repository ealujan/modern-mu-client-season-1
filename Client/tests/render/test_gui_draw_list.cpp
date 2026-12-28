#include "Render/GuiDrawList.h"

#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <vector>

// The data the GUI host writes and the backends draw: meshes that live until released, commands until the next flush.
namespace
{
using Client::Render::FirstGuiImageTextureSlot;
using Client::Render::FirstGuiLabelTextTextureSlot;
using Client::Render::FirstGuildUnionMarkTextureSlot;
using Client::Render::FirstGuiStraightTextTextureSlot;
using Client::Render::FirstGuiTextTextureSlot;
using Client::Render::GuiDrawCommand;
using Client::Render::GuiDrawList;
using Client::Render::GuiImageTextureSlotCount;
using Client::Render::GuiLabelTextTextureSlotCount;
using Client::Render::GuildUnionMarkTextureSlotCount;
using Client::Render::GuiScissor;
using Client::Render::GuiStraightTextTextureSlotCount;
using Client::Render::GuiTextTextureSlotCount;
using Client::Render::GuiVertex;
using Client::Render::TextureSlot;
using Client::Render::TextureSlotCount;

std::vector<GuiVertex> Triangle()
{
    return {{{0.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
            {{1.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
            {{0.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 1.0f}}};
}

TEST(GuiDrawList, AMeshKeepsItsVerticesUntilReleased)
{
    GuiDrawList list;
    const auto mesh = list.AddMesh(Triangle(), {0, 1, 2});

    ASSERT_EQ(list.Vertices(mesh).size(), 3u);
    EXPECT_EQ(list.Vertices(mesh)[1].color, (glm::vec4{0.0f, 1.0f, 0.0f, 1.0f}));
    EXPECT_EQ(list.Vertices(mesh)[2].uv, (glm::vec2{0.0f, 1.0f}));
    ASSERT_EQ(list.Indices(mesh).size(), 3u);
    EXPECT_EQ(list.Indices(mesh)[2], 2u);

    list.ClearCommands();
    EXPECT_EQ(list.Vertices(mesh).size(), 3u);

    list.ReleaseMesh(mesh);
    EXPECT_TRUE(list.Vertices(mesh).empty());
    EXPECT_TRUE(list.Indices(mesh).empty());
}

TEST(GuiDrawList, IdsOfReleasedMeshesAreNotReused)
{
    GuiDrawList list;
    const auto a = list.AddMesh(Triangle(), {0, 1, 2});
    list.ReleaseMesh(a);
    const auto b = list.AddMesh(Triangle(), {0, 1, 2});

    EXPECT_NE(b, a);
    EXPECT_TRUE(list.Vertices(a).empty());
    EXPECT_EQ(list.Vertices(b).size(), 3u);
}

TEST(GuiDrawList, CommandsKeepTheirOrderUntilCleared)
{
    GuiDrawList list;
    const auto a = list.AddMesh(Triangle(), {0, 1, 2});
    const auto b = list.AddMesh(Triangle(), {0, 1, 2});
    list.Draw({.mesh = b, .translation = {5.0f, 6.0f}, .texture = TextureSlot{7}, .scissor = std::nullopt});
    list.Draw({.mesh = a, .translation = {}, .texture = std::nullopt, .scissor = GuiScissor{1, 2, 3, 4}});

    ASSERT_EQ(list.Commands().size(), 2u);
    EXPECT_EQ(list.Commands()[0].mesh, b);
    EXPECT_EQ(list.Commands()[0].translation, (glm::vec2{5.0f, 6.0f}));
    const std::optional<TextureSlot> expectedTexture = TextureSlot{7};
    EXPECT_EQ(list.Commands()[0].texture, expectedTexture);
    EXPECT_FALSE(list.Commands()[0].scissor.has_value());
    EXPECT_EQ(list.Commands()[1].mesh, a);
    EXPECT_FALSE(list.Commands()[1].texture.has_value());
    const std::optional<GuiScissor> expectedScissor = GuiScissor{1, 2, 3, 4};
    EXPECT_EQ(list.Commands()[1].scissor, expectedScissor);

    list.ClearCommands();
    EXPECT_TRUE(list.Commands().empty());
}

// The same answer decides that a text keeps its letters and that a released texture waits: a command whose mesh is
// gone draws nothing.
TEST(GuiDrawList, UsesASlotWhileACommandWithAMeshDrawsIt)
{
    GuiDrawList list;
    const auto mesh = list.AddMesh(Triangle(), {0, 1, 2});
    EXPECT_FALSE(list.Uses(TextureSlot{7}));
    list.Draw({.mesh = mesh, .translation = {}, .texture = TextureSlot{7}, .scissor = std::nullopt});
    EXPECT_TRUE(list.Uses(TextureSlot{7}));
    EXPECT_FALSE(list.Uses(TextureSlot{8}));

    list.ReleaseMesh(mesh);
    EXPECT_FALSE(list.Uses(TextureSlot{7}));
}

TEST(GuiDrawList, TheGuiSlotsFollowTheAllianceMarks)
{
    EXPECT_EQ(FirstGuiImageTextureSlot.value, FirstGuildUnionMarkTextureSlot.value + GuildUnionMarkTextureSlotCount);
    EXPECT_EQ(FirstGuiTextTextureSlot.value, FirstGuiImageTextureSlot.value + GuiImageTextureSlotCount);
    EXPECT_EQ(GuiImageTextureSlotCount + GuiTextTextureSlotCount, 1280u);
    EXPECT_EQ(FirstGuiStraightTextTextureSlot.value, FirstGuiTextTextureSlot.value + GuiTextTextureSlotCount);
    EXPECT_EQ(FirstGuiLabelTextTextureSlot.value,
              FirstGuiStraightTextTextureSlot.value + GuiStraightTextTextureSlotCount);
    EXPECT_EQ(TextureSlotCount, FirstGuiLabelTextTextureSlot.value + GuiLabelTextTextureSlotCount);
}
} // namespace

namespace
{
TEST(GuiDrawList, ClipFromCutsOnlyTheCommandsSinceThen)
{
    GuiDrawList list;
    list.Draw({});
    list.Draw({});
    GuiDrawCommand clipped;
    clipped.scissor = GuiScissor{.x = 0, .y = 0, .width = 50, .height = 50};
    list.Draw(clipped);
    list.ClipFrom(1, {.x = 10, .y = 20, .width = 100, .height = 100});
    ASSERT_EQ(list.Commands().size(), 3u);
    EXPECT_FALSE(list.Commands()[0].scissor.has_value());
    EXPECT_EQ(list.Commands()[1].scissor, (GuiScissor{.x = 10, .y = 20, .width = 100, .height = 100}));
    EXPECT_EQ(list.Commands()[2].scissor, (GuiScissor{.x = 10, .y = 20, .width = 40, .height = 30}));
}
} // namespace
