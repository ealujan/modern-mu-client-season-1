#include "Render/Gl/GlModelRenderer.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Math/HalfLifeMath.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlBonePalettes.h"
#include "Render/Gl/GlConventions.h"
#include "Render/Gl/GlName.h"
#include "Render/Gl/GlShader.h"
#include "Render/Gl/GlSkinnedMeshes.h"
#include "Render/Gl/GlSkinnedModelProgram.h"
#include "Render/Gl/GlTexture.h"
#include "Render/Gl/Shaders.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ModelDrawSwitches.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/PaletteRows.h"
#include "Render/TextureEnvMode.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

namespace Client::Render::Gl
{
namespace
{
// The VBO is a raw copy of the ModelVertex array: nine packed floats.
static_assert(std::is_standard_layout_v<Render::ModelVertex>);
static_assert(sizeof(Render::ModelVertex) == 9 * sizeof(float));

// glVertexAttribPointer takes the offset inside the VBO as a pointer.
const void* BufferOffset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

void DescribeVertices(const Platform::Sdl::GlFunctions& gl)
{
    constexpr auto stride = static_cast<GLsizei>(sizeof(Render::ModelVertex));
    gl.vertexAttribPointer(ModelPositionLocation, 3, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(Render::ModelVertex, position)));
    gl.enableVertexAttribArray(ModelPositionLocation);
    gl.vertexAttribPointer(ModelUvLocation, 2, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(Render::ModelVertex, uv)));
    gl.enableVertexAttribArray(ModelUvLocation);
    gl.vertexAttribPointer(ModelColorLocation, 4, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(Render::ModelVertex, color)));
    gl.enableVertexAttribArray(ModelColorLocation);
}

// The matrix and the eye depth of a coordinate space. Q-C391: eye |z| also in orthographic, where clip.w is always 1.
// GLM indexes column/row; the Eye pass already has the view applied to its vertices.
GlModelDrawUniforms ViewOf(const Pass3D& pass, ModelCoordinateSpace space)
{
    GlModelDrawUniforms view;
    if (space == ModelCoordinateSpace::Eye)
    {
        view.viewProjection = pass.projection;
        view.eyeDepthAxis = {0.0f, 0.0f, 1.0f};
        view.eyeDepthOffset = 0.0f;
        return view;
    }
    view.viewProjection = pass.projection * pass.view;
    view.eyeDepthAxis = {pass.view[0][2], pass.view[1][2], pass.view[2][2]};
    view.eyeDepthOffset = pass.view[3][2];
    return view;
}
} // namespace

GlModelRenderer::GlModelRenderer(const Platform::Sdl::GlFunctions& gl, GlShader shader, GlName vertexArray,
                                 GlName vertexBuffer, Uniforms uniforms,
                                 Core::Expected<GlSkinnedModelProgram, std::string> skinned)
    : m_gl(&gl), m_shader(std::move(shader)), m_vertexArray(std::move(vertexArray)),
      m_vertexBuffer(std::move(vertexBuffer)), m_uniforms(uniforms), m_skinned(std::move(skinned))
{
}

