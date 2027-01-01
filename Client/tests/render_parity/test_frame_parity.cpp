#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Tables/GameData.h"
#include "Data/Models/Model.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/BarWindows.h"
#include "Gui/InventoryWindows.h"
#include "Ui/NoticeWindow.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/LoadingViews.h"
#include "Gui/LoadingWindows.h"
#include "Gui/LoginWindows.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionViews.h"
#include "Gui/SelectionWindows.h"
#include "Ui/MenuBar.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/ITextureSlots.h"
#include "Render/UiImage.h"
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
#include "Hud/BarView.h"
#include "Hud/InventoryView.h"
#include "Render/CanvasTransform.h"
#include "support/SkinDocuments.h"
#include "support/BarScenes.h"
#include "support/GuiPieces.h"
#include "support/InventoryScenes.h"
#include "support/InventoryViews.h"
#include "Chat/ChatViews.h"
#include "support/ChatDocuments.h"
#include "support/ChatScenes.h"
#include "support/CharacterDocuments.h"
#include "support/PartyDocuments.h"
#include "support/PetDocuments.h"
#include "support/QuestDocuments.h"
#include "support/PartyPieces.h"
#include "support/PartyScenes.h"
#include "support/BarArt.h"
#include "support/FriendDocuments.h"
#include "support/FriendScenes.h"
#include "support/GuildDocuments.h"
#include "support/GuildScenes.h"
#include "support/MessageDocuments.h"
#include "support/HeadDocuments.h"
#include "support/HudNoticeDocuments.h"
#include "support/HudNoticeScenes.h"
#include "Render/ScreenLayout.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/SkinnedScenes.h"
#include "support/TemporaryFolder.h"
#include "support/TestSquares.h"
#include "support/GoldenDir.h"
#include "Guild/GuildView.h"
#include "support/CharacterScenes.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "Hud/GameInventoryHud.h"
#include "Ui/UiCanvas.h"
#include "Items/UiItemDrawing.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// OpenGL and SDL GPU draw the same frames (ADR 0034): every sprite blend, every model blend with each of its
// switches, fog and GL_ADD, a depth clear between passes, the particles' materials, text, the GUI's list and a game
// frame with the bar's documents, compared pixel by pixel.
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
// The GUI's images, in its own slot range: the same texels sampled nearest and linear.
constexpr TextureSlot GuiNearestSlot = Render::FirstGuiImageTextureSlot;
constexpr TextureSlot GuiLinearSlot{static_cast<std::uint16_t>(Render::FirstGuiImageTextureSlot.value + 1)};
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
                                                                .wrap = Data::Textures::Wrap::Repeat}),
                                  TexelsIn(GuiNearestSlot, Sampling{}),
                                  TexelsIn(GuiLinearSlot, Sampling{.filter = Data::Textures::Filter::Linear})};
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

// Each skinned case of support/SkinnedScenes.h in a cell of a grid with a row for every four, then a cell with two
// palettes in one flush, where the second draw's rows do not start at 0. `withTheMeshes` false draws the same cells
// without the skinned draws.
void DrawSkinnedCells(SceneCanvas& canvas, const Data::Models::Mesh& mesh, bool withTheMeshes)
{
    constexpr int Columns = 4;
    constexpr int CellWidth = Render::ReferenceWidth / Columns;
    const std::vector<SkinnedCase> cases = SkinnedCases();
    const int rows = static_cast<int>(cases.size()) / Columns + 1;
    const int cellHeight = Render::ReferenceHeight / rows;
    for (std::size_t cell = 0; cell <= cases.size(); ++cell)
    {
        const auto column = static_cast<int>(cell) % Columns;
        const auto row = static_cast<int>(cell) / Columns;
        const Render::Pass3D pass =
            TestPass(canvas.screen, Render::ViewportRect{column * CellWidth, row * cellHeight, CellWidth, cellHeight});
        if (!withTheMeshes)
            RecordWithoutTheMesh(canvas.models, pass);
        else if (cell < cases.size())
            RecordCase(canvas.models, pass, mesh, cases[cell]);
        else
            RecordTwoMeshes(canvas.models, pass, mesh);
        canvas.flushModels();
    }
}

// OpenGL and SDL GPU skin the same draws in their vertex shaders, with the same operations in the same order: every
// formula lit and unlit with a UV shift, a bone scale at 1 and not, culling, fog and the blends draw the same pixels,
// not just within ParityTolerance.
TEST_F(FrameParityTest, SkinnedModelsInEveryFormula)
{
    m_targets->RequireVulkanConventions();
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    const Data::Models::Mesh mesh = SomeMesh();
    constexpr std::size_t MeshPixelsAtLeast = 300;

    const ParityPictures skinned = m_targets->Draw([&](SceneCanvas& canvas) { DrawSkinnedCells(canvas, mesh, true); });
    const ParityPictures withoutTheMeshes =
        m_targets->Draw([&](SceneCanvas& canvas) { DrawSkinnedCells(canvas, mesh, false); });

    ASSERT_EQ(skinned.openGl.size(), PictureBytes);
    ASSERT_EQ(skinned.sdlGpu.size(), PictureBytes);
    EXPECT_GT(ComparePictures(skinned.openGl, withoutTheMeshes.openGl).differingPixels,
              (SkinnedCases().size() + 1) * MeshPixelsAtLeast);
    EXPECT_EQ(ComparePictures(skinned.openGl, skinned.sdlGpu), PictureDifference{});
}

