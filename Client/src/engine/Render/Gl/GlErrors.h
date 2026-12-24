#pragma once

#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"

#include <string>

// GL's error flags, read where a call can fail without saying so (an upload that runs out of memory). glGetError does
// not say which call left an error, so a reader drains them before its calls and blames itself only for what comes
// after (AUD-C03).
namespace Client::Render::Gl
{
// Drains GL's errors and returns the first, or GL_NO_ERROR if there were none. GL can hold several (one per flag, and
// glGetError returns one per call).
[[nodiscard]] OPENGL_API GLenum TakeGlErrors(const Platform::Sdl::GlFunctions& gl);

// For a message: "GL_INVALID_VALUE (0x501)".
[[nodiscard]] OPENGL_API std::string GlErrorText(GLenum error);
} // namespace Client::Render::Gl
