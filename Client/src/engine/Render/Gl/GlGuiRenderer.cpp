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

#include <bit>
#include <cstddef>
#include <vector>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <utility>

namespace Client::Render::Gl
{
namespace
{
// The VBO is a raw copy of the GuiVertex array: position, four color bytes (r first, as the little-endian uint32
// holds them) and uv.
static_assert(std::endian::native == std::endian::little);
static_assert(std::is_standard_layout_v<GuiVertex>);
static_assert(sizeof(GuiVertex) == 20);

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
    gl.vertexAttribPointer(GuiColorLocation, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride,
                           BufferOffset(offsetof(GuiVertex, premultipliedRgba)));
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
                            .textured = shader.Value().UniformLocation(GuiTexturedUniform)};
    for (const auto& [location, name] :
         {std::pair{uniforms.screen, GuiScreenUniform}, std::pair{uniforms.translation, GuiTranslationUniform},
          std::pair{uniforms.textured, GuiTexturedUniform}})
    {
        if (location < 0)
        {
            return Core::Unexpected(std::string("el shader del GUI no tiene el uniform ") + name);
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
    struct Range
    {
        std::size_t first = 0;
        std::size_t count = 0;
        const GuiDrawCommand* command = nullptr;
        const GlTexture* texture = nullptr;
    };
    std::vector<Range> ranges;
    m_triangles.clear();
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
        const std::size_t first = m_triangles.size();
        AppendTriangles(list, command.mesh, m_triangles);
        if (m_triangles.size() > first)
        {
            ranges.push_back({first, m_triangles.size() - first, &command, texture});
        }
    }
    if (ranges.empty())
    {
        return;
    }

    const GLuint previousProgram = static_cast<GLuint>(Query(*m_gl, GL_CURRENT_PROGRAM));
    const GLuint previousVertexArray = static_cast<GLuint>(Query(*m_gl, GL_VERTEX_ARRAY_BINDING));
    const GLuint previousBuffer = static_cast<GLuint>(Query(*m_gl, GL_ARRAY_BUFFER_BINDING));
    const GLuint previousTexture = static_cast<GLuint>(Query(*m_gl, GL_TEXTURE_BINDING_2D));

    m_gl->viewport(0, 0, screen.width, screen.height);
    m_gl->disable(GL_DEPTH_TEST);
    m_gl->disable(GL_CULL_FACE);
    m_gl->enable(GL_BLEND);
    m_gl->blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    m_gl->useProgram(m_shader.Program());
    m_gl->bindVertexArray(m_vertexArray.Get());
    m_gl->bindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer.Get());
    m_gl->bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_triangles.size() * sizeof(GuiVertex)),
                     m_triangles.data(), GL_STREAM_DRAW);
    m_gl->uniform2f(m_uniforms.screen, static_cast<float>(screen.width), static_cast<float>(screen.height));

    for (const Range& range : ranges)
    {
        const GuiDrawCommand& command = *range.command;
        if (command.scissor.has_value())
        {
            // GL counts rows from the bottom.
            const GuiScissor& box = *command.scissor;
            m_gl->enable(GL_SCISSOR_TEST);
            m_gl->scissor(box.x, screen.height - box.y - box.height, box.width, box.height);
        }
        else
        {
            m_gl->disable(GL_SCISSOR_TEST);
        }
        if (range.texture != nullptr)
        {
            m_gl->bindTexture(GL_TEXTURE_2D, range.texture->Name());
        }
        m_gl->uniform1i(m_uniforms.textured, range.texture != nullptr ? 1 : 0);
        m_gl->uniform2f(m_uniforms.translation, command.translation.x, command.translation.y);
        m_gl->drawArrays(GL_TRIANGLES, static_cast<GLint>(range.first), static_cast<GLsizei>(range.count));
    }

    m_gl->disable(GL_SCISSOR_TEST);
    m_gl->bindTexture(GL_TEXTURE_2D, previousTexture);
    m_gl->bindBuffer(GL_ARRAY_BUFFER, previousBuffer);
    m_gl->bindVertexArray(previousVertexArray);
    m_gl->useProgram(previousProgram);
}
} // namespace Client::Render::Gl
