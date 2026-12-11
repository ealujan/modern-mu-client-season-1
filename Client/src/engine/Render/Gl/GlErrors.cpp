#include "Render/Gl/GlErrors.h"

#include "Platform/Sdl/GlLoader.h"

#include <format>
#include <string>

namespace Client::Render::Gl
{
namespace
{
// The cap avoids an endless loop if a driver never stops returning errors.
constexpr int MaxPendingErrors = 16;
} // namespace

GLenum TakeGlErrors(const Platform::Sdl::GlFunctions& gl)
{
    GLenum first = GL_NO_ERROR;
    for (int taken = 0; taken < MaxPendingErrors; ++taken)
    {
        const GLenum error = gl.getError();
        if (error == GL_NO_ERROR)
        {
            break;
        }
        if (first == GL_NO_ERROR)
        {
            first = error;
        }
    }
    return first;
}

std::string GlErrorText(GLenum error)
{
    const char* name = nullptr;
    switch (error)
    {
    case GL_INVALID_ENUM:
        name = "GL_INVALID_ENUM";
        break;
    case GL_INVALID_VALUE:
        name = "GL_INVALID_VALUE";
        break;
    case GL_INVALID_OPERATION:
        name = "GL_INVALID_OPERATION";
        break;
    case GL_OUT_OF_MEMORY:
        name = "GL_OUT_OF_MEMORY";
        break;
    case GL_INVALID_FRAMEBUFFER_OPERATION:
        name = "GL_INVALID_FRAMEBUFFER_OPERATION";
        break;
    default:
        return std::format("el error {:#x} de GL", error);
    }
    return std::format("{} ({:#x})", name, error);
}
} // namespace Client::Render::Gl
