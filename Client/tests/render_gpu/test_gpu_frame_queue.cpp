#include "Render/Gpu/GpuFrameQueue.h"

#include "Core/PixelSize.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/Gpu/GpuViewport.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/OriginalQuad.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureEnvMode.h"
#include "Render/TextureSlot.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>

// The queue never touches SDL: its textures are built with null handles.
namespace Client::Render::Gpu
{
namespace
{
constexpr TextureSlot SlotA{0x1};
constexpr TextureSlot SlotB{0x2};
constexpr TextureSlot EmptySlot{0x3};
constexpr Core::PixelSize Screen{640, 480};
constexpr std::uint32_t TextureSide = 4;
constexpr std::size_t VerticesPerQuad = 6;
constexpr std::size_t VerticesPerTriangle = 3;

std::shared_ptr<const GpuTexture> NullTexture()
{
    return std::make_shared<const GpuTexture>(nullptr, nullptr, nullptr, TextureSide, TextureSide);
}

// Slots A and B hold a texture; any other is empty.
class Textures
{
public:
    Textures()
    {
        m_byslot[SlotA.value] = NullTexture();
        m_byslot[SlotB.value] = NullTexture();
    }

    [[nodiscard]] const std::shared_ptr<const GpuTexture>& Of(TextureSlot slot)
    {
        return m_byslot[slot.value];
    }

    [[nodiscard]] GpuTextureLookup Lookup()
    {
        return [this](TextureSlot slot) { return Of(slot); };
    }

private:
    std::map<std::uint16_t, std::shared_ptr<const GpuTexture>> m_byslot;
};

void AddQuad(SpriteBatch& batch, TextureSlot slot)
{
    batch.Quad(OriginalQuad{.slot = slot, .x = 10, .y = 20, .width = 30, .height = 40});
}

Pass3D SomePass(bool clearDepth = false)
{
    Camera3D camera;
    camera.farPlane = 2000.0f;
    // A view that is not the identity, so the World and Eye uniforms differ.
    camera.position = {100.0f, 200.0f, 300.0f};
    camera.angles = {-48.5f, 0.0f, 45.0f};
    Pass3D pass = MakePass3D(Screen, ViewportRect{0, 25, 640, 430}, camera);
    pass.clearDepth = clearDepth;
    return pass;
}

void AddTriangle(ModelBatch& batch, std::optional<TextureSlot> slot)
{
    batch.SetState(ModelDrawState{slot, ModelBlend::Opaque, true});
    batch.Triangle(
        {ModelVertex{{0, 0, 0}, {0, 0}, {}}, ModelVertex{{0, 1, 0}, {0, 1}, {}}, ModelVertex{{0, 0, 1}, {1, 0}, {}}});
}
} // namespace

TEST(GpuFrameQueueTest, MergesAdjacentDrawsWithTheSameState)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());

    ASSERT_EQ(queue.DrawCount(), 1u);
    const GpuQueuedDraw& draw = queue.Passes()[0].draws[0];
    EXPECT_EQ(draw.kind, GpuDrawKind::Sprite);
    EXPECT_EQ(draw.firstVertex, 0u);
    EXPECT_EQ(draw.vertexCount, 2 * VerticesPerQuad);
    EXPECT_TRUE(draw.sprite.textured);
}

TEST(GpuFrameQueueTest, KeepsDrawsWithAnotherTextureApart)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    AddQuad(batch, SlotB);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());

    ASSERT_EQ(queue.DrawCount(), 2u);
    EXPECT_NE(queue.Passes()[0].draws[0].texture, queue.Passes()[0].draws[1].texture);
}

TEST(GpuFrameQueueTest, NeverReorders)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    AddQuad(batch, SlotB);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());

    ASSERT_EQ(queue.DrawCount(), 3u);
    const auto draws = queue.Passes()[0].draws;
    EXPECT_EQ(draws[0].texture, textures.Of(SlotA));
    EXPECT_EQ(draws[1].texture, textures.Of(SlotB));
    EXPECT_EQ(draws[2].texture, textures.Of(SlotA));
    EXPECT_EQ(draws[2].firstVertex, 2 * VerticesPerQuad);
}

TEST(GpuFrameQueueTest, KeepsTheVerticesOfEachFlushInItsArena)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());
    queue.AddSprites(batch, textures.Lookup());

    // The second flush's draw starts after the first one's vertices, and continues it: one draw.
    ASSERT_EQ(queue.DrawCount(), 1u);
    EXPECT_EQ(queue.Passes()[0].draws[0].vertexCount, 2 * VerticesPerQuad);
    EXPECT_EQ(queue.SpriteVertexBytes().size(), 2 * VerticesPerQuad * sizeof(SpriteVertex));
}

