#include "Render/ModelBatchParticleBackend.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/ILogSink.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include <glm/ext/vector_float3.hpp>
#include <array>
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlFramebuffer.h"
#include "Render/Gl/GlModelRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Models/IModelLibrary.h"
#include "Render/TextureEnvMode.h"
#include "Render/ModelBatchParticleState.h"
#include "Render/ModelVertex.h"
#include "Render/SpriteVertex.h"
#include "Render/Pass3D.h"
#include "Data/Models/Model.h"
#include "Models/Skeleton.h"
#include "Models/ModelId.h"
#include "Render/TextureSlot.h"
#include "support/GlDrawTest.h"
#include "support/RecordingSink.h"
#include "support/TestSquares.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstddef>
#include <glm/ext/vector_float2.hpp>
#include <functional>
#include <span>
#include <optional>
#include <string>
#include <utility>
#include <system_error>
#include <vector>

namespace
{
class MaterialModels : public Client::Models::IModelLibrary
{
public:
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
};
class SlotModels : public MaterialModels
{
public:
    explicit SlotModels(Client::Render::TextureSlot slot) : m_slot(slot) {}
    std::optional<Client::Render::TextureSlot> TextureSlotOf(std::uint32_t) const override
    {
        return m_slot;
    }

private:
    Client::Render::TextureSlot m_slot;
};
// Spy limited to the depthMask sink: records the arguments and forwards to the context's real GL.
const Client::Platform::Sdl::GlFunctions* s_depthForward = nullptr;
std::vector<GLboolean> s_depthCalls;
void GLAPIENTRY RecordDepthMask(GLboolean value)
{
    s_depthCalls.push_back(value);
    s_depthForward->depthMask(value);
}

const Client::Platform::Sdl::GlFunctions* s_stateForward = nullptr;
std::vector<std::pair<GLint, GLint>> s_uniformCalls;
int s_drawCalls = 0;
void GLAPIENTRY RecordUniform(GLint location, GLint value)
{
    s_uniformCalls.emplace_back(location, value);
    s_stateForward->uniform1i(location, value);
}
void GLAPIENTRY RecordDraw(GLenum mode, GLint first, GLsizei count)
{
    ++s_drawCalls;
    s_stateForward->drawArrays(mode, first, count);
}

class GlParticleMaterialBackendTest : public Client::Tests::GlDrawTest
{
protected:
    std::optional<GLint> ReadUniform(const char* name)
    {
        PFNGLGETUNIFORMIVPROC read = nullptr;
        std::string error;
        if (!Client::Platform::Sdl::LoadGlFunction(read, "glGetUniformiv", error))
            return std::nullopt;
        GLint program = 0;
        Gl().getIntegerv(GL_CURRENT_PROGRAM, &program);
        const GLint location = Gl().getUniformLocation(static_cast<GLuint>(program), name);
        if (location < 0)
            return std::nullopt;
        GLint value = -1;
        read(static_cast<GLuint>(program), location, &value);
        return value;
    }
};

// 620f52..620fa5: the zero-policy pass turns fog off even without draw commands.
TEST_F(GlParticleMaterialBackendTest, EmptyInitializingPassDisablesFogWhileContinuationPreservesIt)
{
    Client::Render::ModelBatch batch;
    const auto pass = Client::Tests::TestPass({64, 64});
    batch.Begin(pass);
    batch.SetFog(Client::Render::ModelFog{.color = {0.25f, 0.5f, 0.75f}, .start = 10, .end = 30});
    batch.SetTextureEnv(Client::Render::TextureEnvMode::Add);
    Client::Tests::AddSquare(batch, batch.State(), 20, {1, 1, 1, 1});
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    ASSERT_EQ(ReadUniform("fog"), 1);
    ASSERT_EQ(ReadUniform("textureAdd"), 1);

    batch.Begin(pass, false);
    ASSERT_TRUE(batch.Commands().empty());
    ASSERT_TRUE(batch.Vertices().empty());
    renderer.Value().Draw(batch, textures, log);
    EXPECT_EQ(ReadUniform("fog"), 1);
    EXPECT_EQ(ReadUniform("textureAdd"), 1);

    batch.Begin(pass, true);
    ASSERT_TRUE(batch.Commands().empty());
    ASSERT_TRUE(batch.Vertices().empty());
    renderer.Value().Draw(batch, textures, log);
    EXPECT_EQ(ReadUniform("fog"), 0);
    EXPECT_EQ(ReadUniform("textureAdd"), 1);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// Catches a sink that runs tail/helpers early or ignores commands without geometry.
TEST_F(GlParticleMaterialBackendTest, PrefixOnlyChangesBlendInRealGl)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    GLint value = 0;
    Gl().getIntegerv(GL_BLEND_SRC_RGB, &value);
    EXPECT_EQ(value, GL_ZERO);
    Gl().getIntegerv(GL_BLEND_DST_RGB, &value);
    EXPECT_EQ(value, GL_ONE_MINUS_SRC_COLOR);
    Gl().getIntegerv(GL_DEPTH_WRITEMASK, &value);
    EXPECT_EQ(value, GL_TRUE);
    Gl().getIntegerv(GL_CULL_FACE, &value);
    EXPECT_EQ(value, GL_TRUE);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// Catches a raw0 alpha that forces depth: the far green must be able to overwrite the red.
TEST_F(GlParticleMaterialBackendTest, InheritedDisabledWriteAllowsLaterFarGeometry)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.Additive().HasValue());
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    Client::Tests::AddSquare(batch, batch.State(), 5, {1, 0, 0, 1});
    Client::Tests::AddSquare(batch, {}, 20, {0, 1, 0, 1});
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    const auto cells = Cells(1, 1);
    ASSERT_TRUE(cells[0].has_value());
    EXPECT_EQ(cells[0]->red, 0);
    EXPECT_EQ(cells[0]->green, 255);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// Catches using BlendedShadow for raw0: that profile does not discard alpha <= 0.25.
TEST_F(GlParticleMaterialBackendTest, RawZeroStillDiscardsLowAlphaFragments)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.Additive().HasValue());
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    Client::Tests::AddSquare(batch, batch.State(), 5, {1, 0, 0, 0.2f});
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    const auto cells = Cells(1, 1);
    ASSERT_TRUE(cells[0].has_value());
    EXPECT_EQ(cells[0]->red, 0);
    EXPECT_EQ(cells[0]->alpha, 0);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// ZERO/ONE_MINUS_SRC_COLOR over white: 255*(1-c), with one byte of tolerance per channel.