// A vertex color from its bytes, over 255 as the GUI read them before its colors were floats.
constexpr glm::vec4 PackedGuiColor(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
{
    constexpr float MaxByte = 255.0f;
    return {static_cast<float>(red) / MaxByte, static_cast<float>(green) / MaxByte, static_cast<float>(blue) / MaxByte,
            static_cast<float>(alpha) / MaxByte};
}

// Two triangles over [left, right) x [top, bottom) in pixels from the top left, the texture over all of it.
Render::GuiMeshId AddGuiRectangle(Render::GuiDrawList& list, float left, float top, float right, float bottom,
                                  glm::vec4 color)
{
    return list.AddMesh({{{left, top}, color, {0, 0}},
                         {{right, top}, color, {1, 0}},
                         {{right, bottom}, color, {1, 1}},
                         {{left, bottom}, color, {0, 1}}},
                        {0, 1, 2, 0, 2, 3});
}

Render::GuiDrawCommand GuiCommand(Render::GuiMeshId mesh, glm::vec2 translation,
                                  std::optional<TextureSlot> texture = std::nullopt,
                                  std::optional<Render::GuiScissor> scissor = std::nullopt)
{
    Render::GuiDrawCommand command;
    command.mesh = mesh;
    command.translation = translation;
    command.texture = texture;
    command.scissor = scissor;
    return command;
}

// OpenGL and SDL GPU draw a GUI list with the same arithmetic: a textured quad of each filter, tinted by a
// premultiplied color and moved by its translation, a scissored one, and half-alpha triangles that cross pixels at an
// angle, over a sprite background drawn before the GUI's point of the frame. Not a pixel differs.
TEST_F(FrameParityTest, GuiDrawListGivesTheSamePixelsOnBothBackends)
{
    m_targets->RequireVulkanConventions();
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    const auto background = [](SceneCanvas& canvas)
    {
        canvas.sprites.SetBlend(Render::BlendMode::Opaque);
        canvas.sprites.Quad(PixelQuad(SmoothSlot, 0, 0, ParityWidth, ParityHeight));
        canvas.flushSprites();
    };
    const ParityPictures pictures = m_targets->Draw(
        [&](SceneCanvas& canvas)
        {
            background(canvas);
            Render::GuiDrawList& gui = canvas.gui;
            const Render::GuiMeshId nearest = AddGuiRectangle(gui, 0, 0, 120, 90, PackedGuiColor(255, 200, 160, 255));
            const Render::GuiMeshId linear = AddGuiRectangle(gui, 0, 0, 120, 90, PackedGuiColor(128, 255, 64, 255));
            const Render::GuiMeshId wide = AddGuiRectangle(gui, 0, 0, 200, 120, PackedGuiColor(60, 90, 160, 160));
            const Render::GuiMeshId triangle = gui.AddMesh({{{10, 5}, PackedGuiColor(128, 0, 0, 128), {0, 0}},
                                                            {{150.5f, 40}, PackedGuiColor(0, 96, 0, 128), {1, 0}},
                                                            {{60, 130.25f}, PackedGuiColor(0, 0, 160, 160), {0, 1}}},
                                                           {0, 1, 2});
            gui.Draw(GuiCommand(nearest, {20, 20}, GuiNearestSlot));
            gui.Draw(GuiCommand(linear, {170, 30.5f}, GuiLinearSlot));
            gui.Draw(GuiCommand(wide, {60, 140}, std::nullopt, Render::GuiScissor{80, 150, 120, 70}));
            gui.Draw(GuiCommand(triangle, {300, 100}));
            gui.Draw(GuiCommand(triangle, {40.5f, 150.25f}));
            canvas.flushGui();
        });

    const ParityPictures withoutTheGui = m_targets->Draw(background);

    ASSERT_EQ(pictures.openGl.size(), PictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), PictureBytes);
    constexpr std::size_t GuiPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheGui.openGl).differingPixels, GuiPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

constexpr std::array EveryGuiBlend{Render::GuiBlend::Premultiplied, Render::GuiBlend::Alpha,
                                   Render::GuiBlend::AlphaNoTest, Render::GuiBlend::Opaque, Render::GuiBlend::Additive};

// The ported 2D's blends in the GUI's list, one quad of each and a premultiplied one, over the sprite background:
// OpenGL and SDL GPU draw them alike, not a pixel apart, and they are drawn (not the picture of the same list
// premultiplied).
TEST_F(FrameParityTest, GuiBlendsMatchAcrossBackends)
{
    m_targets->RequireVulkanConventions();
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    constexpr float Cell = 60.0f;
    constexpr float Pitch = 62.0f;
    const auto frame = [](bool blended)
    {
        return [blended](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(PixelQuad(SmoothSlot, 0, 0, ParityWidth, ParityHeight));
            canvas.flushSprites();
            Render::GuiDrawList& gui = canvas.gui;
            // Each channel at most its alpha, so a premultiplied color too.
            const Render::GuiMeshId quad = AddGuiRectangle(gui, 0, 0, Cell, Cell, PackedGuiColor(200, 160, 120, 200));
            for (std::size_t index = 0; index < EveryGuiBlend.size(); ++index)
            {
                Render::GuiDrawCommand command =
                    GuiCommand(quad, {10.0f + Pitch * static_cast<float>(index), 30.0f}, GuiNearestSlot);
                command.blend = blended ? EveryGuiBlend[index] : Render::GuiBlend::Premultiplied;
                gui.Draw(command);
            }
            canvas.flushGui();
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures premultiplied = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), PictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), PictureBytes);
    constexpr auto CellPixels = static_cast<std::size_t>(Cell * Cell);
    EXPECT_GT(ComparePictures(pictures.openGl, premultiplied.openGl).differingPixels, CellPixels);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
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

// The bar's screen: the reference size, whose Hud canvas is the whole screen.
constexpr Core::PixelSize BarScreen{640, 480};
constexpr std::size_t BarPictureBytes =
    static_cast<std::size_t>(BarScreen.width) * static_cast<std::size_t>(BarScreen.height) * RgbBytes;

// The HUD's frame over the golden Data, its bar drawn by season1's documents on both backends.
class BarFrameParityTest : public BarSceneTest
{
protected:
    void SetUp() override
    {
        BarSceneTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        m_targets.emplace(BarScreen);
        m_targets->Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        m_targets->RequireVulkanConventions();
    }

    void TearDown() override
    {
        if (m_targets.has_value())
        {
            m_targets->Close();
        }
        BarSceneTest::TearDown();
    }

