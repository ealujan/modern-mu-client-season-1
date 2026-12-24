#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlBonePalettes.h"
#include "Render/Gl/GlName.h"
#include "Render/Gl/GlShader.h"
#include "Render/Gl/GlSkinnedMeshes.h"
#include "Render/Gl/GlSkinnedModelProgram.h"
#include "Render/Gl/GlTexture.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ModelBatch.h"
#include "Render/ModelDrawSwitches.h"
#include "Render/ModelFog.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>

// Sets 0x620db0's state (viewport, perspective and view, GL_LEQUAL depth test, culling, depth write) and draws each
// range in order with 0x4ecc30's blend (06 § El modelo en el binario). Like the original, it leaves the last range's
// state (the 2D turns depth and culling off) and never calls glCullFace: GL's GL_BACK stays, and the faces in front
// are GL_CCW's, also where the context draws with Vulkan's conventions, whose glFrontFace(GL_CW) keeps them
// (GlConventions.h).
namespace Client::Render::Gl
{
class OPENGL_API GlModelRenderer
{
public:
    // The error carries the GLSL compiler log or the missing uniform of the model program. Sets the context's
    // conventions (CreateDrawingProgram, GlConventions.h). The skinned program comes from `makeSkinned`; one it cannot
    // make leaves the renderer without skinning (CanSkin) instead of failing.
    [[nodiscard]] static Core::Expected<GlModelRenderer, std::string>
    Create(const Platform::Sdl::GlFunctions& gl,
           const GlSkinnedProgramMaker& makeSkinned = GlSkinnedModelProgram::Create);

    // Into the bound framebuffer. A range whose slot `textures` lacks draws untextured with its vertex colors (Q-C29:
    // the original binds name 0 for a slot that never had a texture), and the slot is warned once in `log`. A skinned
    // draw is left out: its corners are not in the batch.
    void Draw(const ModelBatch& batch, const TextureTable& textures, Core::Log& log);
    // The same, with each skinned draw skinned by the skinned program (GlSkinnedModelProgram) from its mesh's corners
    // in `meshes` and its palette's rows in `palettes`, which hold the batch's palettes. A skinned draw whose mesh
    // `meshes` lacks, or whose palette lacks a bone the mesh names, is left out, as ExpandSkinnedDraws leaves one out;
    // so is every skinned draw of a renderer that cannot skin.
    void Draw(const ModelBatch& batch, const TextureTable& textures, const GlSkinnedMeshes& meshes,
              const GlBonePalettes& palettes, Core::Log& log);
    // Whether the skinned program was made, and why not, which only a renderer that cannot skin has.
    [[nodiscard]] bool CanSkin() const;
    [[nodiscard]] const std::string& SkinnedProgramError() const;

private:
    struct Uniforms
    {
        GLint viewProjection = -1;
        GLint eyeDepthAxis = -1;
        GLint eyeDepthOffset = -1;
        GLint textured = -1;
        GLint alphaTest = -1;
        GLint textureAdd = -1;
        GLint fog = -1;
        GLint fogColor = -1;
        GLint fogStart = -1;
        GLint fogEnd = -1;
    };

    // Where the skinned draws find their corners and their palettes' rows.
    struct SkinnedSources
    {
        const GlSkinnedMeshes* meshes = nullptr;
        const GlBonePalettes* palettes = nullptr;
    };

    GlModelRenderer(const Platform::Sdl::GlFunctions& gl, GlShader shader, GlName vertexArray, GlName vertexBuffer,
                    Uniforms uniforms, Core::Expected<GlSkinnedModelProgram, std::string> skinned);

    // Draw's commands in order; without `sources`, the skinned draws are left out.
    void DrawCommands(const ModelBatch& batch, const TextureTable& textures, const SkinnedSources* sources,
                      Core::Log& log);
    // A skinned draw with the skinned program, which stays current for the next one.
    void DrawSkinned(const ModelBatch& batch, const ModelDrawCommand& command, const TextureTable& textures,
                     const SkinnedSources& sources, Core::Log& log);
    // Back to the model program and its VAO where a skinned draw left the skinned ones.
    void UseModelProgram();

    // 0x620db0's state for `batch`'s pass, with its vertices uploaded.
    void BeginPass(const ModelBatch& batch) const;
    void SetDrawState(ModelBlend blend, const ModelDrawSwitches& switches) const;
    void SetBlend(ModelBlend blend) const;
    void SetOperation(const ModelDrawState& state, ModelStateOperation operation) const;
    void SetViewProjection(const ModelBatch& batch, ModelCoordinateSpace space) const;
    // Not part of the material: they come with each command.
    void SetTextureEnvAndFog(const ModelDrawSwitches& switches, const std::optional<ModelFog>& fog) const;
    const GlTexture* FindTheTexture(const ModelDrawState& state, const TextureTable& textures, Core::Log& log);
    void BindTheTexture(bool texture2d, const GlTexture* texture) const;
    void SetFog(const std::optional<ModelFog>& fog) const;

    const Platform::Sdl::GlFunctions* m_gl;
    GlShader m_shader;
    GlName m_vertexArray;
    GlName m_vertexBuffer;
    Uniforms m_uniforms;
    // The skinned program, or why it could not be made.
    Core::Expected<GlSkinnedModelProgram, std::string> m_skinned;
    // Whether the skinned program and a mesh's VAO are current, which the model's uniforms must not reach.
    bool m_skinnedProgramCurrent = false;
    std::set<std::uint16_t> m_warnedSlots;
};
} // namespace Client::Render::Gl
