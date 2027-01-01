#include "Render/Gl/GlSkinnedModelProgram.h"

#include "Core/Expected.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlBonePalettes.h"
#include "Render/Gl/GlConventions.h"
#include "Render/Gl/GlShader.h"
#include "Render/Gl/Shaders.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/Skin/SkinRecipe.h"
#include "Render/SpriteVertex.h"

#include <glm/gtc/type_ptr.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

namespace Client::Render::Gl
{
namespace
{
// GlSkinnedModelProgram::Uniform's names, in its order: the model program's, then the skinned draw's.
constexpr std::array UniformNames{ModelViewProjectionUniform,
                                  ModelEyeDepthAxisUniform,
                                  ModelEyeDepthOffsetUniform,
                                  ModelTexturedUniform,
                                  ModelAlphaTestUniform,
                                  ModelTextureAddUniform,
                                  ModelFogUniform,
                                  ModelFogColorUniform,
                                  ModelFogStartUniform,
                                  ModelFogEndUniform,
                                  SkinnedPositionUniform,
                                  SkinnedScaleUniform,
                                  SkinnedFormulaUniform,
                                  SkinnedBoneScaleUniform,
                                  SkinnedFirstPaletteRowUniform,
                                  SkinnedLitUniform,
                                  SkinnedColorUniform,
                                  SkinnedUvShiftUniform,
                                  SkinnedFlattenedUniform,
                                  SkinnedGroundSpreadUniform,
                                  SkinnedGroundOriginUniform,
                                  SkinnedPaletteRowsUniform};
// SkinnedModelVertexShader's FormulaWorld and FormulaAroundBones.
static_assert(static_cast<GLint>(SkinFormula::World) == 1);
static_assert(static_cast<GLint>(SkinFormula::AroundBones) == 2);
} // namespace

GlSkinnedModelProgram::GlSkinnedModelProgram(const Platform::Sdl::GlFunctions& gl, GlShader shader,
                                             const Locations& locations)
    : m_gl(&gl), m_shader(std::move(shader)), m_locations(locations)
{
}

GlSkinnedModelProgram::GlSkinnedModelProgram(GlSkinnedModelProgram&&) noexcept = default;
GlSkinnedModelProgram& GlSkinnedModelProgram::operator=(GlSkinnedModelProgram&&) noexcept = default;
GlSkinnedModelProgram::~GlSkinnedModelProgram() = default;

Core::Expected<GlSkinnedModelProgram, std::string> GlSkinnedModelProgram::Create(const Platform::Sdl::GlFunctions& gl)
{
    static_assert(UniformNames.size() == UniformCount);
    Core::Expected<GlShader, std::string> shader =
        CreateDrawingProgram(gl, SkinnedModelVertexShader, ModelFragmentShader);
    if (!shader.HasValue())
    {
        return Core::Unexpected("el shader de los modelos animados: " + shader.Error());
    }
    Locations locations{};
    for (std::size_t uniform = 0; uniform < UniformCount; ++uniform)
    {
        locations[uniform] = shader.Value().UniformLocation(UniformNames[uniform]);
        if (locations[uniform] < 0)
        {
            return Core::Unexpected(std::string("el shader de los modelos animados no tiene el uniform ") +
                                    UniformNames[uniform]);
        }
    }
    return GlSkinnedModelProgram(gl, std::move(shader).Value(), locations);
}

GLint GlSkinnedModelProgram::At(Uniform uniform) const
{
    return m_locations[static_cast<std::size_t>(uniform)];
}

// The unit is set with the program current, so that creating the program sets no uniform.
void GlSkinnedModelProgram::Use(const GlBonePalettes& palettes) const
{
    m_gl->useProgram(m_shader.Program());
    m_gl->uniform1i(At(Uniform::PaletteRows), static_cast<GLint>(SkinnedPaletteTextureUnit));
    palettes.Bind(SkinnedPaletteTextureUnit);
}

void GlSkinnedModelProgram::Draw(const GlModelDrawUniforms& model, const SkinnedDraw& draw, std::size_t firstPaletteRow,
                                 GLuint vertexArray, std::size_t corners)
{
    SetModelUniforms(model);
    SetSkinnedUniforms(draw, firstPaletteRow);
    m_gl->bindVertexArray(vertexArray);
    m_gl->drawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(corners));
}

// As GlModelRenderer sets them on the model program: the matrix column-major as glm keeps it, the flags as int and the
// fog's color, start and end only with the fog on.
void GlSkinnedModelProgram::SetModelUniforms(const GlModelDrawUniforms& model)
{
    if (m_given == model)
        return;
    m_gl->uniformMatrix4fv(At(Uniform::ViewProjection), 1, GL_FALSE, glm::value_ptr(model.viewProjection));
    m_gl->uniform3f(At(Uniform::EyeDepthAxis), model.eyeDepthAxis.x, model.eyeDepthAxis.y, model.eyeDepthAxis.z);
    m_gl->uniform1f(At(Uniform::EyeDepthOffset), model.eyeDepthOffset);
    m_gl->uniform1i(At(Uniform::Textured), model.textured ? 1 : 0);
    m_gl->uniform1i(At(Uniform::AlphaTest), model.alphaTest ? 1 : 0);
    m_gl->uniform1i(At(Uniform::TextureAdd), model.textureAdd ? 1 : 0);
    m_gl->uniform1i(At(Uniform::Fog), model.fog.has_value() ? 1 : 0);
    if (model.fog.has_value())
    {
        const ModelFog& fog = *model.fog;
        m_gl->uniform3f(At(Uniform::FogColor), fog.color.x, fog.color.y, fog.color.z);
        m_gl->uniform1f(At(Uniform::FogStart), fog.start);
        m_gl->uniform1f(At(Uniform::FogEnd), fog.end);
    }
    m_given = model;
}

// SkinnedModel.vert.hlsl's SkinnedDrawUniforms, by the same names.
void GlSkinnedModelProgram::SetSkinnedUniforms(const SkinnedDraw& draw, std::size_t firstPaletteRow) const
{
    const SkinRecipe& recipe = draw.recipe;
    const Color& color = draw.look.color;
    m_gl->uniform3f(At(Uniform::Position), recipe.position.x, recipe.position.y, recipe.position.z);
    m_gl->uniform1f(At(Uniform::Scale), recipe.scale);
    m_gl->uniform1i(At(Uniform::Formula), static_cast<GLint>(recipe.formula));
    m_gl->uniform1f(At(Uniform::BoneScale), recipe.boneScale);
    m_gl->uniform1ui(At(Uniform::FirstPaletteRow), static_cast<GLuint>(firstPaletteRow));
    m_gl->uniform1i(At(Uniform::Lit), draw.look.lit ? 1 : 0);
    m_gl->uniform4f(At(Uniform::Color), color.red, color.green, color.blue, color.alpha);
    m_gl->uniform2f(At(Uniform::UvShift), draw.look.uvShift.x, draw.look.uvShift.y);
    m_gl->uniform1i(At(Uniform::Flattened), recipe.ground.has_value() ? 1 : 0);
    if (recipe.ground.has_value())
    {
        const glm::vec3& origin = recipe.ground->origin;
        m_gl->uniform1f(At(Uniform::GroundSpread), recipe.ground->spread);
        m_gl->uniform3f(At(Uniform::GroundOrigin), origin.x, origin.y, origin.z);
    }
}
} // namespace Client::Render::Gl
