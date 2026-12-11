#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ITextureSlots.h"
#include "Render/ModelBatch.h"
#include "Render/ModelBatchParticleBackend.h"
#include "Render/ModelBatchParticleState.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureEnvMode.h"
#include "Render/TextureSlot.h"
#include "support/ParityPictures.h"
#include "support/TemporaryFolder.h"
#include "support/TestSquares.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// OpenGL and SDL GPU draw the same frames (ADR 0034): every sprite blend, every model blend with each of its
// switches, fog and GL_ADD, a depth clear between passes, the particles' materials and text, compared pixel by pixel.
namespace Client::Tests
{
namespace
{
using Data::Textures::LoadedTexture;
using Data::Textures::PixelFormat;
using Data::Textures::Sampling;
using Data::Textures::Texture;
using Render::Color;
using Render::ModelBlend;
using Render::ModelDrawState;
using Render::ModelVertex;
using Render::TextureSlot;
using Render::Frame::SceneCanvas;

// 4:3, as the original's screens, and small enough to compare quickly.
constexpr Core::PixelSize ParitySize{320, 240};
constexpr auto ParityWidth = static_cast<float>(ParitySize.width);
constexpr auto ParityHeight = static_cast<float>(ParitySize.height);
constexpr std::size_t RgbBytes = 3;
constexpr std::size_t PictureBytes =
    static_cast<std::size_t>(ParitySize.width) * static_cast<std::size_t>(ParitySize.height) * RgbBytes;

constexpr TextureSlot WhiteSlot{0x1};
// The same 4 × 4 texels sampled nearest and clamped, and linear and repeated.
constexpr TextureSlot CheckerSlot{0x2};
constexpr TextureSlot SmoothSlot{0x3};
constexpr int TexelSide = 4;
constexpr int RgbaBytes = 4;
constexpr std::uint8_t Opaque = 255;

// Colors, alphas above and below the alpha test's 0.25 (64 is just above it), and a transparent texel.
constexpr std::array<std::uint8_t, TexelSide * TexelSide * RgbaBytes> Texels{
    255, 0,   0,   255, 0,   255, 0,   200, 0,   0,   255, 128, 255, 255, 0,   64,  //
    0,   255, 255, 32,  255, 0,   255, 255, 128, 128, 128, 200, 30,  60,  90,  128, //
    250, 200, 150, 64,  10,  20,  30,  0,   90,  180, 45,  255, 200, 100, 50,  160, //
    64,  128, 192, 255, 192, 128, 64,  100, 15,  240, 120, 230, 255, 255, 255, 48,
};

constexpr Color White{};
constexpr Color Gray{.red = 0.5f, .green = 0.5f, .blue = 0.5f};
constexpr Color Green{.red = 0.1f, .green = 0.7f, .blue = 0.2f};
constexpr Color Blue{.red = 0.1f, .green = 0.2f, .blue = 0.9f};
// Above 1 in red, as the original's light: the shader clamps it.
constexpr Color Orange{.red = 1.4f, .green = 0.6f, .blue = 0.2f, .alpha = 0.7f};

LoadedTexture SolidWhite()
{
    return LoadedTexture{WhiteSlot.value,
                         {},
                         Texture{.width = 1,
                                 .height = 1,
                                 .textureWidth = 1,
                                 .textureHeight = 1,
                                 .format = PixelFormat::Rgba,
                                 .pixels = {Opaque, Opaque, Opaque, Opaque}}};
}

LoadedTexture TexelsIn(TextureSlot slot, Sampling sampling)
{
    return LoadedTexture{slot.value, sampling,
                         Texture{.width = TexelSide,
                                 .height = TexelSide,
                                 .textureWidth = TexelSide,
                                 .textureHeight = TexelSide,
                                 .format = PixelFormat::Rgba,
                                 .pixels = std::vector<std::uint8_t>(Texels.begin(), Texels.end())}};
}

// A pixel quad without flags: [left, right) × [bottom, top) with y up, the whole texture repeated `repeats` times.
Render::OriginalQuad PixelQuad(TextureSlot slot, float left, float bottom, float right, float top, float repeats = 1.0f)
{
    return Render::OriginalQuad{.slot = slot,
                                .x = left,
                                .y = ParityHeight - top,
                                .width = right - left,
                                .height = top - bottom,
                                .du = repeats,
                                .dv = repeats};
}

// A part of the viewport, from −1 to 1 across it and up it.
struct Area
{
    float left = -1.0f;
    float bottom = -1.0f;
    float right = 1.0f;
    float top = 1.0f;
};

// TestPass's square at depth −depth cut to `area`, with UVs from 0 to 1 over it: counterclockwise seen from the
// camera, or clockwise if `backFacing`.
void AddRectangle(Render::ModelBatch& batch, const ModelDrawState& state, const Area& area, float depth, Color color,
                  bool backFacing = false)
{
    std::array<ModelVertex, 4> corners{
        ModelVertex{glm::vec3{area.left * depth, area.bottom * depth, -depth}, glm::vec2{0.0f, 1.0f}, color},
        ModelVertex{glm::vec3{area.right * depth, area.bottom * depth, -depth}, glm::vec2{1.0f, 1.0f}, color},
        ModelVertex{glm::vec3{area.right * depth, area.top * depth, -depth}, glm::vec2{1.0f, 0.0f}, color},
        ModelVertex{glm::vec3{area.left * depth, area.top * depth, -depth}, glm::vec2{0.0f, 0.0f}, color}};
    if (backFacing)
    {
        std::swap(corners[1], corners[3]);
    }
    batch.SetState(state);
    batch.Triangle({corners[0], corners[1], corners[2]});
    batch.Triangle({corners[0], corners[2], corners[3]});
}

ModelDrawState OpaqueWhite()
{
    return ModelDrawState{.texture = WhiteSlot, .blend = ModelBlend::Opaque};
}

class FrameParityTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_targets.emplace(ParitySize);
        m_targets->Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        const std::array textures{SolidWhite(), TexelsIn(CheckerSlot, Sampling{}),
                                  TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear,
                                                                .wrap = Data::Textures::Wrap::Repeat})};
        const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    }

    void TearDown() override
    {
        if (m_targets.has_value())
        {
            m_targets->Close();
        }
    }

    // Both backends draw `frame`, which draws something, and their pictures are within ParityTolerance.
    void ExpectParity(const std::function<void(SceneCanvas&)>& frame)
    {
        const ParityPictures pictures = m_targets->Draw(frame);
        ASSERT_EQ(pictures.openGl.size(), PictureBytes);
        ASSERT_EQ(pictures.sdlGpu.size(), PictureBytes);
        EXPECT_NE(std::ranges::count(pictures.openGl, std::uint8_t{0}), static_cast<std::ptrdiff_t>(PictureBytes));
        const PictureDifference difference = ComparePictures(pictures.openGl, pictures.sdlGpu);
        EXPECT_TRUE(IsWithin(difference, ParityTolerance)) << ::testing::PrintToString(difference);
    }

    // Before the targets: the fonts read their file until the frames close.
    TemporaryFolder m_folder{"parity"};
    std::optional<ParityTargets> m_targets;
};

