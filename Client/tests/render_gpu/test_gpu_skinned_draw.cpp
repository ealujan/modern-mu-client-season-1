#include "Render/Gpu/GpuFrameTarget.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Models/Model.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Math/HalfLifeMath.h"
#include "Platform/Sdl/SdlClock.h"
#include "Platform/VSyncMode.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gpu/GpuDevice.h"
#include "Render/Gpu/GpuFsr.h"
#include "Render/Gpu/GpuShaders.h"
#include "Render/Gpu/GpuSkinnedMeshes.h"
#include "Render/Gpu/GpuTextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/RenderScale.h"
#include "Render/ScreenLayout.h"
#include "Render/Skin/SkinExpansion.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/Skin/SkinnedCorners.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GpuTestContext.h"
#include "support/PictureDifference.h"
#include "support/RecordingSink.h"
#include "support/TestSquares.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

// SDL GPU skins a skinned draw in its vertex shader and draws what the CPU expansion of the same draw
// (Render::ExpandSkinnedDraws) draws: every formula, lit and unlit, with a UV shift, culling, fog and the blends.
namespace Client::Render::Gpu
{
namespace
{
using Data::Models::Mesh;
using Data::Textures::LoadedTexture;
using Data::Textures::PixelFormat;
using Data::Textures::Sampling;
using Data::Textures::Texture;
using Math::BoneTransform;

// 4:3, small enough to compare quickly.
constexpr Core::PixelSize Screen{160, 120};
constexpr std::size_t RgbBytes = 3;
constexpr std::size_t PictureBytes =
    static_cast<std::size_t>(Screen.width) * static_cast<std::size_t>(Screen.height) * RgbBytes;
constexpr auto FrameClock = std::chrono::milliseconds{40};
constexpr TextureSlot WhiteSlot{0x1};
constexpr TextureSlot SmoothSlot{0x3};
constexpr MeshKey SomeKey{.serial = 7, .mesh = 2};
constexpr MeshKey OtherKey{.serial = 9, .mesh = 0};
// Not black, so that the blends have something under them.
constexpr glm::vec3 Background{0.2f, 0.3f, 0.4f};
constexpr int TexelSide = 4;
constexpr std::size_t CornersPerTriangle = 3;
// A palette's bone is three rows of four floats: a limit below one bone leaves no room for any palette.
constexpr std::size_t NoRoomForAPalette = 32;
// The mesh changes more than a fortieth of the view (from 977 to 1908 pixels of 19200 on lavapipe), so that the parity
// is measured over a mesh and not over a few pixels.
constexpr std::size_t ViewFractionOfTheMesh = 40;
constexpr std::size_t MeshPixels =
    static_cast<std::size_t>(Screen.width) * static_cast<std::size_t>(Screen.height) / ViewFractionOfTheMesh;

constexpr std::array<std::uint8_t, TexelSide * TexelSide * 4> Texels{
    255, 40,  40,  255, 40,  255, 40,  255, 40,  40,  255, 255, 255, 255, 40,  255, //
    40,  255, 255, 255, 255, 40,  255, 255, 128, 128, 128, 255, 30,  60,  90,  255, //
    250, 200, 150, 255, 10,  20,  30,  255, 90,  180, 45,  255, 200, 100, 50,  255, //
    64,  128, 192, 255, 192, 128, 64,  255, 15,  240, 120, 255, 255, 255, 255, 255,
};

LoadedTexture SolidWhite()
{
    return LoadedTexture{WhiteSlot.value,
                         {},
                         Texture{.width = 1,
                                 .height = 1,
                                 .textureWidth = 1,
                                 .textureHeight = 1,
                                 .format = PixelFormat::Rgba,
                                 .pixels = {255, 255, 255, 255}}};
}

// Sampled linearly, so that a UV a rounding away gives a color a rounding away.
LoadedTexture SmoothTexels()
{
    return LoadedTexture{SmoothSlot.value,
                         Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat},
                         Texture{.width = TexelSide,
                                 .height = TexelSide,
                                 .textureWidth = TexelSide,
                                 .textureHeight = TexelSide,
                                 .format = PixelFormat::Rgba,
                                 .pixels = std::vector<std::uint8_t>(Texels.begin(), Texels.end())}};
}

// Two bones turned a little, about ten units in front of TestPass's camera.
std::vector<BoneTransform> SomeBones()
{
    std::vector<BoneTransform> bones{Math::AngleMatrix({7.0f, -9.0f, 11.0f}), Math::AngleMatrix({-6.0f, 8.0f, -10.0f})};
    bones[0][3] = {0.35f, -0.45f, -10.2f};
    bones[1][3] = {-0.55f, 0.25f, -9.6f};
    return bones;
}

// Two bones turned otherwise, so that a draw that read SomeBones' rows instead would land elsewhere.
std::vector<BoneTransform> OtherBones()
{
    std::vector<BoneTransform> bones{Math::AngleMatrix({-12.0f, 5.0f, 8.0f}), Math::AngleMatrix({9.0f, -7.0f, 4.0f})};
    bones[0][3] = {-0.25f, 0.4f, -10.6f};
    bones[1][3] = {0.45f, -0.3f, -9.9f};
    return bones;
}

// Three triangles facing the camera around a middle vertex, and a fourth on the left turned away from it, which only
// a draw without culling shows. The coordinates are uneven, so that no edge lands on a pixel's centre.
Mesh SomeMesh()
{
    Mesh mesh;
    mesh.vertices = {{0, {-5.31f, -4.13f, 0.21f}}, {0, {4.73f, -3.62f, -0.33f}}, {1, {4.21f, 4.43f, 0.47f}},
                     {1, {-4.62f, 3.91f, -0.19f}}, {0, {0.33f, -0.21f, 1.13f}},  {1, {-3.17f, 0.37f, 0.61f}}};
    mesh.normals = {{0, {0.12f, 0.31f, 0.22f}, 0}, {0, {-0.21f, 0.05f, 0.37f}, 1},  {1, {0.33f, -0.18f, 0.15f}, 2},
                    {1, {0.02f, 0.27f, 0.41f}, 3}, {0, {-0.15f, -0.22f, 0.29f}, 4}, {1, {0.25f, 0.1f, -0.1f}, 5}};
    mesh.texCoords = {{0.05f, 0.91f}, {0.94f, 0.86f}, {0.89f, 0.11f}, {0.12f, 0.16f}, {0.51f, 0.47f}, {0.31f, 0.36f}};
    const std::array<std::array<std::int16_t, 3>, 4> corners{{{0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 5, 0}}};
    for (const std::array<std::int16_t, 3>& triangle : corners)
    {
        const std::array<std::int16_t, 4> indices{triangle[0], triangle[1], triangle[2], 0};
        mesh.triangles.push_back(
            Data::Models::Triangle{.polygon = 3, .vertices = indices, .normals = indices, .texCoords = indices});
    }
    return mesh;
}

ModelDrawState StateOf(ModelBlend blend)
{
    return ModelDrawState{.texture = SmoothSlot, .blend = blend};
}

// One skinned draw and what goes around it.
struct SkinnedCase
{
    std::string name;
    SkinRecipe recipe;
    SkinnedLook look;
    ModelBlend blend = ModelBlend::Opaque;
    std::optional<ModelFog> fog = std::nullopt;
};

// For GoogleTest's messages.
void PrintTo(const SkinnedCase& skinned, std::ostream* out)
{
    *out << skinned.name;
}

constexpr glm::vec3 SomePosition{0.4f, -0.3f, -1.5f};
constexpr float SomeScale = 1.1f;
constexpr Color Warm{.red = 0.9f, .green = 0.8f, .blue = 0.7f, .alpha = 1.0f};
// Bright enough that the light takes some corners above 1, which the shader clamps.
constexpr Color Bright{.red = 0.95f, .green = 0.6f, .blue = 0.45f, .alpha = 1.0f};
constexpr Color SeeThrough{.red = 0.95f, .green = 0.6f, .blue = 0.45f, .alpha = 0.6f};
constexpr glm::vec2 SomeShift{0.13f, -0.27f};
constexpr float SomeBoneScale = 0.8f;

SkinRecipe ObjectRecipe()
{
    return SkinRecipe{.formula = SkinFormula::Object, .position = SomePosition, .scale = SomeScale};
}

SkinRecipe AroundBonesRecipe(float boneScale)
{
    return SkinRecipe{
        .formula = SkinFormula::AroundBones, .position = SomePosition, .scale = SomeScale, .boneScale = boneScale};
}

std::vector<SkinnedCase> Cases()
{
    const SkinRecipe world{.formula = SkinFormula::World};
    const ModelFog fog{.color = {0.5f, 0.6f, 0.7f}, .start = 8.0f, .end = 14.0f};
    return {
        {.name = "ObjectUnlit", .recipe = ObjectRecipe(), .look = {.color = Warm}},
        {.name = "ObjectLitAndShifted",
         .recipe = ObjectRecipe(),
         .look = {.color = Bright, .lit = true, .uvShift = SomeShift}},
        {.name = "WorldUnlit", .recipe = world, .look = {.color = Warm, .uvShift = SomeShift}},
        {.name = "WorldLit", .recipe = world, .look = {.color = Bright, .lit = true}},
        {.name = "AroundBonesLit",
         .recipe = AroundBonesRecipe(SomeBoneScale),
         .look = {.color = Bright, .lit = true, .uvShift = SomeShift}},
        {.name = "AroundBonesAtOne", .recipe = AroundBonesRecipe(1.0f), .look = {.color = Bright, .lit = true}},
        {.name = "AlphaWithoutCulling",
         .recipe = ObjectRecipe(),
         .look = {.color = SeeThrough, .lit = true},
         .blend = ModelBlend::Alpha},
        {.name = "Additive",
         .recipe = ObjectRecipe(),
         .look = {.color = Bright, .lit = true, .uvShift = SomeShift},
         .blend = ModelBlend::Additive},
        {.name = "Fog", .recipe = ObjectRecipe(), .look = {.color = Bright, .lit = true}, .fog = fog},
    };
}

// One triangle at depth 5 over the lower right corner of the view.
void AddCornerTriangle(ModelBatch& batch)
{
    constexpr float Depth = 5.0f;
    constexpr Color Teal{.red = 0.1f, .green = 0.6f, .blue = 0.5f};
    const ModelVertex a{{1.7f, -4.6f, -Depth}, {}, Teal};
    const ModelVertex b{{4.9f, -4.8f, -Depth}, {}, Teal};
    const ModelVertex c{{4.7f, -1.3f, -Depth}, {}, Teal};
    batch.SetState(ModelDrawState{.texture = WhiteSlot});
    batch.Triangle({a, b, c});
}

// The pass, with a gray square far behind everything.
void BeginWithBackdrop(ModelBatch& batch)
{
    constexpr float BackdropDepth = 40.0f;
    constexpr Color Gray{.red = 0.35f, .green = 0.35f, .blue = 0.3f};
    batch.Begin(Tests::TestPass(Screen));
    Tests::AddSquare(batch, ModelDrawState{.texture = WhiteSlot}, BackdropDepth, Gray);
}

// The case's skinned draw between a backdrop and a triangle over it, so that the replay goes from the vertices of the
// batch to the mesh's corners and back.
void RecordCase(ModelBatch& batch, const Mesh& mesh, const SkinnedCase& skinned)
{
    BeginWithBackdrop(batch);
    batch.SetFog(skinned.fog);
    batch.SetState(StateOf(skinned.blend));
    const PaletteId palette = batch.AddPalette(SomeBones());
    batch.SkinnedTriangles(SomeKey, mesh, palette, skinned.recipe, skinned.look);
    batch.SetFog(std::nullopt);
    AddCornerTriangle(batch);
}

// The first flush of a frame with three skinned draws: two meshes up left and up right, each with its own palette,
// around a plain triangle. The second palette's rows follow the first's.
void RecordTwoMeshes(ModelBatch& batch, const Mesh& mesh)
{
    constexpr glm::vec3 UpLeft{-6.5f, 5.0f, -1.5f};
    constexpr glm::vec3 UpRight{6.5f, 5.0f, -2.5f};
    SkinRecipe left = ObjectRecipe();
    left.position = UpLeft;
    SkinRecipe right = AroundBonesRecipe(SomeBoneScale);
    right.position = UpRight;
    BeginWithBackdrop(batch);
    batch.SetState(StateOf(ModelBlend::Opaque));
    const PaletteId first = batch.AddPalette(SomeBones());
    batch.SkinnedTriangles(SomeKey, mesh, first, left, SkinnedLook{.color = Warm});
    AddCornerTriangle(batch);
    batch.SetState(StateOf(ModelBlend::Opaque));
    const PaletteId second = batch.AddPalette(OtherBones());
    batch.SkinnedTriangles(OtherKey, mesh, second, right,
                           SkinnedLook{.color = Bright, .lit = true, .uvShift = SomeShift});
}

// The second flush: the first mesh again, down the middle, with a palette whose rows follow the first flush's.
void RecordAgainBelow(ModelBatch& batch, const Mesh& mesh)
{
    constexpr glm::vec3 Below{0.0f, -6.5f, -0.5f};
    SkinRecipe below = ObjectRecipe();
    below.position = Below;
    batch.SetState(StateOf(ModelBlend::Opaque));
    const PaletteId palette = batch.AddPalette(OtherBones());
    batch.SkinnedTriangles(SomeKey, mesh, palette, below, SkinnedLook{.color = Bright, .lit = true});
}

// A skinned shader and a skinned pipeline that SDL would not make.
Core::Expected<GpuShader, std::string> RefusedShader(const GpuDevice&, GpuProgram)
{
    return Core::Unexpected(std::string("la prueba no deja crear el shader"));
}

SDL_GPUGraphicsPipeline* RefusedPipeline(SDL_GPUDevice*, const SDL_GPUGraphicsPipelineCreateInfo*)
{
    SDL_SetError("la prueba no deja crear el pipeline");
    return nullptr;
}

class GpuSkinnedDrawTest : public Tests::GpuWindowTest
{
protected:
    void SetUp() override
    {
        GpuWindowTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
            return;
        GpuDeviceOptions options;
        options.validation = true;
        options.vsync = Platform::VSyncMode::Off;
        m_device = OpenDevice(options);
        if (m_device == nullptr)
            return;
        Core::Expected<std::unique_ptr<GpuTextureTable>, std::string> table = GpuTextureTable::Create(*m_device);
        ASSERT_TRUE(table.HasValue()) << table.Error();
        m_textures = std::move(table).Value();
        const std::array textures{SolidWhite(), SmoothTexels()};
        const Core::Expected<void, std::string> loaded = m_textures->Load(textures);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    }

