#pragma once

#include "Core/Expected.h"
#include "Math/HalfLifeMath.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlName.h"

#include <glm/ext/vector_float4.hpp>

#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace Client::Render::Gl
{
// No limit on a flush's palettes but the context's.
inline constexpr std::size_t AnyPaletteBytes = std::numeric_limits<std::size_t>::max();

// A flush's bone palettes where SkinnedModelVertexShader (Shaders.h) reads them: their rows (Render/Skin/PaletteRows.h)
// in a buffer texture, one GL_RGBA32F texel a row, from row 0. A flush with skinned draws sends its own once, and the
// next one replaces them. Needs a live context.
class OPENGL_API GlBonePalettes
{
public:
    // The texture with its buffer, empty. A flush sends at most `largestBytes` bytes of rows, and no more rows than the
    // context's GL_MAX_TEXTURE_BUFFER_SIZE texels. The GL table outlives it.
    GlBonePalettes(const Platform::Sdl::GlFunctions& gl, std::size_t largestBytes);
    GlBonePalettes(const GlBonePalettes&) = delete;
    GlBonePalettes& operator=(const GlBonePalettes&) = delete;
    GlBonePalettes(GlBonePalettes&&) = delete;
    GlBonePalettes& operator=(GlBonePalettes&&) = delete;
    ~GlBonePalettes();

    // The rows of `bones` in the buffer, from row 0. The error says why they do not fit: more bytes than the largest,
    // or GL refused to grow the buffer (an error already pending is another call's, and fails it too).
    Core::Expected<void, std::string> Upload(std::span<const Math::BoneTransform> bones);
    // Binds the texture to texture unit `unit` and leaves unit 0 active.
    void Bind(unsigned unit) const;

private:
    const Platform::Sdl::GlFunctions* m_gl;
    GlName m_texture;
    GlName m_buffer;
    std::size_t m_largestBytes;
    // The most bytes GL took so far: past them the buffer grows, which GL can refuse.
    std::size_t m_grownBytes = 0;
    // Upload's rows, reused from flush to flush.
    std::vector<glm::vec4> m_rows;
};
} // namespace Client::Render::Gl