TEST_F(GlParticleMaterialBackendTest, SubtractiveChangesRealFramebufferChannels)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    Client::Tests::AddSquare(batch, {}, 20, {1, 1, 1, 1});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.SubtractiveTail().HasValue());
    Client::Tests::AddSquare(batch, batch.State(), 5, {0.25f, 0.5f, 0.75f, 1});
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    const auto cells = Cells(1, 1);
    ASSERT_TRUE(cells[0].has_value());
    EXPECT_NEAR(cells[0]->red, 191, 1);
    EXPECT_NEAR(cells[0]->green, 128, 1);
    EXPECT_NEAR(cells[0]->blue, 64, 1);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

// A negative selector names no texture (ADR 0032): the real shader draws the vertex color alone, even with a real
// texture bound to the unit and a textured binding published just before.
TEST_F(GlParticleMaterialBackendTest, ANegativeSelectorDrawsTheVertexColorWithoutTheEarlierTexture)
{
    constexpr std::uint16_t Slot = 41;
    const std::array<Client::Data::Textures::LoadedTexture, 1> loaded{Client::Data::Textures::LoadedTexture{
        Slot,
        {},
        Client::Data::Textures::Texture{
            .width = 2,
            .height = 2,
            .textureWidth = 2,
            .textureHeight = 2,
            .format = Client::Data::Textures::PixelFormat::Rgba,
            .pixels = {200, 40, 80, 255, 20, 160, 240, 255, 60, 220, 120, 255, 240, 100, 200, 255}}}};
    Client::Render::Gl::TextureTable textures(Gl());
    ASSERT_TRUE(textures.Load(loaded).HasValue());
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    SlotModels models(Client::Render::TextureSlot{Slot});
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.BindTexture(5).HasValue());
    ASSERT_EQ(backend.State().texture, Client::Render::TextureSlot{Slot});
    ASSERT_TRUE(backend.BindTexture(-0x01234568).HasValue());
    ASSERT_FALSE(backend.State().texture.has_value());
    ASSERT_TRUE(backend.Additive().HasValue());
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    ASSERT_TRUE(backend.Color4({0.5f, 0.75f, 0.25f, 1}).HasValue());
    ASSERT_TRUE(backend.Begin().HasValue());
    const std::array<glm::vec3, 4> corners{glm::vec3{-5, -5, -5}, glm::vec3{5, -5, -5}, glm::vec3{5, 5, -5},
                                           glm::vec3{-5, 5, -5}};
    const std::array<glm::vec2, 4> uv{glm::vec2{0, 0}, glm::vec2{1, 0}, glm::vec2{1, 1}, glm::vec2{0, 1}};
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        ASSERT_TRUE(backend.TexCoord(uv[i]).HasValue());
        ASSERT_TRUE(backend.Vertex(corners[i]).HasValue());
    }
    ASSERT_TRUE(backend.End().HasValue());
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    const auto cells = Cells(2, 2);
    // Every pixel is color * 255 = (127.5, 191.25, 63.75); the texels would give (100, 30, 20) and the like.
    for (const auto& cell : cells)
    {
        ASSERT_TRUE(cell.has_value());
        EXPECT_NEAR(cell->red, 128, 1);
        EXPECT_NEAR(cell->green, 191, 1);
        EXPECT_NEAR(cell->blue, 64, 1);
    }
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