    // The bar's layers of a HUD frame in `state`, each with the view its point showed.
    std::vector<ShownLayer> LayersOf(const BarState& state)
    {
        auto scene = NewScene(BarScreen);
        state.setUp(*scene);
        scene->mouse = state.mouse;
        std::vector<ShownLayer> shown;
        const Hud::BarPorts ports = RecordingPorts(shown, scene->mouse);
        const auto drawn = Hud(*scene, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return shown;
    }

    // Before the targets: the fonts read their file until the frames close.
    TemporaryFolder m_folder{"bar-parity"};
    std::optional<ParityTargets> m_targets;
};

// A game frame's 2D with the bar's documents (bar Task 7): the HUD's busy bar with the experience's help, each layer
// drawn by the documents at its point after the batch before it, as the game scene's port draws them, over a world and
// with a sprite of the ported 2D between layers (nearest texels: linear ones may round a channel apart). OpenGL and SDL
// GPU draw it alike, not a pixel apart (the GUI's tolerance in this file), and the bar is drawn.
TEST_F(BarFrameParityTest, TheBarMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    const auto state = std::ranges::find(BarStates, std::string_view{"experience-help"}, &BarState::name);
    ASSERT_NE(state, BarStates.end());
    const std::vector<ShownLayer> layers = LayersOf(*state);
    ASSERT_EQ(layers.size(), 4U);
    SkinDocuments documents(BarScreen);
    const auto windows = documents.OpenWindows<GameGui::BarWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform hud = HudOf(BarScreen);
    std::vector<std::vector<GuiPiece>> pieces;
    for (const ShownLayer& layer : layers)
    {
        windows->Show(layer.layer, layer.view, hud);
        documents.list.ClearCommands();
        windows->Draw(layer.layer, hud, documents.list);
        pieces.push_back(PiecesOf(documents.list));
    }
    std::vector<LoadedTexture> textures = UploadedTo(documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheBar)
    {
        return [&pieces, withTheBar](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 40.0f;
            for (const std::vector<GuiPiece>& layer : pieces)
            {
                canvas.flushSprites();
                if (withTheBar)
                {
                    DrawAtTheGuisPoint(layer, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 64.0f, .height = 48.0f, .du = 1.0f, .dv = 1.0f});
                x += 150.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheBar = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t BarPixelsAtLeast = 15000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheBar.openGl).differingPixels, BarPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}
} // namespace
// The inventory's window and its numbers on a game frame (inventory Task 4): the busy state, each layer drawn by the
// documents at its point after the batch before it, over a world and with a sprite of the ported 2D between them.
class InventoryFrameParityTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_targets.emplace(BarScreen);
        m_targets->Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
        {
            return;
        }
        m_targets->RequireVulkanConventions();
    }

    void TearDown() override
    {
        if (m_targets.has_value())
        {
            m_targets->Close();
        }
        GoldenDataTest::TearDown();
    }

    // Before the targets: the fonts read their file until the frames close.
    TemporaryFolder m_folder{"inventory-parity"};
    Tables::GameData m_data;
    std::optional<ParityTargets> m_targets;
};

