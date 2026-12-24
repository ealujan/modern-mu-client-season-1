#include "Render/Gl/GlGuiRenderer.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlConventions.h"
#include "Render/Gl/GlName.h"
#include "Render/Gl/GlShader.h"
#include "Render/Gl/GlTexture.h"
#include "Render/Gl/Shaders.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstddef>
#include <vector>
#include <initializer_list>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace Client::Render::Gl
{
namespace
{
// The VBO is a raw copy of the GuiVertex array: position, four color floats and uv.
static_assert(std::is_standard_layout_v<GuiVertex>);
static_assert(sizeof(GuiVertex) == 32);

const void* BufferOffset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}

void DescribeVertices(const Platform::Sdl::GlFunctions& gl)
{
    constexpr auto stride = static_cast<GLsizei>(sizeof(GuiVertex));
    gl.vertexAttribPointer(GuiPositionLocation, 2, GL_FLOAT, GL_FALSE, stride,
                           BufferOffset(offsetof(GuiVertex, position)));
    gl.enableVertexAttribArray(GuiPositionLocation);
    gl.vertexAttribPointer(GuiColorLocation, 4, GL_FLOAT, GL_FALSE, stride, BufferOffset(offsetof(GuiVertex, color)));
    gl.enableVertexAttribArray(GuiColorLocation);
    gl.vertexAttribPointer(GuiUvLocation, 2, GL_FLOAT, GL_FALSE, stride, BufferOffset(offsetof(GuiVertex, uv)));
    gl.enableVertexAttribArray(GuiUvLocation);
}

GLint Query(const Platform::Sdl::GlFunctions& gl, GLenum name)
{
    GLint value = 0;
    gl.getIntegerv(name, &value);
    return value;
}

// The vertices of the command's triangles, in index order; an index past the mesh drops its triangle.
void AppendTriangles(const GuiDrawList& list, GuiMeshId mesh, std::vector<GuiVertex>& out)
{
    const auto vertices = list.Vertices(mesh);
    const auto indices = list.Indices(mesh);
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        if (indices[i] >= vertices.size() || indices[i + 1] >= vertices.size() || indices[i + 2] >= vertices.size())
        {
            continue;
        }
        out.push_back(vertices[indices[i]]);
        out.push_back(vertices[indices[i + 1]]);
        out.push_back(vertices[indices[i + 2]]);
    }
}

struct Range
{
    std::size_t first = 0;
    std::size_t count = 0;
    const GuiDrawCommand* command = nullptr;
    const GlTexture* texture = nullptr;
};

// The commands that draw something, each with its first triangle and triangle count in `triangles`.
std::vector<Range> ExpandCommands(const GuiDrawList& list, const TextureTable& textures,
                                  std::vector<GuiVertex>& triangles)
{
    std::vector<Range> ranges;
    for (const GuiDrawCommand& command : list.Commands())
    {
        const GlTexture* texture = nullptr;
        if (command.texture.has_value())
        {
            texture = textures.Find(*command.texture);
            if (texture == nullptr)
            {
                continue;
            }
        }
        const std::size_t first = triangles.size();
        AppendTriangles(list, command.mesh, triangles);
        if (triangles.size() > first)
        {
            ranges.push_back({first, triangles.size() - first, &command, texture});
        }
    }
    return ranges;
}

// The bindings and the texture unit's binding that Draw changes; RestoreState puts them back.
struct SavedState
{
    GLuint program = 0;
    GLuint vertexArray = 0;
    GLuint buffer = 0;
    GLuint texture = 0;
};

SavedState SaveState(const Platform::Sdl::GlFunctions& gl)
{
    return {.program = static_cast<GLuint>(Query(gl, GL_CURRENT_PROGRAM)),
            .vertexArray = static_cast<GLuint>(Query(gl, GL_VERTEX_ARRAY_BINDING)),
            .buffer = static_cast<GLuint>(Query(gl, GL_ARRAY_BUFFER_BINDING)),
            .texture = static_cast<GLuint>(Query(gl, GL_TEXTURE_BINDING_2D))};
}

