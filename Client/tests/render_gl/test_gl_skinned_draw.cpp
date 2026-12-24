#include "Render/Gl/GlFrameTarget.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Models/Model.h"
#include "Math/HalfLifeMath.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Frame/FrameCounts.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Frame/SceneText.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/GlScreenReader.h"
#include "Render/Gl/GlSkinnedMeshes.h"
#include "Render/Gl/GlSkinnedModelProgram.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ScreenLayout.h"
#include "Render/Skin/SkinnedCorners.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GlTestContext.h"
#include "support/PictureDifference.h"
#include "support/RecordingSink.h"
#include "support/SkinnedScenes.h"
#include "support/TestSquares.h"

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
#include <span>
#include <string>
#include <utility>
#include <vector>

// OpenGL skins a skinned draw in its vertex shader and draws what the CPU expansion of the same draw
// (Render::ExpandSkinnedDraws) draws: every formula, lit and unlit, with a UV shift, culling, fog and the blends. The
// same cases as SDL GPU's (render_gpu/test_gpu_skinned_draw.cpp).
namespace Client::Render::Gl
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
// The backdrop's two triangles and the corner triangle.
constexpr std::size_t BackdropAndCorner = 9;
// A palette's bone is three rows of four floats: a limit below one bone leaves no room for any palette.
constexpr std::size_t NoRoomForAPalette = 32;
// The mesh changes more than a fortieth of the view, so that the parity is measured over a mesh and not over a few
// pixels.
constexpr std::size_t ViewFractionOfTheMesh = 40;
constexpr std::size_t MeshPixels =
    static_cast<std::size_t>(Screen.width) * static_cast<std::size_t>(Screen.height) / ViewFractionOfTheMesh;

// A skinned program that GL would not make.
Core::Expected<GlSkinnedModelProgram, std::string> RefusedProgram(const Platform::Sdl::GlFunctions&)
{
    return Core::Unexpected(std::string("la prueba no deja crear el programa"));
}

// The draws a renderer asks GL for, forwarded to `s_drawForward`.
const Platform::Sdl::GlFunctions* s_drawForward = nullptr;
std::vector<std::pair<GLint, GLsizei>> s_draws;
void GLAPIENTRY RecordDraw(GLenum mode, GLint first, GLsizei count)
{
    s_draws.emplace_back(first, count);
    s_drawForward->drawArrays(mode, first, count);
}

class GlSkinnedDrawTest : public Tests::GlTest
{
protected:
    void SetUp() override
    {
        GlTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
            return;
        Core::Expected<GlFramebuffer, std::string> framebuffer =
            GlFramebuffer::Create(Gl(), Screen.width, Screen.height);
        ASSERT_TRUE(framebuffer.HasValue()) << framebuffer.Error();
        m_framebuffer.emplace(std::move(framebuffer).Value());
        m_textures.emplace(Gl());
        const std::array textures{Tests::SkinnedSolidWhite(), Tests::SkinnedSmoothTexels()};
        const Core::Expected<void, std::string> loaded = m_textures->Load(textures);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    }