// OpenGL and SDL GPU draw the busy inventory (its window, then its numbers) alike, not a pixel apart (the GUI's
// tolerance in this file), and the inventory is drawn.
TEST_F(InventoryFrameParityTest, TheInventoryMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    const auto state = std::ranges::find(InventoryStates, std::string_view{"busy"}, &InventoryState::name);
    ASSERT_NE(state, InventoryStates.end());
    SkinDocuments documents(BarScreen);
    const auto windows = documents.OpenWindows<GameGui::InventoryWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform right = Render::ScreenLayout::For(BarScreen).Transform(Render::Canvas::Right);
    std::vector<std::vector<GuiPiece>> pieces;
    for (const Hud::InventoryLayer layer : {Hud::InventoryLayer::Window, Hud::InventoryLayer::Numbers})
    {
        windows->Show(layer, InventoryViewOf(m_data, *state, BarScreen, layer), right);
        documents.list.ClearCommands();
        windows->Draw(layer, right, documents.list);
        pieces.push_back(PiecesOf(documents.list));
    }
    std::vector<LoadedTexture> textures = UploadedTo(documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheInventory)
    {
        return [&pieces, withTheInventory](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 40.0f;
            for (const std::vector<GuiPiece>& layer : pieces)
            {
                canvas.flushSprites();
                if (withTheInventory)
                {
                    DrawAtTheGuisPoint(layer, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 64.0f, .height = 48.0f, .du = 1.0f, .dv = 1.0f});
                x += 150.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheInventory = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t InventoryPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheInventory.openGl).differingPixels, InventoryPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}
// The login's windows on a game-like frame (front end Task 4): the account window and the bar, each drawn by its
// document at its point after the batch before it, with a sprite of the ported 2D between them.
class LoginFrameParityTest : public InventoryFrameParityTest
{
};

namespace
{
FrontEnd::LoginView LoginViewAt(int left, int top)
{
    FrontEnd::LoginView view;
    view.left = left;
    view.top = top;
    return view;
}
} // namespace

// OpenGL and SDL GPU draw the login (its window, then its bar) alike, not a pixel apart, and the login is drawn.
TEST_F(LoginFrameParityTest, TheLoginMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    SkinDocuments documents(BarScreen);
    const auto windows = documents.OpenWindows<GameGui::LoginWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform scene = Render::ScreenLayout::For(BarScreen).Grown(Render::Canvas::Scene);
    std::vector<std::vector<GuiPiece>> pieces;
    const FrontEnd::LoginLayout login = FrontEnd::LayoutLogin(scene.area);
    windows->login->Show(LoginViewAt(login.window.x, login.window.y), scene);
    documents.list.ClearCommands();
    windows->login->Draw(scene, documents.list);
    pieces.push_back(PiecesOf(documents.list));
    const Ui::MenuBarLayout bar = Ui::LayoutMenuBar(scene.area);
    Ui::MenuBarView barView;
    barView.left = bar.bar.x;
    barView.top = bar.bar.y;
    barView.width = bar.bar.width;
    windows->bar->Show(barView, scene);
    documents.list.ClearCommands();
    windows->bar->Draw(scene, documents.list);
    pieces.push_back(PiecesOf(documents.list));
    // The list of servers with a group and a server, and a notice with its text: the windows the login stacks over
    // the account.
    FrontEnd::ServerListView listView;
    listView.left = 60;
    listView.top = 80;
    listView.descriptionShown = true;
    listView.description = {"Un grupo", "dos lineas"};
    listView.groups.resize(2);
    listView.servers.resize(2);
    windows->servers->Show(listView, scene);
    documents.list.ClearCommands();
    windows->servers->Draw(scene, documents.list);
    pieces.push_back(PiecesOf(documents.list));
    Ui::NoticeView noticeView;
    noticeView.left = 200;
    noticeView.top = 150;
    noticeView.lines = {"Un aviso"};
    windows->notice->Show(noticeView, scene);
    documents.list.ClearCommands();
    windows->notice->Draw(scene, documents.list);
    pieces.push_back(PiecesOf(documents.list));
    std::vector<LoadedTexture> textures = UploadedTo(documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheLogin)
    {
        return [&pieces, withTheLogin](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 40.0f;
            for (const std::vector<GuiPiece>& layer : pieces)
            {
                canvas.flushSprites();
                if (withTheLogin)
                {
                    DrawAtTheGuisPoint(layer, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 64.0f, .height = 48.0f, .du = 1.0f, .dv = 1.0f});
                x += 150.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheLogin = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t LoginPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheLogin.openGl).differingPixels, LoginPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}
// The selection's windows on a game-like frame (front end Task 6): the balloons, the bar, the create window and the Esc
// window, each drawn by its document at its point after the batch before it, with a sprite of the ported 2D between.
class SelectionFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the selection alike, not a pixel apart, and the selection is drawn.
TEST_F(SelectionFrameParityTest, TheSelectionMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    SkinDocuments documents(BarScreen);
    const auto windows = documents.OpenWindows<GameGui::SelectionWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::ScreenLayout layout = Render::ScreenLayout::For(BarScreen);
    const Render::CanvasTransform scene = layout.Grown(Render::Canvas::Scene);
    const Render::CanvasTransform projected = layout.Grown(Render::Canvas::Projected);
    std::vector<std::vector<GuiPiece>> pieces;
    const auto drawn = [&](auto& window, const auto& view, const Render::CanvasTransform& canvas)
    {
        window.Show(view, canvas);
        documents.list.ClearCommands();
        window.Draw(canvas, documents.list);
        pieces.push_back(PiecesOf(documents.list));
    };
    FrontEnd::BalloonsView balloons;
    FrontEnd::BalloonView& first = balloons.balloons[0];
    first.shown = true;
    first.left = 120;
    first.top = 160;
    first.name = "Nombre";
    first.guild = "Gremio";
    first.classAndLevel = "Clase 100";
    drawn(*windows->balloons, balloons, projected);
    const FrontEnd::SelectionBarLayout barLayout = FrontEnd::LayoutSelectionBar(scene.area);
    FrontEnd::SelectionBarView bar;
    bar.left = barLayout.bar.x;
    bar.top = barLayout.bar.y;
    bar.width = barLayout.bar.width;
    bar.serverNotice = "Un aviso";
    bar.create.label = "Crear";
    bar.connect.label = "Conectar";
    drawn(*windows->bar, bar, scene);
    drawn(*windows->createBase, FrontEnd::CreateBaseView{}, scene);
    const FrontEnd::CreateWindowLayout createLayout = FrontEnd::LayoutCreateWindow(scene.area, 0);
    FrontEnd::CreateView create;
    create.left = createLayout.box.x;
    create.top = createLayout.box.y;
    create.attributesHeight = 80;
    create.name = "Nombre";
    create.description = {"Una clase", "dos lineas"};
    create.attributes = {{.value = "20", .label = "Fuerza"}};
    drawn(*windows->create, create, scene);
    Ui::NoticeView noticeView;
    noticeView.left = 200;
    noticeView.top = 150;
    noticeView.lines = {"Un aviso"};
    drawn(*windows->notice, noticeView, scene);
    std::vector<LoadedTexture> textures = UploadedTo(documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheSelection)
    {
        return [&pieces, withTheSelection](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 40.0f;
            for (const std::vector<GuiPiece>& layer : pieces)
            {
                canvas.flushSprites();
                if (withTheSelection)
                {
                    DrawAtTheGuisPoint(layer, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 64.0f, .height = 48.0f, .du = 1.0f, .dv = 1.0f});
                x += 100.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheSelection = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t SelectionPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheSelection.openGl).differingPixels, SelectionPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// OpenGL and SDL GPU draw the loading screen (its five images and the bar, half grown) and the world loading's mosaic
// alike, not a pixel apart, and both are drawn (front end Task 8).
TEST_F(LoginFrameParityTest, TheLoadingMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    SkinDocuments documents(BarScreen);
    const auto windows = documents.OpenWindows<GameGui::LoadingWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform center = Render::ScreenLayout::For(BarScreen).Transform(Render::Canvas::Center);
    std::vector<std::vector<GuiPiece>> pieces;
    windows->loading->Show(FrontEnd::LoadingView{.scaleX = Render::DesignScale(center.area.width, 800),
                                                 .scaleY = Render::DesignScale(center.area.height, 600),
                                                 .barWidth = 328},
                           center);
    documents.list.ClearCommands();
    windows->loading->Draw(center, documents.list);
    pieces.push_back(PiecesOf(documents.list));
    windows->worldLoading->Show(FrontEnd::WorldLoadingView{.scaleX = Render::DesignScale(center.area.width, 800),
                                                           .scaleY = Render::DesignScale(center.area.height, 600)},
                                center);
    documents.list.ClearCommands();
    windows->worldLoading->Draw(center, documents.list);
    pieces.push_back(PiecesOf(documents.list));
    std::vector<LoadedTexture> textures = UploadedTo(documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheLoading)
    {
        return [&pieces, withTheLoading](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            canvas.flushSprites();
            if (withTheLoading)
            {
                for (const std::vector<GuiPiece>& layer : pieces)
                    DrawAtTheGuisPoint(layer, canvas);
            }
            canvas.sprites.SetBlend(Render::BlendMode::Alpha);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = CheckerSlot, .x = 40.0f, .y = 420.0f, .width = 64.0f, .height = 48.0f, .du = 1.0f, .dv = 1.0f});
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheLoading = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t LoadingPixelsAtLeast = 100000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheLoading.openGl).differingPixels, LoadingPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The party's, the commands' and the duel's documents on a game frame (social Task 3): five states of their pieces,
// each shown by the HUD's function with the documents' ports and drawn at its point after the batch before it, over a
// world and with a sprite of the ported 2D between them.
class PartyFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the party's window, its life bars, the commands, the duel's request and its score alike, not
// a pixel apart, and they are drawn.
TEST_F(PartyFrameParityTest, ThePartyMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    PartyDocuments windows(BarScreen);
    ASSERT_TRUE(windows.Opened());
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"leading", "life-bars", "command-3", "request-yes", "score-3-1"})
    {
        const auto state = std::ranges::find(PartyStates, name, &PartyState::name);
        ASSERT_NE(state, PartyStates.end());
        PartyScene scene(m_data);
        scene.sprites.Begin(BarScreen);
        state->setUp(scene);
        const glm::vec2 mouse{static_cast<float>(scene.mouse.x), static_cast<float>(scene.mouse.y)};
        PartyPortsSet ports = windows.Ports(mouse);
        windows.documents.list.ClearCommands();
        DrawThePiece(scene, *state, &ports);
        pieces.push_back(PiecesOf(windows.documents.list));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheParty)
    {
        return [&pieces, withTheParty](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheParty)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheParty = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t PartyPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheParty.openGl).differingPixels, PartyPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}
// The character window's document on a game frame (character Task 7): three of its states, each shown by the HUD's
// function with the document's port and drawn at its point after the batch before it, over a world and with a sprite of
// the ported 2D between them.
class CharacterFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the character window alike, not a pixel apart, and it is drawn.
TEST_F(CharacterFrameParityTest, TheCharacterMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    CharacterDocuments windows(BarScreen);
    ASSERT_NE(windows.character, nullptr);
    const std::vector<FamilyState> states = CharacterStates();
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"clase-caballero", "puntos-senor", "cierre-ayuda"})
    {
        const auto state = std::ranges::find(states, name, &FamilyState::name);
        ASSERT_NE(state, states.end());
        CharacterScene scene(m_data);
        windows.documents.list.ClearCommands();
        ASSERT_TRUE(DrawTheCharacterState(scene, *state, BarScreen, windows.Ports()).HasValue()) << name;
        pieces.push_back(PiecesOf(windows.documents.list));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheCharacter)
    {
        return [&pieces, withTheCharacter](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheCharacter)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheCharacter = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t CharacterPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheCharacter.openGl).differingPixels, CharacterPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The pet window's and the raven label's documents on a game frame (character Task 8), as the character's above.
class PetFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the pet window and the label alike, not a pixel apart, and they are drawn.
TEST_F(PetFrameParityTest, ThePetMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    PetWindowsRig windows(BarScreen);
    ASSERT_NE(windows.pet, nullptr);
    const std::vector<FamilyState> states = PetStates();
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"caballo-con-cetro", "cuervo-ayuda-2", "etiqueta-orden-3"})
    {
        const auto state = std::ranges::find(states, name, &FamilyState::name);
        ASSERT_NE(state, states.end());
        CharacterScene scene(m_data);
        windows.documents.list.ClearCommands();
        ASSERT_TRUE(DrawThePetState(scene, *state, BarScreen, windows.Ports()).HasValue()) << name;
        pieces.push_back(PiecesOf(windows.documents.list));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withThePet)
    {
        return [&pieces, withThePet](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withThePet)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutThePet = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t PetPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutThePet.openGl).differingPixels, PetPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The quest window's document on a game frame (character Task 9), as the character's above.
class QuestFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the quest window and its button alike, not a pixel apart, and they are drawn.
TEST_F(QuestFrameParityTest, TheQuestMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    QuestWindowsRig windows(BarScreen);
    ASSERT_NE(windows.quests, nullptr);
    const std::vector<FamilyState> states = QuestStates();
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"solo-en-curso-falta-uno", "junto-lista-0", "solo-disponible-zen-123456"})
    {
        const auto state = std::ranges::find(states, name, &FamilyState::name);
        ASSERT_NE(state, states.end());
        CharacterScene scene(m_data);
        windows.documents.list.ClearCommands();
        ASSERT_TRUE(DrawTheQuestState(scene, *state, BarScreen, windows.Ports()).HasValue()) << name;
        pieces.push_back(PiecesOf(windows.documents.list));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheQuest)
    {
        return [&pieces, withTheQuest](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheQuest)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheQuest = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t QuestPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheQuest.openGl).differingPixels, QuestPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The chat's documents on a game frame (chat Task 5): the log in its window with a filter, and the input open, each
// shown by the HUD's frame with the documents' ports and drawn over a world, with a sprite of the ported 2D after each.
class ChatFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the chat log and the chat input alike, not a pixel apart, and they are drawn.
TEST_F(ChatFrameParityTest, TheChatMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    ChatDocuments chat(BarScreen);
    ASSERT_TRUE(chat.Opened());
    const BarArt art(m_dataRoot, ChatArtSlots);
    std::vector<std::vector<GuiPiece>> pieces;
    for (const auto& [name, layer] : {std::pair{"log-in-filter", Client::Chat::ChatLayer::Log},
                                      std::pair{"input-typed-caret-on", Client::Chat::ChatLayer::Input}})
    {
        const auto states = ChatStates();
        const auto state = std::ranges::find(states, std::string_view(name), &ChatState::name);
        ASSERT_NE(state, states.end()) << name;
        static_cast<void>(DrawnChatState(*state, BarScreen, m_data, [&chat, &art](ChatScene& scene)
                                         { scene.world.States().chat.ports = chat.Ports(art); }));
        pieces.push_back(chat.Pieces(layer));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(chat.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheChat)
    {
        return [&pieces, withTheChat](SceneCanvas& canvas)
        {
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheChat)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 460.0f, .width = 32.0f, .height = 12.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheChat = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t ChatPixelsAtLeast = 15000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheChat.openGl).differingPixels, ChatPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The messages' documents on a game frame (chat Task 7): the centred notices and the old message area, each shown from
// the fills' views and drawn over a world, with a sprite of the ported 2D after each.
class MessageFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the centred notices and the message area alike, not a pixel apart, and they are drawn.
TEST_F(MessageFrameParityTest, TheMessagesMatchAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    MessageDocuments messages(BarScreen);
    ASSERT_TRUE(messages.Opened());
    const BarArt art(m_dataRoot, ChatArtSlots);
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"game-notices-mixed", "game-area-types"})
    {
        const auto states = Client::Tests::MessageStates();
        const auto state = std::ranges::find(states, name, &ChatState::name);
        ASSERT_NE(state, states.end()) << name;
        static_cast<void>(DrawnChatState(*state, BarScreen, m_data, [&messages, &art](ChatScene& scene)
                                         { scene.world.States().chat.messagePorts = messages.Ports(art); }));
        pieces.push_back(messages.pieces);
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(messages.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheMessages)
    {
        return [&pieces, withTheMessages](SceneCanvas& canvas)
        {
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheMessages)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 460.0f, .width = 32.0f, .height = 12.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheMessages = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t MessagePixelsAtLeast = 1000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheMessages.openGl).differingPixels, MessagePixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The status icons, the hero's warnings, the macro time and the slide banner on a game frame (chat Task 9): the first
// recorded state of each, shown by the HUD's frame and drawn with a sprite of the ported 2D after it.
class HudNoticeFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the four alike, not a pixel apart, and they are drawn.
TEST_F(HudNoticeFrameParityTest, TheHudNoticesMatchAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    Client::Tests::HudNoticeDocuments notices(BarScreen);
    ASSERT_TRUE(notices.Opened());
    const BarArt art(m_dataRoot, Client::Tests::HudNoticeArtSlots);
    std::vector<std::vector<GuiPiece>> pieces;
    std::vector<LoadedTexture> textures;
    for (const Client::Tests::HudLayer layer : {Client::Tests::HudLayer::Icons, Client::Tests::HudLayer::Warnings,
                                                Client::Tests::HudLayer::Macro, Client::Tests::HudLayer::Banner})
    {
        const auto states = Client::Tests::HudNoticeStates();
        const auto state = std::ranges::find(states, layer, &Client::Tests::HudState::layer);
        ASSERT_NE(state, states.end());
        static_cast<void>(Client::Tests::DrawnHudState(*state, BarScreen, m_data,
                                                       [&notices, &art](Client::Tests::HudScene& scene)
                                                       { notices.Install(scene, art); }));
        pieces.push_back(notices.pieces);
        ASSERT_FALSE(pieces.back().empty()) << state->name;
    }
    textures = UploadedTo(notices.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    ASSERT_TRUE(m_targets->Load(art.Loaded()).HasValue());
    const auto frame = [&pieces](bool withTheNotices)
    {
        return [&pieces, withTheNotices](SceneCanvas& canvas)
        {
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheNotices)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 460.0f, .width = 32.0f, .height = 12.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheNotices = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t NoticePixelsAtLeast = 1000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheNotices.openGl).differingPixels, NoticePixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// The chat bubbles and the personal shops' signs on a game frame (chat Task 11): a world that is not black, which their
// translucent boxes blend over, with a recorded state of each look drawn on it.
class HeadFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the bubbles and the signs alike, not a pixel apart, and they are drawn.
TEST_F(HeadFrameParityTest, TheHeadsMatchAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    Client::Tests::HeadDocuments heads(BarScreen);
    ASSERT_TRUE(heads.Opened());
    const BarArt art(m_dataRoot, Client::Tests::HeadArtSlots);
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"bubble-two-lines", "bubble-shop-title", "bubble-hover-swap",
                                        "bubble-pair-overlapping", "sign-two-lines", "sign-pk-6", "sign-with-macro"})
    {
        const auto states = Client::Tests::HeadStates();
        const auto state = std::ranges::find(states, name, &Client::Tests::HudState::name);
        ASSERT_NE(state, states.end()) << name;
        heads.Forget();
        static_cast<void>(Client::Tests::DrawnHudState(
            *state, BarScreen, m_data, [&heads, &art](Client::Tests::HudScene& scene) { heads.Install(scene, art); }));
        pieces.push_back(heads.pieces);
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(heads.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    // Each state by itself: they stand at the same places.
    for (const std::vector<GuiPiece>& piece : pieces)
    {
        const auto frame = [&piece](bool withTheHeads)
        {
            return [&piece, withTheHeads](SceneCanvas& canvas)
            {
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{.slot = CheckerSlot,
                                                         .x = 0.0f,
                                                         .y = 0.0f,
                                                         .width = 640.0f,
                                                         .height = 480.0f,
                                                         .du = 1.0f,
                                                         .dv = 1.0f});
                canvas.flushSprites();
                if (withTheHeads)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
            };
        };

        const ParityPictures pictures = m_targets->Draw(frame(true));
        const ParityPictures world = m_targets->Draw(frame(false));

        ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
        ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
        constexpr std::size_t HeadPixelsAtLeast = 300;
        EXPECT_GT(ComparePictures(pictures.openGl, world.openGl).differingPixels, HeadPixelsAtLeast);
        EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
    }
}

// The dialogs' documents on a game frame (dialogs Task 4): the trade's request (0x78), shown by the HUD's function with
// the documents' port and drawn at its point after the batch before it, over a world and before a sprite of the ported
// 2D.
class DialogFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the frame, its buttons and its texts alike, not a pixel apart, and they are drawn.
TEST_F(DialogFrameParityTest, ANoticeMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    DialogDocuments windows(BarScreen);
    ASSERT_TRUE(windows.Opened());
    const auto state = std::ranges::find(DialogStates(), "trade-request", &DialogState::name);
    ASSERT_NE(state, DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(BarScreen);
    scene.Open(*state);
    ASSERT_EQ(scene.world.Dialogs().current, 0x78);
    ASSERT_TRUE(windows.Draw(scene).HasValue());
    const std::vector<GuiPiece> pieces = PiecesOf(windows.documents.list);
    ASSERT_FALSE(pieces.empty());
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheDialog)
    {
        return [&pieces, withTheDialog](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = CheckerSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            canvas.flushSprites();
            if (withTheDialog)
            {
                DrawAtTheGuisPoint(pieces, canvas);
            }
            canvas.sprites.SetBlend(Render::BlendMode::Alpha);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = CheckerSlot, .x = 20.0f, .y = 420.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures without = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t DialogPixelsAtLeast = 10000;
    EXPECT_GT(ComparePictures(pictures.openGl, without.openGl).differingPixels, DialogPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}

// An NPC's answers (0x8d) and the warning of 0x96 with its 3D item over the same frame (dialogs Task 7).
class DialogBoxFrameParityTest : public InventoryFrameParityTest
{
protected:
    // The dialog's document at its point over a world, and its item, if it has one, after it: as the game orders them.
    void ExpectTheDialogToMatch(std::string_view name, bool withItem)
    {
        DialogDocuments windows(BarScreen);
        ASSERT_TRUE(windows.Opened());
        const auto state = std::ranges::find(DialogStates(), name, &DialogState::name);
        ASSERT_NE(state, DialogStates().end());
        DialogScene scene(m_data);
        scene.sprites.Begin(BarScreen);
        scene.Open(*state);
        ASSERT_TRUE(windows.Draw(scene).HasValue());
        const std::vector<GuiPiece> pieces = PiecesOf(windows.documents.list);
        ASSERT_FALSE(pieces.empty());
        std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
        textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
        // The fruit's two passes both force the chrome's slot.
        textures.push_back(TexelsIn(ChromeSlot, Sampling{}));
        const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        const auto frame = [&](bool withTheDialog, bool withTheItem)
        {
            return [&, withTheDialog, withTheItem](SceneCanvas& canvas)
            {
                // The game's world pass comes first and initializes the material: it leaves the depth test in
                // LESS_OR_EQUAL, without which OpenGL rejects the item's second pass.
                Render::Pass3D world = TestPass(canvas.screen);
                world.clearDepth = true;
                canvas.models.Begin(world);
                canvas.flushModels();
                canvas.sprites.SetBlend(Render::BlendMode::Opaque);
                canvas.sprites.Quad(Render::OriginalQuad{.slot = CheckerSlot,
                                                         .x = 0.0f,
                                                         .y = 0.0f,
                                                         .width = 640.0f,
                                                         .height = 480.0f,
                                                         .du = 4.0f,
                                                         .dv = 4.0f});
                canvas.flushSprites();
                if (withTheDialog)
                    DrawAtTheGuisPoint(pieces, canvas);
                if (withTheItem)
                    DrawTheItemOn(canvas, *state, windows);
            };
        };

        const ParityPictures pictures = m_targets->Draw(frame(true, withItem));
        const ParityPictures without = m_targets->Draw(frame(false, false));

        ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
        ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
        constexpr std::size_t DialogPixelsAtLeast = 10000;
        EXPECT_GT(ComparePictures(pictures.openGl, without.openGl).differingPixels, DialogPixelsAtLeast);
        EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
        if (withItem)
        {
            const ParityPictures noItem = m_targets->Draw(frame(true, false));
            constexpr std::size_t ItemPixelsAtLeast = 3000;
            EXPECT_GT(ComparePictures(pictures.openGl, noItem.openGl).differingPixels, ItemPixelsAtLeast)
                << "the item is drawn";
            EXPECT_GT(LitPixelsOfTheItem(pictures.openGl, noItem.openGl), ItemPixelsAtLeast) << "and not all black";
        }
    }

    // The pixels the item changed that are not black.
    static std::size_t LitPixelsOfTheItem(const std::vector<std::uint8_t>& with,
                                          const std::vector<std::uint8_t>& without)
    {
        std::size_t lit = 0;
        for (std::size_t at = 0; at + RgbBytes <= with.size(); at += RgbBytes)
        {
            const auto pixel = with.begin() + static_cast<std::ptrdiff_t>(at);
            const bool changed =
                !std::equal(pixel, pixel + RgbBytes, without.begin() + static_cast<std::ptrdiff_t>(at));
            lit += changed && std::any_of(pixel, pixel + RgbBytes, [](std::uint8_t channel) { return channel != 0; })
                       ? 1U
                       : 0U;
        }
        return lit;
    }

    static constexpr float ItemModelSize = 200.0f;
    // The items' chrome.
    static constexpr Render::TextureSlot ChromeSlot{0x5c1};

    // A rig of its own for each frame: each backend draws the same item.
    void DrawTheItemOn(SceneCanvas& canvas, const DialogState& state, DialogDocuments& windows)
    {
        DialogItemsRig rig;
        // The made-up item's triangle, as large as an item's model (the UI pass scales it down to a few units) and in
        // the plane that faces the camera after the item's turn.
        rig.uiModels.model.meshes.front().vertices = {
            {0, {0.0f, 0.0f, 0.0f}}, {0, {ItemModelSize, 0.0f, 0.0f}}, {0, {0.0f, 0.0f, ItemModelSize}}};
        DialogScene scene(m_data);
        scene.sprites.Begin(BarScreen);
        scene.Open(state);
        Items::UiItemResources made = rig.Resources(scene, BarScreen);
        Items::UiItemResources resources{.batch = canvas.models,
                                         .models = made.models,
                                         .poseCarry = made.poseCarry,
                                         .itemContext = made.itemContext,
                                         .flushSprites = canvas.flushSprites,
                                         .flushModels = canvas.flushModels,
                                         .pass = made.pass};
        Ui::GameHudContext context = DialogContextOf(scene);
        const Ui::HudCanvasScope hud(context, Render::Canvas::Hud);
        context.uiItems = &resources;
        const auto drawn = Hud::DrawTheDialogItem(context, scene.world.States().items, 2000.0f, &windows.ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        Items::CloseUiItemPass(resources);
    }
};

TEST_F(DialogBoxFrameParityTest, AnNpcsAnswersMatchAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
        return;
    ExpectTheDialogToMatch("answers-3-second-hovered", false);
}

TEST_F(DialogBoxFrameParityTest, AWarningAndItsItemMatchAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
        return;
    ExpectTheDialogToMatch("item-96-kind-1", true);
}

// The guild's documents on a game frame (social Task 6): a state of each of its pieces, shown by the HUD's function
// with the documents' ports and drawn at its point after the batch before it, over a world and with a sprite of the
// ported 2D between them.
class GuildFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the guild window's tabs, the guild master's name page, the positions' dialog and the war
// score alike, not a pixel apart, and they are drawn.
TEST_F(GuildFrameParityTest, TheGuildMatchesAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    GuildDocuments windows(BarScreen);
    ASSERT_TRUE(windows.Opened());
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name :
         {"@war", "members-master", "page-name-typed-caret-on", "page-mark", "positions-assistant"})
    {
        const auto state = name == "@war" ? std::ranges::find(GuildStates, GuildPiece::War, &GuildCase::piece)
                                          : std::ranges::find(GuildStates, name, &GuildCase::name);
        ASSERT_NE(state, GuildStates.end()) << name;
        GuildScene scene(m_data);
        scene.sprites.Begin(BarScreen);
        state->setUp(scene);
        const Guild::GuildPorts ports = windows.Ports(scene);
        scene.Guild().ports = &ports;
        windows.documents.list.ClearCommands();
        DrawTheGuildPiece(scene, *state);
        scene.Guild().ports = nullptr;
        pieces.push_back(PiecesOf(windows.documents.list));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheGuild)
    {
        return [&pieces, withTheGuild](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheGuild)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 420.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheGuild = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t GuildPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheGuild.openGl).differingPixels, GuildPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}
// The old windows' documents on a game frame (social Task 8): a state of each kind of window, walked as the stage walks
// them and drawn at the stage's point after the batch before it, over a world and with a sprite of the ported 2D
// between them.
class OldWindowsFrameParityTest : public InventoryFrameParityTest
{
};

// OpenGL and SDL GPU draw the friends window with its tabs, a chat, a letter being read, a letter being written, the
// window list and a box alike, not a pixel apart, and they are drawn. No portrait is drawn: the offscreen scene has no
// models (P-C212), and the portrait's place between two windows is test_season1_friends's.
TEST_F(OldWindowsFrameParityTest, TheOldWindowsMatchAcrossBackends)
{
    if (IsSkipped() || HasFatalFailure())
    {
        return;
    }
    FriendDocuments windows(BarScreen);
    ASSERT_TRUE(windows.Opened());
    const BarArt art(m_dataRoot, FriendArtSlots);
    const std::vector<FriendCase> states = FriendStates();
    std::vector<std::vector<GuiPiece>> pieces;
    for (const std::string_view name : {"friends-12-checked-hover-tab", "friends-letters-tab", "chat-invites",
                                        "letter-read", "letter-write", "window-list-three-chats"})
    {
        const auto state = std::ranges::find(states, name, &FriendCase::name);
        ASSERT_NE(state, states.end()) << name;
        FriendScene scene(m_data, BarScreen);
        state->setUp(scene);
        std::vector<GuiPiece> kept;
        windows.pieces = &kept;
        windows.documents.list.ClearCommands();
        static_cast<void>(windows.DrawTheWindows(scene, art));
        windows.pieces = nullptr;
        pieces.push_back(std::move(kept));
        ASSERT_FALSE(pieces.back().empty()) << name;
    }
    std::vector<LoadedTexture> textures = UploadedTo(windows.documents.store);
    textures.push_back(TexelsIn(CheckerSlot, Sampling{}));
    textures.push_back(
        TexelsIn(SmoothSlot, Sampling{.filter = Data::Textures::Filter::Linear, .wrap = Data::Textures::Wrap::Repeat}));
    const Core::Expected<void, std::string> loaded = m_targets->Load(textures);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const auto frame = [&pieces](bool withTheWindows)
    {
        return [&pieces, withTheWindows](SceneCanvas& canvas)
        {
            canvas.sprites.SetBlend(Render::BlendMode::Opaque);
            canvas.sprites.Quad(Render::OriginalQuad{
                .slot = SmoothSlot, .x = 0.0f, .y = 0.0f, .width = 640.0f, .height = 480.0f, .du = 4.0f, .dv = 4.0f});
            float x = 20.0f;
            for (const std::vector<GuiPiece>& piece : pieces)
            {
                canvas.flushSprites();
                if (withTheWindows)
                {
                    DrawAtTheGuisPoint(piece, canvas);
                }
                canvas.sprites.SetBlend(Render::BlendMode::Alpha);
                canvas.sprites.Quad(Render::OriginalQuad{
                    .slot = CheckerSlot, .x = x, .y = 440.0f, .width = 32.0f, .height = 24.0f, .du = 1.0f, .dv = 1.0f});
                x += 60.0f;
            }
        };
    };

    const ParityPictures pictures = m_targets->Draw(frame(true));
    const ParityPictures withoutTheWindows = m_targets->Draw(frame(false));

    ASSERT_EQ(pictures.openGl.size(), BarPictureBytes);
    ASSERT_EQ(pictures.sdlGpu.size(), BarPictureBytes);
    constexpr std::size_t WindowPixelsAtLeast = 20000;
    EXPECT_GT(ComparePictures(pictures.openGl, withoutTheWindows.openGl).differingPixels, WindowPixelsAtLeast);
    EXPECT_EQ(ComparePictures(pictures.openGl, pictures.sdlGpu), PictureDifference{});
}
} // namespace Client::Tests