void RestoreState(const Platform::Sdl::GlFunctions& gl, const SavedState& saved)
{
    gl.disable(GL_SCISSOR_TEST);
    gl.bindTexture(GL_TEXTURE_2D, saved.texture);
    gl.bindBuffer(GL_ARRAY_BUFFER, saved.buffer);
    gl.bindVertexArray(saved.vertexArray);
    gl.useProgram(saved.program);
}

// The 2D's state: no depth or culling, blending on (each command sets its factors), the GUI program with its vertex
// layout.
void SetUpDraw(const Platform::Sdl::GlFunctions& gl, GLuint program, GLuint vertexArray, GLuint vertexBuffer,
               Core::PixelSize screen)
{
    gl.viewport(0, 0, screen.width, screen.height);
    gl.disable(GL_DEPTH_TEST);
    gl.disable(GL_CULL_FACE);
    gl.enable(GL_BLEND);
    gl.useProgram(program);
    gl.bindVertexArray(vertexArray);
    gl.bindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
}

void SetScissor(const Platform::Sdl::GlFunctions& gl, const std::optional<GuiScissor>& scissor, Core::PixelSize screen)
{
    if (!scissor.has_value())
    {
        gl.disable(GL_SCISSOR_TEST);
        return;
    }
    // GL counts rows from the bottom.
    const GuiScissor& box = *scissor;
    gl.enable(GL_SCISSOR_TEST);
    gl.scissor(box.x, screen.height - box.y - box.height, box.width, box.height);
}

// RmlUi's premultiplied blend, or GlSpriteRenderer's for the ported 2D's: Opaque's (GL_ONE, GL_ZERO) outputs the color
// as no blend does.
void SetBlendFunc(const Platform::Sdl::GlFunctions& gl, GuiBlend blend)
{
    switch (blend)
    {
    case GuiBlend::Premultiplied:
        gl.blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        return;
    case GuiBlend::Alpha:
    case GuiBlend::AlphaNoTest:
        gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        return;
    case GuiBlend::Opaque:
        gl.blendFunc(GL_ONE, GL_ZERO);
        return;
    case GuiBlend::Additive:
        gl.blendFunc(GL_ONE, GL_ONE);
        return;
    }
}

// The uniforms a command sets.
struct CommandUniforms
{
    GLint textured = -1;
    GLint translation = -1;
    GLint alphaReference = -1;
    GLint spriteSpace = -1;
};

void DrawRange(const Platform::Sdl::GlFunctions& gl, const Range& range, const CommandUniforms& uniforms,
               Core::PixelSize screen)
{
    const GuiDrawCommand& command = *range.command;
    SetScissor(gl, command.scissor, screen);
    SetBlendFunc(gl, command.blend);
    if (range.texture != nullptr)
    {
        gl.bindTexture(GL_TEXTURE_2D, range.texture->Name());
    }
    gl.uniform1i(uniforms.textured, range.texture != nullptr ? 1 : 0);
    gl.uniform2f(uniforms.translation, command.translation.x, command.translation.y);
    gl.uniform1f(uniforms.alphaReference, AlphaReferenceOf(command.blend));
    gl.uniform1i(uniforms.spriteSpace, UsesSpriteSpace(command.blend) ? 1 : 0);
    gl.drawArrays(GL_TRIANGLES, static_cast<GLint>(range.first), static_cast<GLsizei>(range.count));
}
} // namespace

GlGuiRenderer::GlGuiRenderer(const Platform::Sdl::GlFunctions& gl, GlShader shader, GlName vertexArray,
                             GlName vertexBuffer, Uniforms uniforms)
    : m_gl(&gl), m_shader(std::move(shader)), m_vertexArray(std::move(vertexArray)),
      m_vertexBuffer(std::move(vertexBuffer)), m_uniforms(uniforms)
{
}

