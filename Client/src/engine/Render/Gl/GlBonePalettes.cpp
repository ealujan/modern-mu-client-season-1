#include "Render/Gl/GlBonePalettes.h"

#include "Core/Expected.h"
#include "Math/HalfLifeMath.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlErrors.h"
#include "Render/Gl/GlName.h"
#include "Render/Skin/PaletteRows.h"

#include <glm/ext/vector_float4.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <string>

namespace Client::Render::Gl
{
namespace
{
// GL_MAX_TEXTURE_BUFFER_SIZE counts texels, one row each.
std::size_t ContextLargestBytes(const Platform::Sdl::GlFunctions& gl)
{
    GLint texels = 0;
    gl.getIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &texels);
    return static_cast<std::size_t>(std::max(texels, 0)) * sizeof(glm::vec4);
}
} // namespace

GlBonePalettes::GlBonePalettes(const Platform::Sdl::GlFunctions& gl, std::size_t largestBytes)
    : m_gl(&gl), m_texture(GenTexture(gl)), m_buffer(GenBuffer(gl)),
      m_largestBytes(std::min(largestBytes, ContextLargestBytes(gl)))
{
    // The texture keeps the buffer object, whose store each Upload replaces.
    gl.bindBuffer(GL_TEXTURE_BUFFER, m_buffer.Get());
    gl.bindTexture(GL_TEXTURE_BUFFER, m_texture.Get());
    gl.texBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, m_buffer.Get());
    gl.bindTexture(GL_TEXTURE_BUFFER, 0);
}

GlBonePalettes::~GlBonePalettes() = default;

Core::Expected<void, std::string> GlBonePalettes::Upload(std::span<const Math::BoneTransform> bones)
{
    m_rows.clear();
    AppendPaletteRows(m_rows, bones);
    const std::size_t bytes = m_rows.size() * sizeof(glm::vec4);
    if (bytes > m_largestBytes)
        return Core::Unexpected(
            std::format("las paletas de huesos de la tanda ocupan {} bytes y OpenGL admite {}", bytes, m_largestBytes));
    const bool grows = bytes > m_grownBytes;
    if (const GLenum previous = grows ? TakeGlErrors(*m_gl) : GL_NO_ERROR; previous != GL_NO_ERROR)
        return Core::Unexpected(std::format("antes de agrandar el buffer de las paletas de huesos a {} bytes, GL ya "
                                            "tenía un error pendiente de otra llamada: {}",
                                            bytes, GlErrorText(previous)));
    m_gl->bindBuffer(GL_TEXTURE_BUFFER, m_buffer.Get());
    m_gl->bufferData(GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(bytes), m_rows.data(), GL_STREAM_DRAW);
    if (!grows)
        return {};
    if (const GLenum error = TakeGlErrors(*m_gl); error != GL_NO_ERROR)
        return Core::Unexpected(
            std::format("GL no agrandó el buffer de las paletas de huesos a {} bytes: {}", bytes, GlErrorText(error)));
    m_grownBytes = bytes;
    return {};
}

void GlBonePalettes::Bind(unsigned unit) const
{
    m_gl->activeTexture(GL_TEXTURE0 + unit);
    m_gl->bindTexture(GL_TEXTURE_BUFFER, m_texture.Get());
    m_gl->activeTexture(GL_TEXTURE0);
}
} // namespace Client::Render::Gl