TEST(GpuFrameQueueTest, StartsAPassAtADepthClear)
{
    Textures textures;
    ModelBatch first;
    first.Begin(SomePass());
    AddTriangle(first, SlotA);
    ModelBatch second;
    second.Begin(SomePass(true));
    AddTriangle(second, SlotA);
    GpuFrameQueue queue;

    queue.AddModels(first, textures.Lookup());
    queue.AddModels(second, textures.Lookup());

    ASSERT_EQ(queue.Passes().size(), 2u);
    EXPECT_FALSE(queue.Passes()[0].clearDepth);
    EXPECT_TRUE(queue.Passes()[1].clearDepth);
    EXPECT_EQ(queue.Passes()[1].draws.size(), 1u);
    EXPECT_EQ(queue.Passes()[1].draws[0].firstVertex, VerticesPerTriangle);
    EXPECT_EQ(queue.ModelVertexBytes().size(), 2 * VerticesPerTriangle * sizeof(ModelVertex));
}

TEST(GpuFrameQueueTest, MarksTheFirstPassWhenItIsStillEmpty)
{
    Textures textures;
    ModelBatch batch;
    batch.Begin(SomePass(true));
    AddTriangle(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddModels(batch, textures.Lookup());

    ASSERT_EQ(queue.Passes().size(), 1u);
    EXPECT_TRUE(queue.Passes()[0].clearDepth);
}

TEST(GpuFrameQueueTest, SkipsASpriteRangeWithoutItsTexture)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, EmptySlot);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());

    EXPECT_EQ(queue.DrawCount(), 0u);
}

TEST(GpuFrameQueueTest, DrawsAModelWithoutItsTextureUntextured)
{
    Textures textures;
    ModelBatch batch;
    batch.Begin(SomePass());
    AddTriangle(batch, EmptySlot);
    GpuFrameQueue queue;

    queue.AddModels(batch, textures.Lookup());

    ASSERT_EQ(queue.DrawCount(), 1u);
    const GpuQueuedDraw& draw = queue.Passes()[0].draws[0];
    EXPECT_EQ(draw.texture, nullptr);
    EXPECT_FALSE(draw.model.textured);
}

TEST(GpuFrameQueueTest, HoldsEachDrawsTexture)
{
    Textures textures;
    const long before = textures.Of(SlotA).use_count();
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());

    EXPECT_EQ(queue.Passes()[0].draws[0].texture, textures.Of(SlotA));
    EXPECT_EQ(textures.Of(SlotA).use_count(), before + 1);
}

TEST(GpuFrameQueueTest, ClearEmptiesIt)
{
    Textures textures;
    SpriteBatch sprites;
    sprites.Begin(Screen);
    AddQuad(sprites, SlotA);
    ModelBatch models;
    models.Begin(SomePass());
    AddTriangle(models, SlotA);
    GpuFrameQueue queue;
    queue.AddSprites(sprites, textures.Lookup());
    queue.AddModels(models, textures.Lookup());

    queue.Clear();

    EXPECT_EQ(queue.DrawCount(), 0u);
    EXPECT_TRUE(queue.Passes().empty());
    EXPECT_TRUE(queue.SpriteVertexBytes().empty());
    EXPECT_TRUE(queue.ModelVertexBytes().empty());
    EXPECT_EQ(textures.Of(SlotA).use_count(), 1);
}