Core::Expected<GlGuiRenderer, std::string> GlGuiRenderer::Create(const Platform::Sdl::GlFunctions& gl)
{
    Core::Expected<GlShader, std::string> shader = CreateDrawingProgram(gl, GuiVertexShader, GuiFragmentShader);
    if (!shader.HasValue())
    {
        return Core::Unexpected(shader.Error());
    }
    const Uniforms uniforms{.screen = shader.Value().UniformLocation(GuiScreenUniform),
                            .translation = shader.Value().UniformLocation(GuiTranslationUniform),
                            .textured = shader.Value().UniformLocation(GuiTexturedUniform),
                            .alphaReference = shader.Value().UniformLocation(GuiAlphaReferenceUniform),
                            .projection = shader.Value().UniformLocation(GuiProjectionUniform),
                            .spriteSpace = shader.Value().UniformLocation(GuiSpriteSpaceUniform)};
    for (const auto& [location, name] :
         {std::pair{uniforms.screen, GuiScreenUniform}, std::pair{uniforms.translation, GuiTranslationUniform},
          std::pair{uniforms.textured, GuiTexturedUniform},
          std::pair{uniforms.alphaReference, GuiAlphaReferenceUniform},
          std::pair{uniforms.projection, GuiProjectionUniform}, std::pair{uniforms.spriteSpace, GuiSpriteSpaceUniform}})
    {
        if (location < 0)
        {
            return Core::Unexpected(std::string("the GUI shader has no uniform ") + name);
        }
    }

    const GLint previousVertexArray = Query(gl, GL_VERTEX_ARRAY_BINDING);
    const GLint previousBuffer = Query(gl, GL_ARRAY_BUFFER_BINDING);
    GlName vertexArray = GenVertexArray(gl);
    GlName vertexBuffer = GenBuffer(gl);
    gl.bindVertexArray(vertexArray.Get());
    gl.bindBuffer(GL_ARRAY_BUFFER, vertexBuffer.Get());
    DescribeVertices(gl);
    gl.bindVertexArray(static_cast<GLuint>(previousVertexArray));
    gl.bindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previousBuffer));
    return GlGuiRenderer(gl, std::move(shader).Value(), std::move(vertexArray), std::move(vertexBuffer), uniforms);
}

void GlGuiRenderer::Draw(const GuiDrawList& list, const TextureTable& textures, Core::PixelSize screen)
{
    if (list.Commands().empty())
    {
        return;
    }
    m_triangles.clear();
    const std::vector<Range> ranges = ExpandCommands(list, textures, m_triangles);
    if (ranges.empty())
    {
        return;
    }

    const SavedState previous = SaveState(*m_gl);
    SetUpDraw(*m_gl, m_shader.Program(), m_vertexArray.Get(), m_vertexBuffer.Get(), screen);
    m_gl->bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_triangles.size() * sizeof(GuiVertex)),
                     m_triangles.data(), GL_STREAM_DRAW);
    m_gl->uniform2f(m_uniforms.screen, static_cast<float>(screen.width), static_cast<float>(screen.height));
    // GlRenderer::Upload's: gluOrtho2D(0, W, 0, H).
    const glm::mat4 projection =
        glm::ortho(0.0f, static_cast<float>(screen.width), 0.0f, static_cast<float>(screen.height));
    m_gl->uniformMatrix4fv(m_uniforms.projection, 1, GL_FALSE, glm::value_ptr(projection));
    const CommandUniforms uniforms{.textured = m_uniforms.textured,
                                   .translation = m_uniforms.translation,
                                   .alphaReference = m_uniforms.alphaReference,
                                   .spriteSpace = m_uniforms.spriteSpace};
    for (const Range& range : ranges)
    {
        DrawRange(*m_gl, range, uniforms, screen);
    }

    m_gl->disable(GL_SCISSOR_TEST);
    RestoreState(*m_gl, previous);
}
} // namespace Client::Render::Gl