TEST(ComparePicturesTest, CountsTheDifferingPixels)
{
    const std::vector<std::uint8_t> first{10, 20, 30, 40, 50, 60, 70, 80, 90, 1, 2, 3};
    const std::vector<std::uint8_t> second{10, 20, 30, 40, 53, 60, 70, 80, 90, 11, 2, 0};

    EXPECT_EQ(ComparePictures(first, second),
              (PictureDifference{.differingPixels = 2, .largestChannelDifference = 10}));
}

// A picture that could not be read comes empty: it must not compare as equal.
TEST(ComparePicturesTest, APixelOnlyOneHasDiffersByTheWholeRange)
{
    const std::vector<std::uint8_t> read{10, 20, 30, 40, 50, 60};

    EXPECT_EQ(ComparePictures(read, {}), (PictureDifference{.differingPixels = 2, .largestChannelDifference = 255}));
}

constexpr Core::PixelSize SmallPicture{.width = 4, .height = 3};

// A black SmallPicture with the pixels at `indices`, counted along rows of 4, at `level` in every channel.
std::vector<std::uint8_t> SmallPictureWith(std::initializer_list<std::size_t> indices, std::uint8_t level)
{
    constexpr std::size_t Channels = 3;
    std::vector<std::uint8_t> picture(static_cast<std::size_t>(SmallPicture.width * SmallPicture.height) * Channels);
    for (const std::size_t index : indices)
    {
        std::fill_n(picture.begin() + static_cast<std::ptrdiff_t>(index * Channels), Channels, level);
    }
    return picture;
}