    // No test may leave a GL error, and the frame target dies before the table and the framebuffer.
    void TearDown() override
    {
        if (m_context)
        {
            EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
        }
        m_target.reset();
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
    void MakeTarget(const GlSkinningOptions& skinning = {})
    {
        auto target = GlFrameTarget::Create(Gl(), *m_textures, Fonts(), [] { return Screen; }, [] {}, m_log, skinning);
        ASSERT_TRUE(target.HasValue()) << target.Error();
        m_target = std::move(target).Value();
        m_target->SetBackground(Background);
    }

    // A frame whose 3D pass `record` writes, presented and read.
    [[nodiscard]] std::vector<std::uint8_t> DrawFrame(const std::function<void(ModelBatch&)>& record)
    {
        const std::array flushes{record};
        return DrawFlushes(flushes);
    }

    // A frame whose 3D pass each of `flushes` writes in turn, each flushed after it, presented and read.
    [[nodiscard]] std::vector<std::uint8_t> DrawFlushes(std::span<const std::function<void(ModelBatch&)>> flushes)
    {
        Frame::SceneCanvas& canvas = m_target->BeginFrame(FrameClock);
        for (const std::function<void(ModelBatch&)>& record : flushes)
        {
            record(canvas.models);
            canvas.flushModels();
        }
        m_target->Present();
        return GlScreenReader(Gl()).ReadTheScreen(Screen);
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
    // expansion's, each corner is a vertex of the frame, and no mesh goes up to a VBO.
    void ExpectTheExpansionTwice(const SkinnedCase& skinned)
    {
        const std::vector<std::uint8_t> first = DrawSkinned(skinned);
        const std::vector<std::uint8_t> again = DrawSkinned(skinned);
        const Frame::FrameCounts counts = m_target->TakeCounts();
        const std::vector<std::uint8_t> expanded = DrawExpanded(skinned);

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

    // After GlTest's context, so that they die before it.
    std::optional<GlFramebuffer> m_framebuffer;
    std::optional<TextureTable> m_textures;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    std::unique_ptr<GlFrameTarget> m_target;
    Mesh m_mesh = Tests::SomeMesh();
};

class GlSkinnedDrawCaseTest : public GlSkinnedDrawTest, public ::testing::WithParamInterface<SkinnedCase>
{
};

// The shader's frame uploads no vertex of the skinned draw, and its pixels are the expansion's within ParityTolerance.
TEST_P(GlSkinnedDrawCaseTest, DrawsLikeTheExpansion)
{
    MakeTarget();
    if (HasFatalFailure())
        return;

    const std::vector<std::uint8_t> skinned = DrawSkinned(GetParam());
    const Frame::FrameCounts skinnedCounts = m_target->TakeCounts();
    const std::vector<std::uint8_t> expanded = DrawExpanded(GetParam());
    const Frame::FrameCounts expandedCounts = m_target->TakeCounts();
    const std::vector<std::uint8_t> withoutTheMesh = DrawWithoutTheMesh();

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

INSTANTIATE_TEST_SUITE_P(EveryFormulaAndState, GlSkinnedDrawCaseTest, ::testing::ValuesIn(Tests::SkinnedCases()),
                         [](const ::testing::TestParamInfo<SkinnedCase>& instance) { return instance.param.name; });

// The corners go up the first time the mesh is drawn; the next frame draws them from the VBO.
TEST_F(GlSkinnedDrawTest, UploadsAMeshOnce)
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
TEST_F(GlSkinnedDrawTest, EvictsAMeshUnusedFor600Frames)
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
// palette's rows, and the program goes from the skinned draws to the plain ones and back.
TEST_F(GlSkinnedDrawTest, DrawsEachDrawWithItsOwnPaletteRows)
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

// With no room for the flush's palettes, the skinned draw is drawn whole from its CPU expansion, and the failure is
// logged once, not every frame.
TEST_F(GlSkinnedDrawTest, DrawsTheExpansionWhenThePaletteCannotGrow)
{
    MakeTarget({.largestPaletteBytes = NoRoomForAPalette});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Tests::SkinnedCases()[1]);
}

// A skinned program that GL does not make (it does not compile, or lacks a uniform) leaves OpenGL without skinning, not
// without a backend: the target is made, says so once, and draws every skinned draw from its CPU expansion.
TEST_F(GlSkinnedDrawTest, StartsWithoutSkinningWhenTheSkinnedShaderFails)
{
    MakeTarget({.makeProgram = RefusedProgram});
    if (HasFatalFailure())
        return;

    ExpectTheExpansionTwice(Tests::SkinnedCases()[1]);
}

// GlModelRenderer without the skinned meshes leaves a skinned draw out, as ExpandSkinnedDraws leaves out one it cannot
// expand: its range, whose corners are not in the batch, never reaches glDrawArrays.
TEST_F(GlSkinnedDrawTest, TheRendererWithoutMeshesLeavesASkinnedDrawOut)
{
    Platform::Sdl::GlFunctions functions = Gl();
    functions.drawArrays = RecordDraw;
    Core::Expected<GlModelRenderer, std::string> renderer = GlModelRenderer::Create(functions);
    ASSERT_TRUE(renderer.HasValue()) << renderer.Error();
    ModelBatch batch;
    Tests::RecordCase(batch, Tests::TestPass(Screen), m_mesh, Tests::SkinnedCases()[1]);
    s_drawForward = &Gl();
    s_draws.clear();

    renderer.Value().Draw(batch, *m_textures, m_log);
    s_drawForward = nullptr;

    constexpr std::array<std::pair<GLint, GLsizei>, 2> BackdropThenCorner{{{0, 6}, {6, 3}}};
    EXPECT_TRUE(std::ranges::equal(s_draws, BackdropThenCorner));
    EXPECT_TRUE(m_sink.lines.empty());
}
} // namespace
} // namespace Client::Render::Gl
