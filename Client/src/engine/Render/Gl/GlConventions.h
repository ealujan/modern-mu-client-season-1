#pragma once

#include "Core/Expected.h"
#include "OpenGLApi.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlShader.h"

#include <string>
#include <string_view>

// OpenGL draws with Vulkan's conventions where the context can (ADR 0034), so that it covers the same pixels as SDL
// GPU. Mesa's llvmpipe (OpenGL) and lavapipe (Vulkan) differ in three of them, each measured on a minimal case (P4 Task
// 9):
// - A pixel whose center lies on a horizontal edge: GL's window gives it to the polygon below, Vulkan's top-left rule
//   to the one above. glClipControl(GL_UPPER_LEFT, ...) with y negated in the vertex shader draws the same picture
//   with Vulkan's rule; the flipped origin also flips the winding, so glFrontFace(GL_CW) keeps the same faces in front.
// - The clipper fans a clipped polygon from the provoking vertex, whose color it keeps: GL's is the last, Vulkan's the
//   first (glProvokingVertex(GL_FIRST_VERTEX_CONVENTION), core since GL 3.2).
// - Depth: GL's z/w * 0.5 + 0.5 and SDL GPU's (z + w) * 0.5 / w round differently in the depth buffer, so the depth
//   test flips where two surfaces nearly touch. glClipControl(..., GL_ZERO_TO_ONE), with the vertex shader moving the
//   depth as SDL GPU's shaders do, rounds it as they do.
// glClipControl needs GL 4.5 or GL_ARB_clip_control. Without it (macOS's 4.1) the first and the last stay GL's.
namespace Client::Render::Gl
{
// Whether the context draws with all three: whether the loader found glClipControl, which it requests only from a
// context that offers it.
[[nodiscard]] OPENGL_API bool UsesVulkanConventions(const Platform::Sdl::GlFunctions& gl);

// `vertexSource`, which starts with its #version line, with VulkanClipSpaceDefine (Shaders.h) defined right after that
// line where the context UsesVulkanConventions; as it is otherwise.
[[nodiscard]] OPENGL_API std::string ClipSpaceVertexShader(const Platform::Sdl::GlFunctions& gl,
                                                           std::string_view vertexSource);

// The program the renderers draw with: ClipSpaceVertexShader's vertex shader and `fragmentSource`, linked by
// GlShader::Create, which gives its errors. Before that, it sets the context's state for the conventions it uses:
// glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE) and glFrontFace(GL_CW) where it UsesVulkanConventions, and
// glProvokingVertex(GL_FIRST_VERTEX_CONVENTION) always. That state belongs to the context, nothing else in the client
// sets it, and setting it again changes nothing, so each renderer sets it once when it is created, never per frame.
[[nodiscard]] OPENGL_API Core::Expected<GlShader, std::string>
CreateDrawingProgram(const Platform::Sdl::GlFunctions& gl, std::string_view vertexSource,
                     std::string_view fragmentSource);
} // namespace Client::Render::Gl