TEST(GroupsAboveOneLevelTest, CountsPixelsApartAsGroupsOfOne)
{
    EXPECT_EQ(GroupsAboveOneLevel(SmallPictureWith({}, 0), SmallPictureWith({0, 2, 11}, 9), SmallPicture),
              (DifferenceGroups{.pixels = 3, .largestGroup = 1}));
}

// Pixels 0, 5 and 10 run down a diagonal.
TEST(GroupsAboveOneLevelTest, JoinsDiagonalNeighbors)
{
    EXPECT_EQ(GroupsAboveOneLevel(SmallPictureWith({}, 0), SmallPictureWith({0, 5, 10}, 9), SmallPicture),
              (DifferenceGroups{.pixels = 3, .largestGroup = 3}));
}

TEST(GroupsAboveOneLevelTest, LeavesOutOneLevel)
{
    EXPECT_EQ(GroupsAboveOneLevel(SmallPictureWith({}, 0), SmallPictureWith({0, 1, 2}, 1), SmallPicture),
              DifferenceGroups{});
}

// Pixel 3 ends the first row and pixel 4 starts the second: they do not touch.
TEST(GroupsAboveOneLevelTest, DoesNotJoinTheEndsOfTwoRows)
{
    EXPECT_EQ(GroupsAboveOneLevel(SmallPictureWith({}, 0), SmallPictureWith({3, 4}, 9), SmallPicture),
              (DifferenceGroups{.pixels = 2, .largestGroup = 1}));
}

// A picture that could not be read comes empty: it differs everywhere.
TEST(GroupsAboveOneLevelTest, PicturesNotOfTheSizeDifferEverywhere)
{
    EXPECT_EQ(GroupsAboveOneLevel({}, SmallPictureWith({}, 0), SmallPicture),
              (DifferenceGroups{.pixels = 12, .largestGroup = 12}));
}

// 640 × 480 is 307,200 pixels: 768 of them may differ, in groups of up to IsolatedGroupPixels.
TEST(AreIsolatedTest, TakesSmallGroupsUpToTheirShareOfThePicture)
{
    constexpr Core::PixelSize Screen{.width = 640, .height = 480};

    EXPECT_TRUE(AreIsolated(DifferenceGroups{.pixels = 768, .largestGroup = IsolatedGroupPixels}, Screen));
    EXPECT_FALSE(AreIsolated(DifferenceGroups{.pixels = 769, .largestGroup = 1}, Screen));
    EXPECT_FALSE(AreIsolated(DifferenceGroups{.pixels = 9, .largestGroup = IsolatedGroupPixels + 1}, Screen));
}

// The textured background in the opaque blend, then the alpha blend with and without the alpha test, the additive
// one, an untextured quad and a rotated one, whose edges cross pixels at an angle.
TEST_F(FrameParityTest, SpritesInEveryBlend)
{
    ExpectParity(
        [](SceneCanvas& canvas)
        {
            Render::SpriteBatch& sprites = canvas.sprites;
            sprites.SetBlend(Render::BlendMode::Opaque);
            sprites.Quad(PixelQuad(CheckerSlot, 0, 0, ParityWidth, ParityHeight));
            sprites.SetBlend(Render::BlendMode::Alpha);
            sprites.SetColor(Color{.red = 1.0f, .green = 0.5f, .blue = 0.25f, .alpha = 0.8f});
            sprites.Quad(PixelQuad(SmoothSlot, 10, 130, 150, 230, 2.5f));
            sprites.SetBlend(Render::BlendMode::Additive);
            sprites.SetColor(Color{.red = 0.2f, .green = 0.6f, .blue = 0.9f, .alpha = 0.5f});
            sprites.Quad(PixelQuad(SmoothSlot, 170, 130, 310, 230));
            sprites.SetBlendWithoutAlphaTest();
            sprites.SetColor(Color{.red = 0.3f, .green = 0.3f, .blue = 1.0f, .alpha = 0.3f});
            sprites.Quad(PixelQuad(CheckerSlot, 10, 10, 150, 110));
            sprites.SetColor(Color{.red = 0.9f, .green = 0.9f, .blue = 0.1f, .alpha = 0.6f});
            sprites.ColorQuad(340, 300, 120, 60);
            sprites.SetBlend(Render::BlendMode::Alpha);
            sprites.SetColor(White);
            sprites.RotatedQuad(SmoothSlot, 520, 360, 140, 100, 30.0f);
        });
}