TEST_F(GlParticleMaterialBackendTest, HelperWritesDepthMaskOnceAndHitsDoNotRepeatSink)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    auto functions = Gl();
    functions.depthMask = RecordDepthMask;
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(functions);
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    s_depthForward = &Gl();
    s_depthCalls.clear();
    renderer.Value().Draw(batch, textures, log);
    s_depthForward = nullptr;
    const std::vector<GLboolean> expected{GL_TRUE, GL_FALSE}; // BeginPass, then 6208b0; no tail.
    EXPECT_EQ(s_depthCalls, expected);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

void ClipRectangle(Client::Render::ModelBatch& batch, Client::Render::ModelDrawState state, float left, float right,
                   Client::Render::Color color)
{
    const std::array<Client::Render::ModelVertex, 4> v{Client::Render::ModelVertex{{left, -0.25f, 0}, {0, 0}, color},
                                                       Client::Render::ModelVertex{{right, -0.25f, 0}, {0, 0}, color},
                                                       Client::Render::ModelVertex{{right, 0.25f, 0}, {0, 0}, color},
                                                       Client::Render::ModelVertex{{left, 0.25f, 0}, {0, 0}, color}};
    batch.SetState(state);
    batch.Triangle({v[0], v[1], v[2]});
    batch.Triangle({v[0], v[2], v[3]});
}

// Clip→pixel: (x+1)*32. View translates x+0.5 only in World: [20,28], Eye[4,12], World[52,60].
TEST_F(GlParticleMaterialBackendTest, NonidentityViewSeparatesWorldEyeWorldAcrossPartialCommands)
{
    Client::Render::Pass3D pass;
    pass.viewport = {0, 0, 64, 64};
    pass.view[3][0] = 0.5f;
    Client::Render::ModelBatch batch;
    batch.Begin(pass);
    Client::Render::ModelDrawState world;
    world.depthTest = false;
    ClipRectangle(batch, world, -0.875f, -0.625f, {1, 0, 0, 1});
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    auto eye = batch.State();
    eye.space = Client::Render::ModelCoordinateSpace::Eye;
    ClipRectangle(batch, eye, -0.875f, -0.625f, {0, 1, 0, 1});
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    auto lastWorld = batch.State();
    lastWorld.space = Client::Render::ModelCoordinateSpace::World;
    ClipRectangle(batch, lastWorld, 0.125f, 0.375f, {0, 0, 1, 1});
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    const auto pixels = m_framebuffer->ReadPixels();
    EXPECT_EQ(pixels[32 * 64 + 8], (Client::Render::Gl::Rgba8{0, 255, 0, 255}));
    EXPECT_EQ(pixels[32 * 64 + 24], (Client::Render::Gl::Rgba8{255, 0, 0, 255}));
    EXPECT_EQ(pixels[32 * 64 + 56], (Client::Render::Gl::Rgba8{0, 0, 255, 255}));
    EXPECT_EQ(pixels[32 * 64 + 40], (Client::Render::Gl::Rgba8{0, 0, 0, 0}));
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

TEST_F(GlParticleMaterialBackendTest, AlphaAndTextureStateOnlyReachRealShaderWithoutDraw)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.AlphaInheritDepth().HasValue());
    EXPECT_TRUE(batch.Vertices().empty());
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    EXPECT_EQ(ReadUniform("alphaTest"), 1);
    EXPECT_EQ(ReadUniform("textured"), 1);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}