    // The frame target dies before the table, and both before the device.
    void TearDown() override
    {
        m_target.reset();
        m_textures.reset();
        m_device.reset();
        GpuWindowTest::TearDown();
    }

    // The fake rasterizer, with letters an eighth of the width wide.
    static Frame::RasterizerFactory Fonts()
    {
        return [](const ScreenLayout& layout) -> Core::Expected<std::unique_ptr<Text::IGlyphRasterizer>, std::string>
        {
            return std::unique_ptr<Text::IGlyphRasterizer>(
                std::make_unique<Tests::FakeGlyphRasterizer>(layout.Screen().width / 8, 8));
        };
    }

    // The frame target, with what `skinning` gives its skinned draws.
    void MakeTarget(const GpuSkinningOptions& skinning = {})
    {
        auto target = GpuFrameTarget::Create(
            *m_device, *m_textures, Fonts(), [] { return Screen; }, m_clock, m_log, MaxRenderScalePercent,
            MinSharpnessPercent, &GpuFsr::Create, skinning);
        ASSERT_TRUE(target.HasValue()) << target.Error();
        m_target = std::move(target).Value();
        m_target->SetBackground(Background);
    }

    // A frame whose 3D pass `record` writes, presented and read back.
    [[nodiscard]] std::vector<std::uint8_t> DrawFrame(const std::function<void(ModelBatch&)>& record)
    {
        const std::array flushes{record};
        return DrawFlushes(flushes);
    }