TEST(GpuFrameQueueTest, TakesTheModelUniformsOfItsSpaceAndFog)
{
    Textures textures;
    const Pass3D pass = SomePass();
    ModelBatch batch;
    batch.Begin(pass);
    batch.SetFog(ModelFog{.color = {0.1f, 0.2f, 0.3f}, .start = 5.0f, .end = 50.0f});
    batch.SetTextureEnv(TextureEnvMode::Add);
    AddTriangle(batch, SlotA);
    ModelDrawState eye{SlotA, ModelBlend::Opaque, true};
    eye.space = ModelCoordinateSpace::Eye;
    batch.SetState(eye);
    batch.Triangle({ModelVertex{}, ModelVertex{}, ModelVertex{}});
    GpuFrameQueue queue;

    queue.AddModels(batch, textures.Lookup());

    ASSERT_EQ(queue.DrawCount(), 2u);
    const GpuQueuedDraw& world = queue.Passes()[0].draws[0];
    const GpuQueuedDraw& inEye = queue.Passes()[0].draws[1];
    EXPECT_EQ(world.model.viewProjection, pass.projection * pass.view);
    EXPECT_EQ(world.model.eyeDepthOffset, pass.view[3][2]);
    EXPECT_EQ(inEye.model.viewProjection, pass.projection);
    EXPECT_EQ(inEye.model.eyeDepthAxis, glm::vec3(0.0f, 0.0f, 1.0f));
    EXPECT_EQ(inEye.model.eyeDepthOffset, 0.0f);
    EXPECT_TRUE(world.model.textureAdd);
    ASSERT_TRUE(world.model.fog.has_value());
    EXPECT_EQ(world.model.fog->end, 50.0f);
    EXPECT_EQ(world.viewport, (GpuViewport{pass.viewport.x, pass.viewport.y, pass.viewport.z, pass.viewport.w}));
}

// The render scale's mark (SceneCanvas::endScene): the passes before it are the scene, drawn at the render scale.
TEST(GpuFrameQueueTest, EndSceneSplitsThePasses)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());
    queue.EndScene();
    batch.Restart();
    batch.Begin(Screen);
    AddQuad(batch, SlotB);
    queue.AddSprites(batch, textures.Lookup());

    ASSERT_EQ(queue.Passes().size(), 2u);
    EXPECT_EQ(queue.SceneEnd(), std::optional<std::size_t>{1});
    EXPECT_FALSE(queue.Passes()[1].clearDepth);
    EXPECT_EQ(queue.Passes()[1].draws.size(), 1u);
}

TEST(GpuFrameQueueTest, TheFirstMarkWins)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());
    queue.EndScene();
    queue.AddSprites(batch, textures.Lookup());
    queue.EndScene();
    queue.AddSprites(batch, textures.Lookup());

    EXPECT_EQ(queue.SceneEnd(), std::optional<std::size_t>{1});
    EXPECT_EQ(queue.Passes().size(), 2u);
}

TEST(GpuFrameQueueTest, NoMarkKeepsOneList)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());

    EXPECT_FALSE(queue.SceneEnd().has_value());
    EXPECT_EQ(queue.Passes().size(), 1u);
}

TEST(GpuFrameQueueTest, AMarkBeforeAnyDrawIsZero)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.EndScene();
    queue.AddSprites(batch, textures.Lookup());

    EXPECT_EQ(queue.SceneEnd(), std::optional<std::size_t>{0});
    EXPECT_EQ(queue.Passes().size(), 1u);
}

TEST(GpuFrameQueueTest, ClearForgetsTheMark)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;
    queue.AddSprites(batch, textures.Lookup());
    queue.EndScene();

    queue.Clear();
    queue.AddSprites(batch, textures.Lookup());
    queue.AddSprites(batch, textures.Lookup());

    EXPECT_FALSE(queue.SceneEnd().has_value());
    EXPECT_EQ(queue.Passes().size(), 1u);
}

// The same state and contiguous vertices merge, but never across the mark.
TEST(GpuFrameQueueTest, DrawsAfterTheMarkNeverMergeIntoTheScene)
{
    Textures textures;
    SpriteBatch batch;
    batch.Begin(Screen);
    AddQuad(batch, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(batch, textures.Lookup());
    queue.EndScene();
    queue.AddSprites(batch, textures.Lookup());

    EXPECT_EQ(queue.DrawCount(), 2u);
    ASSERT_EQ(queue.Passes().size(), 2u);
    EXPECT_EQ(queue.Passes()[1].draws[0].firstVertex, VerticesPerQuad);
}

// A depth clear right after the mark opens the interface's first pass, not a second one.
TEST(GpuFrameQueueTest, ADepthClearAfterTheMarkStartsTheInterface)
{
    Textures textures;
    SpriteBatch sprites;
    sprites.Begin(Screen);
    AddQuad(sprites, SlotA);
    ModelBatch models;
    models.Begin(SomePass(true));
    AddTriangle(models, SlotA);
    GpuFrameQueue queue;

    queue.AddSprites(sprites, textures.Lookup());
    queue.EndScene();
    queue.AddModels(models, textures.Lookup());

    ASSERT_EQ(queue.Passes().size(), 2u);
    EXPECT_EQ(queue.SceneEnd(), std::optional<std::size_t>{1});
    EXPECT_TRUE(queue.Passes()[1].clearDepth);
}
} // namespace Client::Render::Gpu