Core::Expected<GlModelRenderer, std::string> GlModelRenderer::Create(const Platform::Sdl::GlFunctions& gl,
                                                                     const GlSkinnedProgramMaker& makeSkinned)
{
    Core::Expected<GlShader, std::string> shader = CreateDrawingProgram(gl, ModelVertexShader, ModelFragmentShader);
    if (!shader.HasValue())
    {
        return Core::Unexpected(shader.Error());
    }
    const GlShader& program = shader.Value();
    const Uniforms uniforms{.viewProjection = program.UniformLocation(ModelViewProjectionUniform),
                            .eyeDepthAxis = program.UniformLocation(ModelEyeDepthAxisUniform),
                            .eyeDepthOffset = program.UniformLocation(ModelEyeDepthOffsetUniform),
                            .textured = program.UniformLocation(ModelTexturedUniform),
                            .alphaTest = program.UniformLocation(ModelAlphaTestUniform),
                            .textureAdd = program.UniformLocation(ModelTextureAddUniform),
                            .fog = program.UniformLocation(ModelFogUniform),
                            .fogColor = program.UniformLocation(ModelFogColorUniform),
                            .fogStart = program.UniformLocation(ModelFogStartUniform),
                            .fogEnd = program.UniformLocation(ModelFogEndUniform)};
    for (const auto& [location, name] :
         {std::pair{uniforms.viewProjection, ModelViewProjectionUniform},
          std::pair{uniforms.eyeDepthAxis, ModelEyeDepthAxisUniform},
          std::pair{uniforms.eyeDepthOffset, ModelEyeDepthOffsetUniform},
          std::pair{uniforms.textured, ModelTexturedUniform}, std::pair{uniforms.alphaTest, ModelAlphaTestUniform},
          std::pair{uniforms.textureAdd, ModelTextureAddUniform}, std::pair{uniforms.fog, ModelFogUniform},
          std::pair{uniforms.fogColor, ModelFogColorUniform}, std::pair{uniforms.fogStart, ModelFogStartUniform},
          std::pair{uniforms.fogEnd, ModelFogEndUniform}})
    {
        if (location < 0)
        {
            return Core::Unexpected(std::string("el shader del 3D no tiene el uniform ") + name);
        }
    }

    Core::Expected<GlSkinnedModelProgram, std::string> skinned = makeSkinned(gl);
    GlName vertexArray = GenVertexArray(gl);
    GlName vertexBuffer = GenBuffer(gl);
    gl.bindVertexArray(vertexArray.Get());
    gl.bindBuffer(GL_ARRAY_BUFFER, vertexBuffer.Get());
    DescribeVertices(gl);
    gl.bindVertexArray(0);
    return GlModelRenderer(gl, std::move(shader).Value(), std::move(vertexArray), std::move(vertexBuffer), uniforms,
                           std::move(skinned));
}

bool GlModelRenderer::CanSkin() const
{
    return m_skinned.HasValue();
}

const std::string& GlModelRenderer::SkinnedProgramError() const
{
    return m_skinned.Error();
}

const GlTexture* GlModelRenderer::FindTheTexture(const ModelDrawState& state, const TextureTable& textures,
                                                 Core::Log& log)
{
    if (!state.texture.has_value())
        return nullptr;
    const GlTexture* texture = textures.Find(*state.texture);
    // Warn once per slot: insert reports whether it is new.
    if (texture == nullptr && m_warnedSlots.insert(state.texture->value).second)
    {
        log.Warning("el slot {:#x} no tiene textura: lo que lo usa sale sin textura (Q-C29)", state.texture->value);
    }
    return texture;
}

void GlModelRenderer::BindTheTexture(bool texture2d, const GlTexture* texture) const
{
    if (texture != nullptr)
    {
        m_gl->bindTexture(GL_TEXTURE_2D, texture->Name());
    }
    m_gl->uniform1i(m_uniforms.textured, texture != nullptr && texture2d ? 1 : 0);
}

void GlModelRenderer::Draw(const ModelBatch& batch, const TextureTable& textures, Core::Log& log)
{
    DrawCommands(batch, textures, nullptr, log);
}

void GlModelRenderer::Draw(const ModelBatch& batch, const TextureTable& textures, const GlSkinnedMeshes& meshes,
                           const GlBonePalettes& palettes, Core::Log& log)
{
    const SkinnedSources sources{.meshes = &meshes, .palettes = &palettes};
    DrawCommands(batch, textures, &sources, log);
}

void GlModelRenderer::DrawCommands(const ModelBatch& batch, const TextureTable& textures, const SkinnedSources* sources,
                                   Core::Log& log)
{
    BeginPass(batch);
    auto space = ModelCoordinateSpace::World;
    for (const ModelDrawCommand& command : batch.Commands())
    {
        // Its corners are not in the batch: never read as vertices, it is skinned or left out.
        if (command.skinned.has_value())
        {
            if (sources != nullptr && CanSkin())
                DrawSkinned(batch, command, textures, *sources, log);
            continue;
        }
        UseModelProgram();
        if (command.operation == ModelStateOperation::Fog)
        {
            SetFog(command.fog);
            continue;
        }
        if (command.operation == ModelStateOperation::TextureEnv)
        {
            m_gl->uniform1i(m_uniforms.textureAdd, command.textureEnv == TextureEnvMode::Add ? 1 : 0);
            continue;
        }
        if (command.operation != ModelStateOperation::Draw && command.operation != ModelStateOperation::Binding)
        {
            SetOperation(command.state, command.operation);
            continue;
        }
        const GlTexture* texture = FindTheTexture(command.state, textures, log);
        if (command.operation == ModelStateOperation::Binding)
        {
            BindTheTexture(command.state.texture2d.value_or(true), texture);
            continue;
        }
        const ModelDrawSwitches switches = SwitchesOf(command);
        SetDrawState(command.state.blend, switches);
        BindTheTexture(switches.texture2d, texture);
        m_gl->uniform1i(m_uniforms.alphaTest, switches.alphaTest ? 1 : 0);
        SetTextureEnvAndFog(switches, command.fog);
        if (space != command.state.space)
        {
            space = command.state.space;
            SetViewProjection(batch, space);
        }
        m_gl->drawArrays(GL_TRIANGLES, static_cast<GLint>(command.firstVertex),
                         static_cast<GLsizei>(command.vertexCount));
    }
    UseModelProgram();
}