    // A frame whose 3D pass each of `flushes` writes in turn, each flushed after it, presented and read back.
    [[nodiscard]] std::vector<std::uint8_t> DrawFlushes(std::span<const std::function<void(ModelBatch&)>> flushes)
    {
        Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
        for (const std::function<void(ModelBatch&)>& record : flushes)
        {
            record(canvas.models);
            canvas.flushModels();
        }
        m_target->Present();
        Core::Expected<std::vector<std::uint8_t>, std::string> pixels = m_target->ReadBack(Screen);
        EXPECT_TRUE(pixels.HasValue()) << (pixels.HasValue() ? "" : pixels.Error());
        return pixels.HasValue() ? std::move(pixels).Value() : std::vector<std::uint8_t>{};
    }

    [[nodiscard]] std::vector<std::uint8_t> DrawSkinned(const SkinnedCase& skinned)
    {
        return DrawFrame([&](ModelBatch& models) { RecordCase(models, m_mesh, skinned); });
    }

    // The same frame with the skinned draw as the triangles its CPU expansion writes.
    [[nodiscard]] std::vector<std::uint8_t> DrawExpanded(const SkinnedCase& skinned)
    {
        return DrawFrame(
            [&](ModelBatch& models)
            {
                ModelBatch recorded;
                RecordCase(recorded, m_mesh, skinned);
                ExpandSkinnedDraws(recorded, models);
            });
    }

