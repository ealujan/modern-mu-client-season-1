#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlName.h"
#include "Render/Gl/GlShader.h"
#include "Render/Gl/TextureTable.h"
#include "Render/GuiDrawList.h"

#include <string>
#include <vector>

// Draws a GuiDrawList's commands in order into the bound framebuffer: pixel positions from the top left plus the
// command's translation (a ported 2D blend's with the SpriteBatch's own projection), vertex color times its texture (or
// times white), without depth, cut by the command's scissor (pixels from the top left, converted to GL's bottom left),
// with the command's blend: (GL_ONE, GL_ONE_MINUS_SRC_ALPHA) for Premultiplied, GlSpriteRenderer's glBlendFunc for the
// ported 2D's, and Alpha's test as a discard at its alpha reference. Leaves the program, VAO, array buffer and
// GL_TEXTURE_2D binding as it found them, blending on and the scissor test off. Needs a live context.
namespace Client::Render::Gl
{
class OPENGL_API GlGuiRenderer
{
public:
    // The error carries the GLSL compiler log or the missing uniform.
    [[nodiscard]] static Core::Expected<GlGuiRenderer, std::string> Create(const Platform::Sdl::GlFunctions& gl);

    // A command whose mesh is gone or whose slot `textures` lacks draws nothing.
    void Draw(const GuiDrawList& list, const TextureTable& textures, Core::PixelSize screen);

private:
    struct Uniforms
    {
        GLint screen = -1;
        GLint translation = -1;
        GLint textured = -1;
        GLint alphaReference = -1;
        GLint projection = -1;
        GLint spriteSpace = -1;
    };

    GlGuiRenderer(const Platform::Sdl::GlFunctions& gl, GlShader shader, GlName vertexArray, GlName vertexBuffer,
                  Uniforms uniforms);

    const Platform::Sdl::GlFunctions* m_gl;
    GlShader m_shader;
    GlName m_vertexArray;
    GlName m_vertexBuffer;
    Uniforms m_uniforms;
    // The commands' triangles, expanded from their indices and kept between frames.
    std::vector<GuiVertex> m_triangles;
};
} // namespace Client::Render::Gl
