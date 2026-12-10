#include "Render/Gl/GlConventions.h"

#include "Core/Expected.h"
#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/GlShader.h"
#include "Render/Gl/Shaders.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace Client::Render::Gl
{
namespace
{
void SetUpConventions(const Platform::Sdl::GlFunctions& gl)
{
    gl.provokingVertex(GL_FIRST_VERTEX_CONVENTION);
    if (UsesVulkanConventions(gl))
    {
        gl.clipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
        gl.frontFace(GL_CW);
    }
}
} // namespace

bool UsesVulkanConventions(const Platform::Sdl::GlFunctions& gl)
{
    return gl.clipControl != nullptr;
}

std::string ClipSpaceVertexShader(const Platform::Sdl::GlFunctions& gl, std::string_view vertexSource)
{
    std::string source(vertexSource);
    if (UsesVulkanConventions(gl))
    {
        // GLSL takes nothing before #version.
        const std::size_t afterVersion = source.find('\n') + 1;
        source.insert(afterVersion, "#define " + std::string(VulkanClipSpaceDefine) + "\n");
    }
    return source;
}

Core::Expected<GlShader, std::string> CreateDrawingProgram(const Platform::Sdl::GlFunctions& gl,
                                                           std::string_view vertexSource,
                                                           std::string_view fragmentSource)
{
    SetUpConventions(gl);
    return GlShader::Create(gl, ClipSpaceVertexShader(gl, vertexSource), fragmentSource);
}
} // namespace Client::Render::Gl