    // The case's frame with no skinned draw in it.
    [[nodiscard]] std::vector<std::uint8_t> DrawWithoutTheMesh()
    {
        return DrawFrame(
            [](ModelBatch& models)
            {
                BeginWithBackdrop(models);
                AddCornerTriangle(models);
            });
    }

    // A frame that draws nothing, to move the frames on.
    void SkipFrame()
    {
        m_target->BeginFrame(FrameClock);
        m_target->Discard();
    }

    // The lines logged at `level`.
    [[nodiscard]] std::size_t Logged(Core::LogLevel level) const
    {
        return static_cast<std::size_t>(std::ranges::count(m_sink.levels, level));
    }

    // Two frames of `skinned` drawn whole from its CPU expansion, with one warning for both: the pictures are the
    // expansion's, each corner is a vertex of the frame, and no mesh goes up to the GPU.
    void ExpectTheExpansionTwice(const SkinnedCase& skinned)
    {
        const std::vector<std::uint8_t> first = DrawSkinned(skinned);
        const std::vector<std::uint8_t> again = DrawSkinned(skinned);
        const Frame::FrameCounts counts = m_target->TakeCounts();
        const std::vector<std::uint8_t> expanded = DrawExpanded(skinned);

        constexpr std::size_t BackdropAndCorner = 9;
        const std::size_t meshCorners = m_mesh.triangles.size() * CornersPerTriangle;
        EXPECT_EQ(counts.skinnedDraws, 2U);
        EXPECT_EQ(counts.modelVertices, 2 * (BackdropAndCorner + meshCorners));
        EXPECT_EQ(m_target->SkinnedMeshes().Uploads(), 0U);
        EXPECT_EQ(Logged(Core::LogLevel::Warning), 1U);
        EXPECT_EQ(Logged(Core::LogLevel::Error), 0U);
        ASSERT_EQ(first.size(), PictureBytes);
        EXPECT_EQ(Tests::ComparePictures(first, expanded), Tests::PictureDifference{});
        EXPECT_EQ(Tests::ComparePictures(again, expanded), Tests::PictureDifference{});
    }