// The model program's state for the draw, as the loop above sets it, given to the skinned program instead. Only the
// GL state (blend, culling, depth, the bound texture) is shared by both programs.
void GlModelRenderer::DrawSkinned(const ModelBatch& batch, const ModelDrawCommand& command,
                                  const TextureTable& textures, const SkinnedSources& sources, Core::Log& log)
{
    const SkinnedDraw& draw = *command.skinned;
    const GLuint vertexArray = sources.meshes->VertexArray(draw.key);
    const std::optional<std::size_t> bonesNeeded = sources.meshes->BonesNeeded(draw.key);
    const std::span<const Math::BoneTransform> palette = batch.Palette(draw.palette);
    if (vertexArray == 0 || !bonesNeeded.has_value() || palette.empty() || palette.size() < *bonesNeeded)
        return;
    const GlTexture* texture = FindTheTexture(command.state, textures, log);
    const ModelDrawSwitches switches = SwitchesOf(command);
    SetDrawState(command.state.blend, switches);
    if (texture != nullptr)
        m_gl->bindTexture(GL_TEXTURE_2D, texture->Name());
    if (!m_skinnedProgramCurrent)
    {
        m_skinned.Value().Use(*sources.palettes);
        m_skinnedProgramCurrent = true;
    }
    GlModelDrawUniforms model = ViewOf(batch.Pass(), command.state.space);
    model.textured = texture != nullptr && switches.texture2d;
    model.alphaTest = switches.alphaTest;
    model.textureAdd = switches.textureAdd;
    model.fog = command.fog;
    m_skinned.Value().Draw(model, draw, FirstPaletteRow(batch, palette), vertexArray, command.vertexCount);
}

void GlModelRenderer::UseModelProgram()
{
    if (!m_skinnedProgramCurrent)
        return;
    m_gl->useProgram(m_shader.Program());
    m_gl->bindVertexArray(m_vertexArray.Get());
    m_skinnedProgramCurrent = false;
}

// Matrices/VBO of each batch. Only the 620db0 pass resets the material; 6213e0 and the flushes do not.
void GlModelRenderer::BeginPass(const ModelBatch& batch) const
{
    const Pass3D& pass = batch.Pass();
    m_gl->viewport(pass.viewport.x, pass.viewport.y, pass.viewport.z, pass.viewport.w);
    m_gl->useProgram(m_shader.Program());
    m_gl->bindVertexArray(m_vertexArray.Get());
    m_gl->bindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer.Get());
    m_gl->bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.Vertices().size_bytes()), batch.Vertices().data(),
                     GL_STREAM_DRAW);
    SetViewProjection(batch, ModelCoordinateSpace::World);
    if (batch.InitializesMaterial())
    {
        // 620eea..620f4c: alpha off; texture/depth/cull on; depth write and LEQUAL.
        m_gl->uniform1i(m_uniforms.alphaTest, 0);
        m_gl->uniform1i(m_uniforms.textured, 1);
        // 620f52..620fa5: the zero policy disables fog even in an empty pass.
        m_gl->uniform1i(m_uniforms.fog, 0);
        m_gl->enable(GL_DEPTH_TEST);
        m_gl->depthFunc(GL_LEQUAL);
        m_gl->enable(GL_CULL_FACE);
        m_gl->depthMask(GL_TRUE);
        // 0x495949: the card portrait clears depth with the mask already on (0x620890).
        if (pass.clearDepth)
            m_gl->clear(GL_DEPTH_BUFFER_BIT);
    }
}

void GlModelRenderer::SetViewProjection(const ModelBatch& batch, ModelCoordinateSpace space) const
{
    const GlModelDrawUniforms view = ViewOf(batch.Pass(), space);
    // GL_FALSE: GLM is column-major. The space belongs to the command, even in World/Eye/World.
    m_gl->uniformMatrix4fv(m_uniforms.viewProjection, 1, GL_FALSE, glm::value_ptr(view.viewProjection));
    const glm::vec3& axis = view.eyeDepthAxis;
    m_gl->uniform3f(m_uniforms.eyeDepthAxis, axis.x, axis.y, axis.z);
    m_gl->uniform1f(m_uniforms.eyeDepthOffset, view.eyeDepthOffset);
}

// glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE) and glFog (0x42b0a0) or glDisable(GL_FOG): the command carries both,
// and without fog the color, start and end are unused.
void GlModelRenderer::SetTextureEnvAndFog(const ModelDrawSwitches& switches, const std::optional<ModelFog>& fog) const
{
    m_gl->uniform1i(m_uniforms.textureAdd, switches.textureAdd ? 1 : 0);
    SetFog(fog);
}

void GlModelRenderer::SetFog(const std::optional<ModelFog>& fog) const
{
    if (!fog.has_value())
    {
        m_gl->uniform1i(m_uniforms.fog, 0);
        return;
    }
    const ModelFog& enabled = *fog;
    m_gl->uniform1i(m_uniforms.fog, 1);
    m_gl->uniform3f(m_uniforms.fogColor, enabled.color.x, enabled.color.y, enabled.color.z);
    m_gl->uniform1f(m_uniforms.fogStart, enabled.start);
    m_gl->uniform1f(m_uniforms.fogEnd, enabled.end);
}

// 0x620980, 0x620a00(1), 0x620a90, the two shadows of 0x4eff40, 0x620b10 and 0x620870 with flag 0x2000.
void GlModelRenderer::SetDrawState(ModelBlend blend, const ModelDrawSwitches& switches) const
{
    SetBlend(blend);
    (switches.cull ? m_gl->enable : m_gl->disable)(GL_CULL_FACE);
    m_gl->depthMask(switches.depthWrite ? GL_TRUE : GL_FALSE);

    if (switches.depthTest)
    {
        m_gl->enable(GL_DEPTH_TEST);
    }
    else
    {
        m_gl->disable(GL_DEPTH_TEST);
    }
}
// Same factors as the legacy path; the partial operations do not touch cull/write.
void GlModelRenderer::SetBlend(ModelBlend blend) const
{
    switch (blend)
    {
    case ModelBlend::Opaque:
    case ModelBlend::Shadow:
        m_gl->disable(GL_BLEND);
        break;
    case ModelBlend::Subtractive:
        m_gl->enable(GL_BLEND);
        m_gl->blendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
        break;
    case ModelBlend::Multiplicative:
        m_gl->enable(GL_BLEND);
        m_gl->blendFunc(GL_ZERO, GL_SRC_COLOR);
        break;
    case ModelBlend::Additive:
        m_gl->enable(GL_BLEND);
        m_gl->blendFunc(GL_ONE, GL_ONE);
        break;
    case ModelBlend::InverseColorAdditive:
        m_gl->enable(GL_BLEND);
        m_gl->blendFunc(GL_ONE_MINUS_SRC_COLOR, GL_ONE);
        break;
    case ModelBlend::Alpha:
    case ModelBlend::BlendedShadow:
        m_gl->enable(GL_BLEND);
        m_gl->blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        break;
    }
}

void GlModelRenderer::SetOperation(const ModelDrawState& state, ModelStateOperation operation) const
{
    switch (operation)
    {
    case ModelStateOperation::Blend:
        SetBlend(state.blend);
        break;
    case ModelStateOperation::Cull:
        if (state.cullEnabled.has_value())
            (*state.cullEnabled ? m_gl->enable : m_gl->disable)(GL_CULL_FACE);
        break;
    case ModelStateOperation::DepthTest:
        (state.depthTest ? m_gl->enable : m_gl->disable)(GL_DEPTH_TEST);
        break;
    case ModelStateOperation::DepthWrite:
        if (state.depthWrite.has_value())
            m_gl->depthMask(*state.depthWrite ? GL_TRUE : GL_FALSE);
        break;
    case ModelStateOperation::AlphaTest:
        if (state.alphaTest.has_value())
            m_gl->uniform1i(m_uniforms.alphaTest, *state.alphaTest ? 1 : 0);
        break;
    case ModelStateOperation::Texture2d:
        if (state.texture2d.has_value())
            m_gl->uniform1i(m_uniforms.textured, *state.texture2d ? 1 : 0);
        break;
    case ModelStateOperation::Draw:
    case ModelStateOperation::Binding:
    case ModelStateOperation::TextureEnv:
    case ModelStateOperation::Fog:
        break;
    }
}
} // namespace Client::Render::Gl
