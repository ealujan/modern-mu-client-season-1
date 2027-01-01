#pragma once

#include "Core/Expected.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlBonePalettes.h"
#include "Render/Gl/GlShader.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace Client::Render::Gl
{
// What GlModelRenderer gives the model program for a draw, which the skinned program is given too. The fog is on when
// it holds a value.
struct GlModelDrawUniforms
{
    // The projection (Eye) or projection * view (World) of the draw's coordinate space.
    glm::mat4 viewProjection{1.0f};
    glm::vec3 eyeDepthAxis{0.0f, 0.0f, 1.0f};
    float eyeDepthOffset = 0.0f;
    bool textured = false;
    bool alphaTest = false;
    bool textureAdd = false;
    std::optional<ModelFog> fog;

    friend bool operator==(const GlModelDrawUniforms&, const GlModelDrawUniforms&) = default;
};

// GlModelRenderer's skinned draws: SkinnedModelVertexShader with ModelFragmentShader (Shaders.h), given a draw's model
// uniforms, its Render::SkinRecipe and Render::SkinnedLook, and where its palette starts. Move-only; needs a live
// context.
class OPENGL_API GlSkinnedModelProgram
{
public:
    // The error carries the GLSL compiler log or the missing uniform. Sets the context's conventions
    // (CreateDrawingProgram, GlConventions.h).
    [[nodiscard]] static Core::Expected<GlSkinnedModelProgram, std::string>
    Create(const Platform::Sdl::GlFunctions& gl);

    GlSkinnedModelProgram(const GlSkinnedModelProgram&) = delete;
    GlSkinnedModelProgram& operator=(const GlSkinnedModelProgram&) = delete;
    GlSkinnedModelProgram(GlSkinnedModelProgram&&) noexcept;
    GlSkinnedModelProgram& operator=(GlSkinnedModelProgram&&) noexcept;
    ~GlSkinnedModelProgram();

    // Makes the program current, reading its rows from `palettes`, which it binds to SkinnedPaletteTextureUnit.
    void Use(const GlBonePalettes& palettes) const;
    // Draws the `corners` corners of the mesh whose VAO is `vertexArray`, skinned by `draw` with its palette from row
    // `firstPaletteRow`, after giving the program `model` where it differs from what the program was last given. Use
    // first; the VAO stays bound.
    void Draw(const GlModelDrawUniforms& model, const SkinnedDraw& draw, std::size_t firstPaletteRow,
              GLuint vertexArray, std::size_t corners);

private:
    // The program's uniforms, in the order of the .cpp's names.
    enum class Uniform : std::uint8_t
    {
        ViewProjection,
        EyeDepthAxis,
        EyeDepthOffset,
        Textured,
        AlphaTest,
        TextureAdd,
        Fog,
        FogColor,
        FogStart,
        FogEnd,
        Position,
        Scale,
        Formula,
        BoneScale,
        FirstPaletteRow,
        Lit,
        Color,
        UvShift,
        Flattened,
        GroundSpread,
        GroundOrigin,
        PaletteRows,
        Count,
    };
    static constexpr std::size_t UniformCount = static_cast<std::size_t>(Uniform::Count);
    using Locations = std::array<GLint, UniformCount>;

    GlSkinnedModelProgram(const Platform::Sdl::GlFunctions& gl, GlShader shader, const Locations& locations);

    [[nodiscard]] GLint At(Uniform uniform) const;
    void SetModelUniforms(const GlModelDrawUniforms& model);
    void SetSkinnedUniforms(const SkinnedDraw& draw, std::size_t firstPaletteRow) const;

    const Platform::Sdl::GlFunctions* m_gl;
    GlShader m_shader;
    Locations m_locations;
    // What the program was last given: GL keeps a program's uniforms, and a draw with the same sets none.
    std::optional<GlModelDrawUniforms> m_given;
};

// Makes the skinned program, as GlSkinnedModelProgram::Create does.
using GlSkinnedProgramMaker =
    std::function<Core::Expected<GlSkinnedModelProgram, std::string>(const Platform::Sdl::GlFunctions&)>;
} // namespace Client::Render::Gl