// One cell of ModelsInEveryBlendAndSwitch: the tested state on an orange square at 10, front facing in the top half
// and back facing in the bottom one, over a green background at 30. A gray square at 5 drawn before covers the left
// third (the depth test), and a blue one at 20 drawn after the right third (the depth write).
void DrawSwitchCell(SceneCanvas& canvas, const Render::ViewportRect& cell, const ModelDrawState& tested)
{
    constexpr float Third = 1.0f / 3.0f;
    constexpr float Band = 0.8f;
    canvas.models.Begin(TestPass(canvas.screen, cell));
    AddRectangle(canvas.models, OpaqueWhite(), Area{}, 30.0f, Green);
    AddRectangle(canvas.models, OpaqueWhite(), Area{.right = -Third}, 5.0f, Gray);
    AddRectangle(canvas.models, tested, Area{.left = -Band, .bottom = 0.0f, .right = Band, .top = Band}, 10.0f, Orange);
    AddRectangle(canvas.models, tested, Area{.left = -Band, .bottom = -Band, .right = Band, .top = 0.0f}, 10.0f, Orange,
                 true);
    AddRectangle(canvas.models, OpaqueWhite(), Area{.left = Third}, 20.0f, Blue);
    canvas.flushModels();
}

// The eight blends in columns, and in rows the eight combinations of culling, depth test and depth write.
TEST_F(FrameParityTest, ModelsInEveryBlendAndSwitch)
{
    constexpr std::array Blends{ModelBlend::Opaque,
                                ModelBlend::Alpha,
                                ModelBlend::Additive,
                                ModelBlend::Shadow,
                                ModelBlend::BlendedShadow,
                                ModelBlend::Subtractive,
                                ModelBlend::InverseColorAdditive,
                                ModelBlend::Multiplicative};
    constexpr int Switches = 8;
    constexpr int CellWidth = Render::ReferenceWidth / static_cast<int>(Blends.size());
    constexpr int CellHeight = Render::ReferenceHeight / Switches;
    ExpectParity(
        [&](SceneCanvas& canvas)
        {
            for (int row = 0; row < Switches; ++row)
            {
                for (std::size_t column = 0; column < Blends.size(); ++column)
                {
                    const ModelDrawState tested{.texture = CheckerSlot,
                                                .blend = Blends[column],
                                                .depthTest = (row & 2) != 0,
                                                .cullEnabled = (row & 1) != 0,
                                                .depthWrite = (row & 4) != 0};
                    const Render::ViewportRect cell{static_cast<int>(column) * CellWidth, row * CellHeight, CellWidth,
                                                    CellHeight};
                    DrawSwitchCell(canvas, cell, tested);
                }
            }
        });
}

// A floor from 3 to 60 units away under linear fog from 10 to 40, its left half modulated and its right half with
// GL_ADD, and the texture repeated across it. It widens with the distance as the view does, so nothing is clipped.
TEST_F(FrameParityTest, FogAndTextureAdd)
{
    constexpr float Near = 3.0f;
    constexpr float Far = 60.0f;
    constexpr float Floor = -2.0f;
    constexpr float Repeats = 6.0f;
    const auto floorHalf = [&](Render::ModelBatch& models, float left, float right, float u0, float u1)
    {
        const std::array<ModelVertex, 4> corners{
            ModelVertex{glm::vec3{left, Floor, -Near}, glm::vec2{u0, 0.0f}, Orange},
            ModelVertex{glm::vec3{right, Floor, -Near}, glm::vec2{u1, 0.0f}, Orange},
            ModelVertex{glm::vec3{right * Far / Near, Floor, -Far}, glm::vec2{u1, Repeats}, Green},
            ModelVertex{glm::vec3{left * Far / Near, Floor, -Far}, glm::vec2{u0, Repeats}, Green}};
        models.SetState(ModelDrawState{.texture = SmoothSlot, .blend = ModelBlend::Opaque, .cullEnabled = false});
        models.Triangle({corners[0], corners[1], corners[2]});
        models.Triangle({corners[0], corners[2], corners[3]});
    };
    ExpectParity(
        [&](SceneCanvas& canvas)
        {
            canvas.models.Begin(TestPass(canvas.screen));
            canvas.models.SetFog(Render::ModelFog{.color = {0.25f, 0.5f, 0.75f}, .start = 10.0f, .end = 40.0f});
            canvas.models.SetTextureEnv(Render::TextureEnvMode::Modulate);
            floorHalf(canvas.models, -Near, 0.0f, 0.0f, Repeats / 2.0f);
            canvas.models.SetTextureEnv(Render::TextureEnvMode::Add);
            floorHalf(canvas.models, 0.0f, Near, Repeats / 2.0f, Repeats);
            AddRectangle(canvas.models, ModelDrawState{.texture = CheckerSlot, .blend = ModelBlend::Alpha},
                         Area{.left = -0.5f, .bottom = 0.2f, .right = 0.5f, .top = 0.9f}, 25.0f, Blue);
            canvas.flushModels();
        });
}