    std::unique_ptr<GpuDevice> m_device;
    std::unique_ptr<GpuTextureTable> m_textures;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Platform::Sdl::SdlClock m_clock;
    std::unique_ptr<GpuFrameTarget> m_target;
    Mesh m_mesh = SomeMesh();
};

class GpuSkinnedDrawCaseTest : public GpuSkinnedDrawTest, public ::testing::WithParamInterface<SkinnedCase>
{
};

// The shader's frame uploads no vertex of the skinned draw, and its pixels are the expansion's within ParityTolerance.
TEST_P(GpuSkinnedDrawCaseTest, DrawsLikeTheExpansion)
{
    MakeTarget();
    if (HasFatalFailure())
        return;

    const std::vector<std::uint8_t> skinned = DrawSkinned(GetParam());
    const Frame::FrameCounts skinnedCounts = m_target->TakeCounts();
    const std::vector<std::uint8_t> expanded = DrawExpanded(GetParam());
    const Frame::FrameCounts expandedCounts = m_target->TakeCounts();
    const std::vector<std::uint8_t> withoutTheMesh = DrawWithoutTheMesh();

    constexpr std::size_t BackdropAndCorner = 9;
    EXPECT_GT(Tests::ComparePictures(skinned, withoutTheMesh).differingPixels, MeshPixels);
    EXPECT_EQ(skinnedCounts.skinnedDraws, 1U);
    EXPECT_EQ(skinnedCounts.modelVertices, BackdropAndCorner);
    EXPECT_EQ(expandedCounts.modelVertices, BackdropAndCorner + m_mesh.triangles.size() * CornersPerTriangle);
    ASSERT_EQ(skinned.size(), PictureBytes);
    ASSERT_EQ(expanded.size(), PictureBytes);
    const Tests::PictureDifference difference = Tests::ComparePictures(skinned, expanded);
    EXPECT_TRUE(Tests::IsWithin(difference, Tests::ParityTolerance)) << ::testing::PrintToString(difference);
    EXPECT_TRUE(m_sink.lines.empty());
}

INSTANTIATE_TEST_SUITE_P(EveryFormulaAndState, GpuSkinnedDrawCaseTest, ::testing::ValuesIn(Cases()),
                         [](const ::testing::TestParamInfo<SkinnedCase>& instance) { return instance.param.name; });

// The corners go up the first time the mesh is drawn; the next frame draws them from the GPU.
TEST_F(GpuSkinnedDrawTest, UploadsAMeshOnce)
{
    MakeTarget();
    if (HasFatalFailure())
        return;
    const SkinnedCase lit = Cases()[1];

    const std::vector<std::uint8_t> first = DrawSkinned(lit);
    const std::vector<std::uint8_t> second = DrawSkinned(lit);

    EXPECT_EQ(m_target->SkinnedMeshes().Uploads(), 1U);
    EXPECT_EQ(m_target->SkinnedMeshes().Count(), 1U);
    EXPECT_EQ(Tests::ComparePictures(first, second), Tests::PictureDifference{});
}

// A mesh no frame drew for UnusedMeshFrames frames leaves the GPU; drawn again, it goes up again.
TEST_F(GpuSkinnedDrawTest, EvictsAMeshUnusedFor600Frames)
{
    MakeTarget();
    if (HasFatalFailure())
        return;
    const SkinnedCase lit = Cases()[1];
    const std::vector<std::uint8_t> before = DrawSkinned(lit);

    for (std::uint64_t frame = 0; frame < UnusedMeshFrames; ++frame)
        SkipFrame();
    const std::size_t keptAfter600 = m_target->SkinnedMeshes().Count();
    SkipFrame();
    const std::size_t keptAfter601 = m_target->SkinnedMeshes().Count();
    const std::vector<std::uint8_t> after = DrawSkinned(lit);

    EXPECT_EQ(UnusedMeshFrames, 600U);
    EXPECT_EQ(keptAfter600, 1U);
    EXPECT_EQ(keptAfter601, 0U);
    EXPECT_EQ(m_target->SkinnedMeshes().Uploads(), 2U);
    EXPECT_EQ(Tests::ComparePictures(before, after), Tests::PictureDifference{});
}

// Three skinned draws in two flushes of a frame, around a plain triangle: each reads its own mesh's corners and its own
// palette's rows, the second flush's past the first flush's, and the frame draws like their expansion.
TEST_F(GpuSkinnedDrawTest, DrawsEachDrawWithItsOwnPaletteRows)
{
    MakeTarget();
    if (HasFatalFailure())
        return;
    const std::array<std::function<void(ModelBatch&)>, 2> skinnedFlushes{
        [&](ModelBatch& models) { RecordTwoMeshes(models, m_mesh); },
        [&](ModelBatch& models) { RecordAgainBelow(models, m_mesh); }};
    const std::array<std::function<void(ModelBatch&)>, 2> expandedFlushes{[&](ModelBatch& models)
                                                                          {
                                                                              ModelBatch recorded;
                                                                              RecordTwoMeshes(recorded, m_mesh);
                                                                              ExpandSkinnedDraws(recorded, models);
                                                                          },
                                                                          [&](ModelBatch& models)
                                                                          {
                                                                              ModelBatch recorded;
                                                                              recorded.Begin(models.Pass(), false);
                                                                              RecordAgainBelow(recorded, m_mesh);
                                                                              ExpandSkinnedDraws(recorded, models);
                                                                          }};

    const std::vector<std::uint8_t> skinned = DrawFlushes(skinnedFlushes);
    const Frame::FrameCounts counts = m_target->TakeCounts();
    const std::vector<std::uint8_t> expanded = DrawFlushes(expandedFlushes);
    const std::vector<std::uint8_t> withoutTheMeshes = DrawWithoutTheMesh();

    constexpr std::size_t BackdropAndCorner = 9;
    constexpr std::size_t Draws = 3;
    EXPECT_EQ(counts.skinnedDraws, Draws);
    EXPECT_EQ(counts.modelVertices, BackdropAndCorner);
    EXPECT_EQ(counts.paletteBytes, Draws * SomeBones().size() * sizeof(BoneTransform));
    EXPECT_EQ(m_target->SkinnedMeshes().Count(), 2U);
    EXPECT_EQ(m_target->SkinnedMeshes().Uploads(), 2U);
    EXPECT_GT(Tests::ComparePictures(skinned, withoutTheMeshes).differingPixels, Draws * MeshPixels);
    ASSERT_EQ(skinned.size(), PictureBytes);
    ASSERT_EQ(expanded.size(), PictureBytes);
    const Tests::PictureDifference difference = Tests::ComparePictures(skinned, expanded);
    EXPECT_TRUE(Tests::IsWithin(difference, Tests::ParityTolerance)) << ::testing::PrintToString(difference);
    EXPECT_TRUE(m_sink.lines.empty());
}

// With no room for the frame's palettes, the skinned draw is drawn whole from its CPU expansion, and the failure is
// logged once, not every frame.
TEST_F(GpuSkinnedDrawTest, DrawsTheExpansionWhenThePaletteCannotGrow)
{
    MakeTarget({.largestPaletteBytes = NoRoomForAPalette});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Cases()[1]);
}

// A skinned shader that SDL does not make leaves SDL GPU without skinning, not without a backend: the target is made,
// says so once, and draws every skinned draw from its CPU expansion.
TEST_F(GpuSkinnedDrawTest, StartsWithoutSkinningWhenTheSkinnedShaderFails)
{
    MakeTarget({.makers = {.shader = RefusedShader}});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Cases()[1]);
}

// A skinned pipeline that SDL does not make is known at the flush, which draws its skinned draws from their CPU
// expansion, whole, instead of losing them at Present.
TEST_F(GpuSkinnedDrawTest, DrawsTheExpansionWhenASkinnedPipelineFails)
{
    MakeTarget({.makers = {.pipeline = RefusedPipeline}});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Cases()[1]);
}
} // namespace
} // namespace Client::Render::Gpu
