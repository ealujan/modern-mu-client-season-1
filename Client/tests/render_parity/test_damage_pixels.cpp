#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Kernel/GameTailDrawingPrimitives.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ModelBatch.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/DamageDocuments.h"
#include "support/DamageScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The damage numbers drawn by season1's document are the recorded quads drawn by the model batch, pixel for pixel: each
// recorded state, over black and over a lit background, on OpenGL and on SDL GPU, and at each render scale (which only
// SDL GPU has: the numbers are drawn inside the scene). One state at one scale differs, by no more than HundredAt97.
namespace Client::Tests
{
namespace
{
constexpr std::array Scales{100, 75, 50, 67, 97};
// The capped screen takes two more: at them the world's viewport starts over half a row down the scaled frame, where
// the card leaves that row out and a scissor rounded down would keep it.
constexpr std::array CutScales{90, 99};
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 6;

// What SDL GPU may differ by, accepted (ADR 0036): at 97 % on 1920 x 1080 the hundred numbers one over another of
// `cien` put digit sides where the document's extra rounding (through the screen's pixels) lands on the other side.
constexpr PictureDifference HundredAt97{.differingPixels = 10, .largestChannelDifference = 22};

PictureDifference AcceptedOnSdlGpu(const DamageRecord& record, int scale)
{
    const bool accepted = record.name == "cien" && record.screen == DamageScreens[1] && scale == 97;
    return accepted ? HundredAt97 : PictureDifference{};
}

// The frame behind the numbers: black, or a color.
void DrawTheBackground(Render::Frame::SceneCanvas& canvas, bool lit)
{
    if (lit)
    {
        canvas.sprites.SetColor({0.55f, 0.65f, 0.75f, 1.0f});
        canvas.sprites.ColorQuad(0.0f, 0.0f, static_cast<float>(Render::ReferenceWidth),
                                 static_cast<float>(Render::ReferenceHeight));
        canvas.flushSprites();
        canvas.sprites.SetColor({1.0f, 1.0f, 1.0f, 1.0f});
    }
}

// What the ported drawing gave the model batch: the recorded quads with its state.
void DrawThePorted(Render::Frame::SceneCanvas& canvas, const DamageRecord& record)
{
    Render::ModelBatch& batch = canvas.models;
    batch.Begin(record.input.pass);
    batch.SetFog(record.input.fog);
    batch.SetTextureEnv(record.in.textureEnv);
    Kernel::TailDrawing::Blend(batch, Render::ModelBlend::Alpha);
    auto state = batch.State();
    state.depthTest = false;
    batch.ApplyState(state);
    for (const DamageQuad& quad : record.quads)
    {
        state = batch.State();
        state.texture = Render::TextureSlot{1};
        state.space = Render::ModelCoordinateSpace::Eye;
        batch.ApplyOperation(state, Render::ModelStateOperation::Binding);
        Kernel::TailDrawing::Quad(batch, quad);
    }
    canvas.flushModels();
}

// Whether the case shows over black: a glyph over the alpha test whose color the fog did not take whole.
bool ShowsSomething(const DamageRecord& record)
{
    const Combat::DamageView view = ViewOfTheRecord(record);
    return std::ranges::any_of(view.glyphs,
                               [](const Combat::DamageGlyphView& glyph)
                               {
                                   const Render::Color& tint = glyph.tint;
                                   return tint.alpha > 0.25f && tint.red + tint.green + tint.blue > 0.0f;
                               });
}

struct Parity
{
    ParityTargets& targets;
    DamageDocuments& documents;
};

void ExpectTheSameFrames(const Parity& parity, const DamageRecord& record, bool lit, int scale)
{
    parity.documents.Show(ViewOfTheRecord(record), record.input.pass.viewport);
    const std::vector<GuiPiece> pieces = PiecesOf(parity.documents.skinned.list);
    std::vector<Data::Textures::LoadedTexture> textures = UploadedTo(parity.documents.skinned.store);
    textures.insert(textures.end(), parity.documents.art.Loaded().begin(), parity.documents.art.Loaded().end());
    ASSERT_TRUE(parity.targets.Load(textures).HasValue());

    const ParityPictures ported = parity.targets.Draw(
        [&](Render::Frame::SceneCanvas& canvas)
        {
            DrawTheBackground(canvas, lit);
            DrawThePorted(canvas, record);
            canvas.endScene();
        });
    const ParityPictures drawn = parity.targets.Draw(
        [&](Render::Frame::SceneCanvas& canvas)
        {
            DrawTheBackground(canvas, lit);
            DrawAtTheGuisPoint(pieces, canvas);
            canvas.endScene();
        });
    EXPECT_EQ(ComparePictures(drawn.openGl, ported.openGl), PictureDifference{}) << "OpenGL";
    const PictureDifference onSdlGpu = ComparePictures(drawn.sdlGpu, ported.sdlGpu);
    EXPECT_TRUE(IsWithin(onSdlGpu, AcceptedOnSdlGpu(record, scale)))
        << "SDL GPU: " << ::testing::PrintToString(onSdlGpu);
    // A black picture would be "identical" too.
    if (!lit && ShowsSomething(record))
    {
        EXPECT_NE(std::ranges::count(ported.openGl, std::uint8_t{0}),
                  static_cast<std::ptrdiff_t>(ported.openGl.size()));
        EXPECT_NE(std::ranges::count(ported.sdlGpu, std::uint8_t{0}),
                  static_cast<std::ptrdiff_t>(ported.sdlGpu.size()));
    }
}

class DamagePixelsTest : public GoldenDataTest,
                         public ::testing::WithParamInterface<std::tuple<Core::PixelSize, std::size_t>>
{
protected:
    TemporaryFolder m_folder{"damage-pixels"};
};

TEST_P(DamagePixelsTest, EachNumberHasThePortedPixels)
{
    const auto& [screen, first] = GetParam();
    std::vector<DamageRecord> records;
    std::size_t index = 0;
    for (DamageRecord& record : ReadDamageRecords())
    {
        if (record.screen == screen && index++ % Batches == first)
            records.push_back(std::move(record));
    }
    ParityTargets targets(screen);
    targets.Open(TinyFonts(m_folder.Path()));
    if (IsSkipped() || HasFatalFailure())
        return;
    DamageDocuments documents(screen);
    ASSERT_NE(documents.window, nullptr);
    std::vector<int> scales(Scales.begin(), Scales.end());
    if (screen == CappedViewportScreen)
        scales.insert(scales.end(), CutScales.begin(), CutScales.end());
    for (const int scale : scales)
    {
        targets.SdlGpu().SetSceneScale(scale, 0);
        for (const DamageRecord& record : records)
        {
            SCOPED_TRACE(std::format("{} at {} %", record.name, scale));
            ExpectTheSameFrames({targets, documents}, record, false, scale);
            ExpectTheSameFrames({targets, documents}, record, true, scale);
        }
    }
    targets.Close();
}

INSTANTIATE_TEST_SUITE_P(Batch, DamagePixelsTest,
                         ::testing::Combine(::testing::Values(DamageScreens[0], DamageScreens[1]),
                                            ::testing::Range(std::size_t{0}, Batches)),
                         [](const auto& batch) {
                             return std::format("At{}Batch{}", std::get<0>(batch.param).width,
                                                std::get<1>(batch.param));
                         });

// The capped viewport's one state.
INSTANTIATE_TEST_SUITE_P(Capped, DamagePixelsTest,
                         ::testing::Combine(::testing::Values(CappedViewportScreen), ::testing::Values(std::size_t{0})),
                         [](const auto&) { return std::string("At1280"); });
} // namespace
} // namespace Client::Tests