// A red pass at 5 over the whole screen; a pass on the left half that clears the depth, whose green at 20 covers the
// red; and a pass over the whole screen without a clear, whose blue at 25 hides behind the green and covers the red,
// whose depth the clear dropped everywhere. The 2D goes over all of it.
TEST_F(FrameParityTest, DepthClearsBetweenPasses)
{
    ExpectParity(
        [](SceneCanvas& canvas)
        {
            constexpr Render::ViewportRect LeftHalf{0, 0, Render::ReferenceWidth / 2, Render::ReferenceHeight};
            canvas.models.Begin(TestPass(canvas.screen));
            AddRectangle(canvas.models, OpaqueWhite(), Area{}, 5.0f, Color{.red = 1.0f, .green = 0.0f, .blue = 0.0f});
            canvas.flushModels();
            Render::Pass3D clearing = TestPass(canvas.screen, LeftHalf);
            clearing.clearDepth = true;
            canvas.models.Begin(clearing);
            AddRectangle(canvas.models, OpaqueWhite(), Area{.right = 0.5f}, 20.0f, Green);
            canvas.flushModels();
            canvas.models.Begin(TestPass(canvas.screen));
            AddRectangle(canvas.models, OpaqueWhite(), Area{.bottom = -0.5f}, 25.0f, Blue);
            canvas.flushModels();
            canvas.sprites.SetColor(Gray);
            canvas.sprites.Quad(PixelQuad(CheckerSlot, 100, 60, 220, 180));
        });
}

// Two squares at depth 10 and 10.0001, the nearer one drawn first. OpenGL's window asks for 24 bits of depth
// (Platform::Sdl::GlDepthBits) and the GPU frame takes 24 where the device has them; at 16 bits, which EGL gives when
// asked for 16, both squares round to one depth, the depth test passes on equal, and the farther one covers the nearer.
TEST_F(FrameParityTest, NearlyCoplanarSquares)
{
    ExpectParity(
        [](SceneCanvas& canvas)
        {
            constexpr float NearDepth = 10.0f;
            constexpr float FarDepth = 10.0001f;
            canvas.models.Begin(TestPass(canvas.screen));
            AddRectangle(canvas.models, OpaqueWhite(), Area{}, NearDepth, Green);
            AddRectangle(canvas.models, OpaqueWhite(), Area{}, FarDepth, Blue);
            canvas.flushModels();
        });
}

// The particles' selectors: 0 the nearest texture, 1 the linear one; any other names none.
class ParticleSelectors final : public Render::ITextureSlots
{
public:
    [[nodiscard]] std::optional<TextureSlot> TextureSlotOf(std::uint32_t selector) const override
    {
        if (selector == 0)
        {
            return CheckerSlot;
        }
        if (selector == 1)
        {
            return SmoothSlot;
        }
        return std::nullopt;
    }
};

// One particle quad of `half` around (x, y) at depth −depth, in the backend's current material.
void ParticleQuad(Render::ModelBatchParticleBackend& backend, float x, float y, float depth, float half)
{
    const std::array<glm::vec2, 4> offsets{glm::vec2{-1.0f, -1.0f}, glm::vec2{1.0f, -1.0f}, glm::vec2{1.0f, 1.0f},
                                           glm::vec2{-1.0f, 1.0f}};
    EXPECT_TRUE(backend.Begin().HasValue());
    for (const glm::vec2& offset : offsets)
    {
        EXPECT_TRUE(backend.TexCoord((offset + 1.0f) / 2.0f).HasValue());
        EXPECT_TRUE(backend.Vertex(glm::vec3{x + offset.x * half, y + offset.y * half, -depth}).HasValue());
    }
    EXPECT_TRUE(backend.End().HasValue());
}

