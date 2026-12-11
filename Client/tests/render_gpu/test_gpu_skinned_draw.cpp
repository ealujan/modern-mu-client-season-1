#include "Render/Gpu/GpuFrameTarget.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Models/Model.h"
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
#include "Render/RenderScale.h"
#include "Render/ScreenLayout.h"
#include "Render/Skin/SkinnedCorners.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GpuTestContext.h"
#include "support/PictureDifference.h"
#include "support/RecordingSink.h"
#include "support/SkinnedScenes.h"
#include "support/TestSquares.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gpu.h>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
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
using Math::BoneTransform;
using Tests::SkinnedCase;

// 4:3, small enough to compare quickly.
constexpr Core::PixelSize Screen{160, 120};
constexpr std::size_t RgbBytes = 3;
constexpr std::size_t PictureBytes =
    static_cast<std::size_t>(Screen.width) * static_cast<std::size_t>(Screen.height) * RgbBytes;
constexpr auto FrameClock = std::chrono::milliseconds{40};
// Not black, so that the blends have something under them.
constexpr glm::vec3 Background{0.2f, 0.3f, 0.4f};
constexpr std::size_t CornersPerTriangle = 3;
// A palette's bone is three rows of four floats: a limit below one bone leaves no room for any palette.
constexpr std::size_t NoRoomForAPalette = 32;
// The mesh changes more than a fortieth of the view (from 977 to 1908 pixels of 19200 on lavapipe), so that the parity
// is measured over a mesh and not over a few pixels.
constexpr std::size_t ViewFractionOfTheMesh = 40;
constexpr std::size_t MeshPixels =
    static_cast<std::size_t>(Screen.width) * static_cast<std::size_t>(Screen.height) / ViewFractionOfTheMesh;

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
        const std::array textures{Tests::SkinnedSolidWhite(), Tests::SkinnedSmoothTexels()};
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
        return DrawFrame([&](ModelBatch& models)
                         { Tests::RecordCase(models, Tests::TestPass(Screen), m_mesh, skinned); });
    }

    // The same frame with the skinned draw as the triangles its CPU expansion writes.
    [[nodiscard]] std::vector<std::uint8_t> DrawExpanded(const SkinnedCase& skinned)
    {
        return DrawFrame(
            [&](ModelBatch& models)
            {
                ModelBatch recorded;
                Tests::RecordCase(recorded, Tests::TestPass(Screen), m_mesh, skinned);
                ExpandSkinnedDraws(recorded, models);
            });
    }

    // The case's frame with no skinned draw in it.
    [[nodiscard]] std::vector<std::uint8_t> DrawWithoutTheMesh()
    {
        return DrawFrame([](ModelBatch& models) { Tests::RecordWithoutTheMesh(models, Tests::TestPass(Screen)); });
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
    Mesh m_mesh = Tests::SomeMesh();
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

INSTANTIATE_TEST_SUITE_P(EveryFormulaAndState, GpuSkinnedDrawCaseTest, ::testing::ValuesIn(Tests::SkinnedCases()),
                         [](const ::testing::TestParamInfo<SkinnedCase>& instance) { return instance.param.name; });

// The corners go up the first time the mesh is drawn; the next frame draws them from the GPU.
TEST_F(GpuSkinnedDrawTest, UploadsAMeshOnce)
{
    MakeTarget();
    if (HasFatalFailure())
        return;
    const SkinnedCase lit = Tests::SkinnedCases()[1];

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
    const SkinnedCase lit = Tests::SkinnedCases()[1];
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
        [&](ModelBatch& models) { Tests::RecordTwoMeshes(models, Tests::TestPass(Screen), m_mesh); },
        [&](ModelBatch& models) { Tests::RecordAgainBelow(models, m_mesh); }};
    const std::array<std::function<void(ModelBatch&)>, 2> expandedFlushes{
        [&](ModelBatch& models)
        {
            ModelBatch recorded;
            Tests::RecordTwoMeshes(recorded, Tests::TestPass(Screen), m_mesh);
            ExpandSkinnedDraws(recorded, models);
        },
        [&](ModelBatch& models)
        {
            ModelBatch recorded;
            recorded.Begin(models.Pass(), false);
            Tests::RecordAgainBelow(recorded, m_mesh);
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
    EXPECT_EQ(counts.paletteBytes, Draws * Tests::SomeBones().size() * sizeof(BoneTransform));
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

    ExpectTheExpansionTwice(Tests::SkinnedCases()[1]);
}

// A skinned shader that SDL does not make leaves SDL GPU without skinning, not without a backend: the target is made,
// says so once, and draws every skinned draw from its CPU expansion.
TEST_F(GpuSkinnedDrawTest, StartsWithoutSkinningWhenTheSkinnedShaderFails)
{
    MakeTarget({.makers = {.shader = RefusedShader}});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Tests::SkinnedCases()[1]);
}

// A skinned pipeline that SDL does not make is known at the flush, which draws its skinned draws from their CPU
// expansion, whole, instead of losing them at Present.
TEST_F(GpuSkinnedDrawTest, DrawsTheExpansionWhenASkinnedPipelineFails)
{
    MakeTarget({.makers = {.pipeline = RefusedPipeline}});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Tests::SkinnedCases()[1]);
}
} // namespace
} // namespace Client::Render::Gpu
