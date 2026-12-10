#include "Platform/Sdl/GlLoader.h"

#include "Core/Expected.h"
#include "Platform/Sdl/GlFunctionList.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#ifdef _WIN32
#include <SDL3/SDL_loadso.h>
#endif

namespace Client::Platform::Sdl
{
namespace
{
#ifdef _WIN32
// SDL looks in opengl32.dll only when wglGetProcAddress gives null (WIN_GL_GetProcAddress, in SDL_windowsopengl.c).
// With drivers that give 1, 2, 3 or -1, the 1.1 functions (glGetString, glClear) would be left out although
// opengl32.dll exports them, so they are requested there.
SDL_FunctionPointer LoadFromOpenGl32(const char* name)
{
    SDL_SharedObject* opengl32 = SDL_LoadObject("opengl32.dll");
    if (opengl32 == nullptr)
    {
        return nullptr;
    }
    const SDL_FunctionPointer address = SDL_LoadFunction(opengl32, name);
    // The DLL stays loaded: SDL holds its own reference while the GL window lives.
    SDL_UnloadObject(opengl32);
    return address;
}
#endif

// Empty if usable. GL_VERSION also goes in the message: before 3.0, GL_MAJOR_VERSION does not exist and gives 0.0.
std::string CheckContext(const GlFunctions& gl)
{
    GLint major = 0;
    GLint minor = 0;
    gl.getIntegerv(GL_MAJOR_VERSION, &major);
    gl.getIntegerv(GL_MINOR_VERSION, &minor);
    const std::string driverVersion = GlString(gl, GL_VERSION);
    if (!HasRequiredGlVersion(major, minor))
    {
        return "se pidió OpenGL " + GlVersionText() + " y el driver dio " + std::to_string(major) + "." +
               std::to_string(minor) + " (" + driverVersion + ")";
    }
    GLint profileMask = 0;
    gl.getIntegerv(GL_CONTEXT_PROFILE_MASK, &profileMask);
    if (!IsCoreProfile(profileMask))
    {
        return "se pidió OpenGL " + GlVersionText() + " core y el driver dio un contexto sin el perfil core (" +
               driverVersion + ")";
    }
    return {};
}

// GL_EXTENSIONS one by one, as a core profile lists them (glGetString(GL_EXTENSIONS) is not core).
bool HasExtension(const GlFunctions& gl, std::string_view extension)
{
    GLint count = 0;
    gl.getIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint index = 0; index < count; ++index)
    {
        const GLubyte* name = gl.getStringi(GL_EXTENSIONS, static_cast<GLuint>(index));
        if (name != nullptr && reinterpret_cast<const char*>(name) == extension)
        {
            return true;
        }
    }
    return false;
}

// Each one the context offers, by its version or its extension; null if not, or if the driver gives no address.
void LoadOptionalFunctions(GlFunctions& gl, GlProcLookup lookup)
{
    GLint major = 0;
    GLint minor = 0;
    gl.getIntegerv(GL_MAJOR_VERSION, &major);
    gl.getIntegerv(GL_MINOR_VERSION, &minor);
#define MU_GL_LOAD_OPTIONAL(type, member, name, coreMajor, coreMinor, extension)                                       \
    if (IsGlVersionAtLeast(major, minor, coreMajor, coreMinor) || HasExtension(gl, extension))                         \
    {                                                                                                                  \
        gl.member = reinterpret_cast<type>(lookup(name));                                                              \
    }
    MU_GL_OPTIONAL_FUNCTIONS(MU_GL_LOAD_OPTIONAL)
#undef MU_GL_LOAD_OPTIONAL
}
} // namespace

const std::string& GlVersionText()
{
    static const std::string text = std::to_string(GlMajorVersion) + "." + std::to_string(GlMinorVersion);
    return text;
}

bool IsValidProcAddress(std::uintptr_t address)
{
    // The last small address those Windows drivers give for a function they lack.
    constexpr std::uintptr_t LastInvalidAddress = 3;
    return address > LastInvalidAddress && address != UINTPTR_MAX;
}

bool HasRequiredGlVersion(int major, int minor)
{
    return IsGlVersionAtLeast(major, minor, GlMajorVersion, GlMinorVersion);
}

bool IsGlVersionAtLeast(int major, int minor, int wantedMajor, int wantedMinor)
{
    return major > wantedMajor || (major == wantedMajor && minor >= wantedMinor);
}

bool IsCoreProfile(int profileMask)
{
    return (profileMask & GL_CONTEXT_CORE_PROFILE_BIT) != 0;
}

SDL_FunctionPointer GlProcAddress(const char* name)
{
    SDL_FunctionPointer address = SDL_GL_GetProcAddress(name);
#ifdef _WIN32
    if (!IsValidProcAddress(reinterpret_cast<std::uintptr_t>(address)))
    {
        address = LoadFromOpenGl32(name);
    }
#endif
    if (!IsValidProcAddress(reinterpret_cast<std::uintptr_t>(address)))
    {
        return nullptr;
    }
    return address;
}

Core::Expected<GlFunctions, std::string> LoadGlFunctions(GlProcLookup lookup)
{
    GlFunctions gl;
    std::string error;
    // One line per listed function: the first missing one stops.
#define MU_GL_LOAD(type, member, name)                                                                                 \
    if (!LoadGlFunction(gl.member, name, error, lookup))                                                               \
    {                                                                                                                  \
        return Core::Unexpected(std::move(error));                                                                     \
    }
    MU_GL_QUERY_FUNCTIONS(MU_GL_LOAD)
    std::string contextError = CheckContext(gl);
    if (!contextError.empty())
    {
        return Core::Unexpected(std::move(contextError));
    }
    MU_GL_RENDER_FUNCTIONS(MU_GL_LOAD)
#undef MU_GL_LOAD
    LoadOptionalFunctions(gl, lookup);
    return gl;
}

const char* GlString(const GlFunctions& gl, GLenum name)
{
    const GLubyte* value = gl.getString(name);
    return value != nullptr ? reinterpret_cast<const char*>(value) : "(sin dato)";
}
} // namespace Client::Platform::Sdl