// The additive, alpha, subtractive and blended families over an opaque wall, and a world quad moved with the matrix.
void DrawParticles(SceneCanvas& canvas, const Render::ITextureSlots& selectors)
{
    constexpr float Wall = 30.0f;
    canvas.models.Begin(TestPass(canvas.screen));
    AddRectangle(canvas.models, ModelDrawState{.texture = CheckerSlot, .blend = ModelBlend::Opaque}, Area{}, Wall,
                 Gray);
    Render::ModelBatchParticleBackend backend(std::ref(canvas.models), std::cref(selectors),
                                              Render::ModelBatchParticleState::ForModelPass());
    EXPECT_TRUE(backend.Additive().HasValue());
    EXPECT_TRUE(backend.BindTexture(1).HasValue());
    EXPECT_TRUE(backend.Color4(Color{.red = 0.8f, .green = 0.4f, .blue = 0.1f, .alpha = 1.0f}).HasValue());
    ParticleQuad(backend, -10.0f, 6.0f, 20.0f, 5.0f);
    EXPECT_TRUE(backend.AlphaWriteDepth().HasValue());
    EXPECT_TRUE(backend.BindTexture(0).HasValue());
    ParticleQuad(backend, 10.0f, 6.0f, 20.0f, 5.0f);
    EXPECT_TRUE(backend.SubtractivePrefix().HasValue());
    EXPECT_TRUE(backend.Helper6208f0().HasValue());
    EXPECT_TRUE(backend.Helper6208b0().HasValue());
    EXPECT_TRUE(backend.SubtractiveTail().HasValue());
    EXPECT_TRUE(backend.Color3(glm::vec3{0.3f, 0.6f, 0.9f}).HasValue());
    ParticleQuad(backend, -10.0f, -6.0f, 20.0f, 5.0f);
    EXPECT_TRUE(backend.BlendedPrefix().HasValue());
    EXPECT_TRUE(backend.Helper6208f0().HasValue());
    EXPECT_TRUE(backend.Helper6208b0().HasValue());
    EXPECT_TRUE(backend.BlendedTail().HasValue());
    EXPECT_TRUE(backend.BindTexture(1).HasValue());
    EXPECT_TRUE(backend.Color4(Color{.red = 0.2f, .green = 1.0f, .blue = 0.5f, .alpha = 0.6f}).HasValue());
    ParticleQuad(backend, 10.0f, -6.0f, 20.0f, 5.0f);
    const std::array<glm::vec3, 4> corners{glm::vec3{-3.0f, -3.0f, 0.0f}, glm::vec3{3.0f, -3.0f, 0.0f},
                                           glm::vec3{3.0f, 3.0f, 0.0f}, glm::vec3{-3.0f, 3.0f, 0.0f}};
    const std::array<glm::vec2, 4> uv{glm::vec2{0, 1}, glm::vec2{1, 1}, glm::vec2{1, 0}, glm::vec2{0, 0}};
    EXPECT_TRUE(backend.PushMatrix().HasValue());
    EXPECT_TRUE(backend.Translate(2.0f, 1.0f, -15.0f).HasValue());
    EXPECT_TRUE(backend.DrawWorldQuad(corners, uv).HasValue());
    EXPECT_TRUE(backend.PopMatrix().HasValue());
    canvas.flushModels();
}

TEST_F(FrameParityTest, Particles)
{
    const ParticleSelectors selectors;
    ExpectParity([&](SceneCanvas& canvas) { DrawParticles(canvas, selectors); });
}

// SceneText's letters, from the minimal font, in each font kind, with and without a background, and in the additive
// blend.
TEST_F(FrameParityTest, Text)
{
    using Render::PackedColor;
    using Render::Text::FontKind;
    using Render::Text::TextColors;
    using Render::Text::TextStyle;
    ExpectParity(
        [](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(PixelQuad(SmoothSlot, 0, 0, ParityWidth, ParityHeight));
            canvas.sprites.SetBlend(Render::BlendMode::Alpha);
            canvas.text.Draw(20, 20, "MuRet 1.02 _ abc", TextStyle{FontKind::Normal, TextColors{}});
            canvas.text.Draw(20, 80, "Lorencia",
                             TextStyle{FontKind::Bold, TextColors{PackedColor{0xff20c0ff}, PackedColor{0x80000000}}});
            canvas.text.Draw(20, 160, "Noria", TextStyle{FontKind::BigBold, TextColors{PackedColor{0xc0ffffff}}});
            canvas.sprites.SetBlend(Render::BlendMode::Additive);
            canvas.text.Draw(300, 300, "Devias", TextStyle{FontKind::Normal, TextColors{PackedColor{0xff4080ff}}});
        });
}
} // namespace
} // namespace Client::Tests