TEST_F(GlParticleMaterialBackendTest, SubtractiveFogErrorStillExecutesReachedStateOnlyTail)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    auto initialDraw = batch.State();
    initialDraw.alphaTest = true;
    batch.SetState(initialDraw);
    auto initial = Client::Render::ModelBatchParticleState::ForModelPass();
    initial.alphaTest = 0x80;
    initial.fogPolicy = 7;
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models), initial);
    ASSERT_TRUE(backend.SubtractivePrefix().HasValue());
    ASSERT_TRUE(backend.Helper6208f0().HasValue());
    ASSERT_TRUE(backend.Helper6208b0().HasValue());
    const auto result = backend.SubtractiveTail();
    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), std::make_error_code(std::errc::function_not_supported));
    ASSERT_EQ(batch.Commands().size(), 5);
    EXPECT_TRUE(batch.Vertices().empty());
    auto functions = Gl();
    functions.uniform1i = RecordUniform;
    functions.drawArrays = RecordDraw;
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(functions);
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    s_stateForward = &Gl();
    s_uniformCalls.clear();
    s_drawCalls = 0;
    renderer.Value().Draw(batch, textures, log);
    s_stateForward = nullptr;
    GLint program = 0;
    Gl().getIntegerv(GL_CURRENT_PROGRAM, &program);
    const GLint alphaLocation = Gl().getUniformLocation(static_cast<GLuint>(program), "alphaTest");
    const GLint textureLocation = Gl().getUniformLocation(static_cast<GLuint>(program), "textured");
    const GLint fogLocation = Gl().getUniformLocation(static_cast<GLuint>(program), "fog");
    // 620db0 publishes alpha, texture and fog before the tail's two helpers.
    const std::vector<std::pair<GLint, GLint>> expected{
        {alphaLocation, 0}, {textureLocation, 1}, {fogLocation, 0}, {alphaLocation, 0}, {textureLocation, 1}};
    EXPECT_EQ(s_uniformCalls, expected);
    EXPECT_EQ(s_drawCalls, 0);
    EXPECT_EQ(ReadUniform("alphaTest"), 0);
    EXPECT_EQ(ReadUniform("textured"), 1);
    GLint write = -1;
    Gl().getIntegerv(GL_DEPTH_WRITEMASK, &write);
    EXPECT_EQ(write, GL_FALSE);
    Gl().getIntegerv(GL_CULL_FACE, &write);
    EXPECT_EQ(write, GL_FALSE);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}
} // namespace

TEST_F(GlParticleMaterialBackendTest, KalimaDepthTestOperationReachesRealGlWithoutGeometry)
{
    Client::Render::ModelBatch batch;
    batch.Begin(Client::Tests::TestPass({64, 64}));
    auto state = batch.State();
    state.depthTest = false;
    batch.ApplyState(state);
    MaterialModels models;
    Client::Render::ModelBatchParticleBackend backend(std::ref(batch), std::cref(models),
                                                      Client::Render::ModelBatchParticleState::ForModelPass());
    ASSERT_TRUE(backend.Type620850().HasValue());
    auto renderer = Client::Render::Gl::GlModelRenderer::Create(Gl());
    ASSERT_TRUE(renderer.HasValue());
    Client::Render::Gl::TextureTable textures(Gl());
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Debug);
    renderer.Value().Draw(batch, textures, log);
    GLint enabled = 0;
    Gl().getIntegerv(GL_DEPTH_TEST, &enabled);
    EXPECT_EQ(enabled, GL_TRUE);
    EXPECT_EQ(Gl().getError(), static_cast<GLenum>(GL_NO_ERROR));
}
