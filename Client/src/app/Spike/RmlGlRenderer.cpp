#include "Spike/RmlGlRenderer.h"

#include "Render/Gl/GlTexture.h"
#include "Render/TextureSlot.h"

#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

#include <array>
#include <optional>
#include <string_view>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace Client::App::Spike
{
namespace
{
constexpr const char* VertexShader = R"(#version 330 core
layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec2 inUv;
uniform mat4 uTransform;
uniform vec2 uTranslation;
out vec4 vColor;
out vec2 vUv;
void main()
{
    vColor = inColor;
    vUv = inUv;
    gl_Position = uTransform * vec4(inPosition + uTranslation, 0.0, 1.0);
}
)";

// RmlUi's: the vertex color and the texel are both premultiplied, so their product is too. The game's textures: the
// ported 2D's shader (Render/Gl/Shaders.h), texel times color and, with the alpha blend, glAlphaFunc(GL_GREATER, 0.25);
// a slot's or a color's tint (its float glColor, which a vertex's bytes cannot hold) comes as uTint, with a white
// vertex. The alpha test is the original's alpha blend's (0x620a00), off where the original turned it off (0x620910).
constexpr const char* FragmentShader = R"(#version 330 core
in vec4 vColor;
in vec2 vUv;
uniform sampler2D uTexture;
uniform int uTextured;
uniform int uAlphaTest;
uniform vec4 uTint;
out vec4 outColor;
void main()
{
    vec4 color = uTextured != 0 ? vColor * texture(uTexture, vUv) * uTint : vColor * uTint;
    if (uAlphaTest != 0 && color.a <= 0.25)
        discard;
    outColor = color;
}
)";

// How a texture blends: RmlUi's premultiplied, or one of the original's three (Render::BlendMode).
enum class Blend : int
{
    Premultiplied,
    Alpha,
    Opaque,
    Additive,
};

constexpr std::string_view SlotPrefix = "slot:";
constexpr std::string_view ColorPrefix = "color:";

constexpr auto Stride = static_cast<GLsizei>(sizeof(Rml::Vertex));

const void* ByteOffset(std::size_t offset)
{
    return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(offset));
}

void WriteError(const char* what, const std::string& message)
{
    std::fprintf(stderr, "[rmlui-spike] %s: %s\n", what, message.c_str());
}
} // namespace

// What a TextureHandle points to: RmlUi's own texture (a GL name the renderer made) or a slot of the game's table.
struct RmlGlRenderer::Texture
{
    GLuint name = 0;
    std::optional<Render::TextureSlot> slot;
    Blend blend = Blend::Premultiplied;
    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
    bool alphaTest = false;
    // Geometry from <mu-img>, <mu-rect> or <mu-text>: the ported quads' vertices, y up (MuImage.h).
    bool yUp = false;
};

// Every piece of GL state the spike touches, as the client left it.
struct RmlGlRenderer::SavedState
{
    GLint program = 0;
    GLint vertexArray = 0;
    GLint arrayBuffer = 0;
    GLint elementBuffer = 0;
    GLint activeTexture = 0;
    GLint texture = 0;
    GLint blendSourceRgb = 0;
    GLint blendDestinationRgb = 0;
    GLint blendSourceAlpha = 0;
    GLint blendDestinationAlpha = 0;
    GLint depthMask = 0;
    GLboolean blend = GL_FALSE;
    GLboolean depthTest = GL_FALSE;
    GLboolean cullFace = GL_FALSE;
    GLboolean scissorTest = GL_FALSE;
    std::array<GLint, 4> scissorBox{};
    std::array<GLint, 4> viewport{};

    void Capture(const Platform::Sdl::GlFunctions& gl)
    {
        gl.getIntegerv(GL_CURRENT_PROGRAM, &program);
        gl.getIntegerv(GL_VERTEX_ARRAY_BINDING, &vertexArray);
        gl.getIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
        gl.getIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elementBuffer);
        gl.getIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        // The binding of unit 0, which is the only one the spike uses.
        gl.activeTexture(GL_TEXTURE0);
        gl.getIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        gl.activeTexture(static_cast<GLenum>(activeTexture));
        gl.getIntegerv(GL_BLEND_SRC_RGB, &blendSourceRgb);
        gl.getIntegerv(GL_BLEND_DST_RGB, &blendDestinationRgb);
        gl.getIntegerv(GL_BLEND_SRC_ALPHA, &blendSourceAlpha);
        gl.getIntegerv(GL_BLEND_DST_ALPHA, &blendDestinationAlpha);
        gl.getIntegerv(GL_DEPTH_WRITEMASK, &depthMask);
        blend = gl.isEnabled(GL_BLEND);
        depthTest = gl.isEnabled(GL_DEPTH_TEST);
        cullFace = gl.isEnabled(GL_CULL_FACE);
        scissorTest = gl.isEnabled(GL_SCISSOR_TEST);
        gl.getIntegerv(GL_SCISSOR_BOX, scissorBox.data());
        gl.getIntegerv(GL_VIEWPORT, viewport.data());
    }

    void Restore(const Platform::Sdl::GlFunctions& gl) const
    {
        const auto set = [&gl](GLenum capability, GLboolean on)
        {
            if (on != GL_FALSE)
                gl.enable(capability);
            else
                gl.disable(capability);
        };
        gl.viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        gl.scissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);
        set(GL_SCISSOR_TEST, scissorTest);
        set(GL_CULL_FACE, cullFace);
        set(GL_DEPTH_TEST, depthTest);
        set(GL_BLEND, blend);
        gl.depthMask(depthMask != 0 ? GL_TRUE : GL_FALSE);
        gl.blendFuncSeparate(static_cast<GLenum>(blendSourceRgb), static_cast<GLenum>(blendDestinationRgb),
                             static_cast<GLenum>(blendSourceAlpha), static_cast<GLenum>(blendDestinationAlpha));
        gl.activeTexture(GL_TEXTURE0);
        gl.bindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
        gl.activeTexture(static_cast<GLenum>(activeTexture));
        gl.bindVertexArray(static_cast<GLuint>(vertexArray));
        gl.bindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuffer));
        gl.bindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(elementBuffer));
        gl.useProgram(static_cast<GLuint>(program));
    }
};

struct RmlGlRenderer::Geometry
{
    GLuint vertexArray = 0;
    GLuint vertexBuffer = 0;
    GLuint indexBuffer = 0;
    GLsizei indexCount = 0;
    GLsizei vertexCount = 0;
};

RmlGlRenderer::RmlGlRenderer(const Platform::Sdl::GlFunctions& gl, const Render::Gl::TextureTable& textures)
    : m_gl(gl), m_textures(textures)
{
    m_ready = BuildProgram();
}

RmlGlRenderer::~RmlGlRenderer()
{
    if (m_program != 0)
        m_gl.deleteProgram(m_program);
}

bool RmlGlRenderer::Ready() const
{
    return m_ready;
}

const std::string& RmlGlRenderer::Error() const
{
    return m_error;
}

bool RmlGlRenderer::BuildProgram()
{
    const auto compile = [this](GLenum kind, const char* source) -> GLuint
    {
        const GLuint shader = m_gl.createShader(kind);
        m_gl.shaderSource(shader, 1, &source, nullptr);
        m_gl.compileShader(shader);
        GLint ok = 0;
        m_gl.getShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok == 0)
        {
            std::array<GLchar, 1024> log{};
            m_gl.getShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
            m_error = std::string("shader: ") + log.data();
            m_gl.deleteShader(shader);
            return 0;
        }
        return shader;
    };
    const GLuint vertex = compile(GL_VERTEX_SHADER, VertexShader);
    const GLuint fragment = vertex != 0 ? compile(GL_FRAGMENT_SHADER, FragmentShader) : 0;
    if (vertex == 0 || fragment == 0)
    {
        if (vertex != 0)
            m_gl.deleteShader(vertex);
        return false;
    }
    m_program = m_gl.createProgram();
    m_gl.attachShader(m_program, vertex);
    m_gl.attachShader(m_program, fragment);
    m_gl.linkProgram(m_program);
    m_gl.deleteShader(vertex);
    m_gl.deleteShader(fragment);
    GLint linked = 0;
    m_gl.getProgramiv(m_program, GL_LINK_STATUS, &linked);
    if (linked == 0)
    {
        std::array<GLchar, 1024> log{};
        m_gl.getProgramInfoLog(m_program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        m_error = std::string("program: ") + log.data();
        return false;
    }
    m_transformLocation = m_gl.getUniformLocation(m_program, "uTransform");
    m_translationLocation = m_gl.getUniformLocation(m_program, "uTranslation");
    m_samplerLocation = m_gl.getUniformLocation(m_program, "uTexture");
    m_texturedLocation = m_gl.getUniformLocation(m_program, "uTextured");
    m_alphaTestLocation = m_gl.getUniformLocation(m_program, "uAlphaTest");
    m_tintLocation = m_gl.getUniformLocation(m_program, "uTint");
    return true;
}

void RmlGlRenderer::BeginFrame(int width, int height)
{
    m_width = width;
    m_height = height;
    // One SavedState for the whole run: no allocation per frame.
    if (!m_saved)
        m_saved = std::make_unique<SavedState>();
    m_saved->Capture(m_gl);
    m_boundTexture = 0;
    m_texturedNow = -1;
    m_alphaTestNow = -1;
    m_blendNow = -1;
    m_translationKnown = false;
    m_gl.viewport(0, 0, width, height);
    m_gl.disable(GL_DEPTH_TEST);
    m_gl.disable(GL_CULL_FACE);
    m_gl.disable(GL_SCISSOR_TEST);
    m_gl.enable(GL_BLEND);
    m_gl.blendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    m_gl.useProgram(m_program);
    // Pixels with the origin at the top left: x to the right, y down.
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    m_yDown = {2.0f / w, 0.0f,      0.0f,  0.0f, //
               0.0f,     -2.0f / h, 0.0f,  0.0f, //
               0.0f,     0.0f,      -1.0f, 0.0f, //
               -1.0f,    1.0f,      0.0f,  1.0f};
    // glm::ortho(0, W, 0, H), as Render/Gl/GlRenderer.cpp sets it for the ported 2D: the same floats.
    m_yUp = {2.0f / w,
             0.0f,
             0.0f,
             0.0f, //
             0.0f,
             2.0f / h,
             0.0f,
             0.0f, //
             0.0f,
             0.0f,
             -1.0f,
             0.0f, //
             -(w + 0.0f) / (w - 0.0f),
             -(h + 0.0f) / (h - 0.0f),
             0.0f,
             1.0f};
    m_yUpNow = -1;
    m_tintNow = {-1.0f, -1.0f, -1.0f, -1.0f};
    m_gl.uniform1i(m_samplerLocation, 0);
    m_gl.activeTexture(GL_TEXTURE0);
}

void RmlGlRenderer::EndFrame()
{
    if (m_saved)
        m_saved->Restore(m_gl);
}

RmlGlRenderer::DrawCounts RmlGlRenderer::TakeDrawCounts()
{
    const DrawCounts counts = m_counts;
    m_counts = DrawCounts{};
    return counts;
}

RmlGlRenderer::Geometry* RmlGlRenderer::Compile(const Rml::Vertex* vertices, std::size_t vertexCount,
                                                const int* indices, std::size_t indexCount)
{
    auto* geometry = new Geometry;
    geometry->indexCount = static_cast<GLsizei>(indexCount);
    geometry->vertexCount = static_cast<GLsizei>(vertexCount);
    m_gl.genVertexArrays(1, &geometry->vertexArray);
    m_gl.genBuffers(1, &geometry->vertexBuffer);
    m_gl.genBuffers(1, &geometry->indexBuffer);
    m_gl.bindVertexArray(geometry->vertexArray);
    m_gl.bindBuffer(GL_ARRAY_BUFFER, geometry->vertexBuffer);
    m_gl.bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertexCount * sizeof(Rml::Vertex)), vertices,
                    GL_STATIC_DRAW);
    m_gl.enableVertexAttribArray(0);
    m_gl.vertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, Stride, ByteOffset(offsetof(Rml::Vertex, position)));
    m_gl.enableVertexAttribArray(1);
    m_gl.vertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, Stride, ByteOffset(offsetof(Rml::Vertex, colour)));
    m_gl.enableVertexAttribArray(2);
    m_gl.vertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, Stride, ByteOffset(offsetof(Rml::Vertex, tex_coord)));
    m_gl.bindBuffer(GL_ELEMENT_ARRAY_BUFFER, geometry->indexBuffer);
    m_gl.bufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indexCount * sizeof(int)), indices,
                    GL_STATIC_DRAW);
    return geometry;
}

Rml::CompiledGeometryHandle RmlGlRenderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                           Rml::Span<const int> indices)
{
    // Called while loading a document too, outside BeginFrame and EndFrame: it leaves the client's bindings as they
    // were.
    // Only the three bindings Compile changes (the element buffer binding belongs to the VAO, so it is restored after
    // the VAO): not the whole state, which cost 25 queries per compiled geometry.
    GLint vertexArray = 0;
    GLint arrayBuffer = 0;
    GLint elementBuffer = 0;
    m_gl.getIntegerv(GL_VERTEX_ARRAY_BINDING, &vertexArray);
    m_gl.getIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
    m_gl.getIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elementBuffer);
    Geometry* geometry = Compile(vertices.data(), vertices.size(), indices.data(), indices.size());
    m_gl.bindVertexArray(static_cast<GLuint>(vertexArray));
    m_gl.bindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayBuffer));
    m_gl.bindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(elementBuffer));
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry);
}

void RmlGlRenderer::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                                   Rml::TextureHandle texture)
{
    const auto* geometry = reinterpret_cast<const Geometry*>(handle);
    if (!m_translationKnown || translation.x != m_translationX || translation.y != m_translationY)
    {
        m_gl.uniform2f(m_translationLocation, translation.x, translation.y);
        m_translationX = translation.x;
        m_translationY = translation.y;
        m_translationKnown = true;
    }
    const auto* entry = reinterpret_cast<const Texture*>(texture);
    GLuint name = 0;
    Blend blend = Blend::Premultiplied;
    std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
    if (entry != nullptr)
    {
        blend = entry->blend;
        tint = entry->tint;
        name = entry->name;
        if (entry->slot)
        {
            // The game's table, looked up at each draw: a scene can upload the slot again under another name.
            const Render::Gl::GlTexture* game = m_textures.Find(*entry->slot);
            if (game == nullptr)
                return;
            name = game->Name();
        }
    }
    const int yUp = entry != nullptr && entry->yUp ? 1 : 0;
    if (yUp != m_yUpNow)
    {
        m_gl.uniformMatrix4fv(m_transformLocation, 1, GL_FALSE, yUp != 0 ? m_yUp.data() : m_yDown.data());
        m_yUpNow = yUp;
    }
    const int textured = name != 0 ? 1 : 0;
    if (textured != m_texturedNow)
    {
        m_gl.uniform1i(m_texturedLocation, textured);
        m_texturedNow = textured;
    }
    // A game slot binds every time: a text the spike's cache uploads in the middle of a layer (MuText::OnRender) leaves
    // its new texture bound (GlTexture's upload), behind this cache's back.
    if (textured != 0 && (name != m_boundTexture || (entry != nullptr && entry->slot)))
    {
        m_boundTexture = name;
        m_gl.bindTexture(GL_TEXTURE_2D, m_boundTexture);
    }
    if (tint != m_tintNow)
    {
        m_gl.uniform4f(m_tintLocation, tint[0], tint[1], tint[2], tint[3]);
        m_tintNow = tint;
    }
    const int alphaTest = entry != nullptr && entry->alphaTest ? 1 : 0;
    if (alphaTest != m_alphaTestNow)
    {
        m_gl.uniform1i(m_alphaTestLocation, alphaTest);
        m_alphaTestNow = alphaTest;
    }
    if (static_cast<int>(blend) != m_blendNow)
    {
        m_blendNow = static_cast<int>(blend);
        switch (blend)
        {
        case Blend::Premultiplied:
            m_gl.blendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case Blend::Alpha:
            m_gl.blendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            break;
        case Blend::Opaque:
            m_gl.blendFuncSeparate(GL_ONE, GL_ZERO, GL_ONE, GL_ZERO);
            break;
        case Blend::Additive:
            m_gl.blendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
            break;
        }
    }
    m_gl.bindVertexArray(geometry->vertexArray);
    m_gl.drawElements(GL_TRIANGLES, geometry->indexCount, GL_UNSIGNED_INT, nullptr);
    ++m_counts.calls;
    m_counts.vertices += static_cast<std::uint64_t>(geometry->vertexCount);
}

void RmlGlRenderer::ReleaseGeometry(Rml::CompiledGeometryHandle handle)
{
    auto* geometry = reinterpret_cast<Geometry*>(handle);
    m_gl.deleteVertexArrays(1, &geometry->vertexArray);
    m_gl.deleteBuffers(1, &geometry->vertexBuffer);
    m_gl.deleteBuffers(1, &geometry->indexBuffer);
    delete geometry;
}

std::uint32_t RmlGlRenderer::Upload(const Rml::byte* pixels, int width, int height, bool mipmaps)
{
    GLint previousActive = 0;
    GLint previousTexture = 0;
    m_gl.getIntegerv(GL_ACTIVE_TEXTURE, &previousActive);
    m_gl.activeTexture(GL_TEXTURE0);
    m_gl.getIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    GLuint name = 0;
    m_gl.genTextures(1, &name);
    m_gl.bindTexture(GL_TEXTURE_2D, name);
    m_gl.pixelStorei(GL_UNPACK_ALIGNMENT, 1);
    m_gl.texImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    m_gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    m_gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    m_gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (mipmaps)
    {
        m_gl.generateMipmap(GL_TEXTURE_2D);
        // MURET_SPIKE_MIP=nearest picks one level instead of blending two (half the texel reads per pixel, for a
        // software rasterizer); the default is trilinear.
        static const bool nearestLevel = []
        {
            const char* mode = std::getenv("MURET_SPIKE_MIP");
            return mode != nullptr && std::string(mode) == "nearest";
        }();
        m_gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                           nearestLevel ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
    }
    else
    {
        m_gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    m_gl.bindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    m_gl.activeTexture(static_cast<GLenum>(previousActive));
    return name;
}

Rml::TextureHandle RmlGlRenderer::LoadTexture(Rml::Vector2i& textureDimensions, const Rml::String& source)
{
    // RmlUi joins the source to the document's folder: the slot is what follows the last '/'.
    const std::string_view name = std::string_view(source).substr(source.find_last_of('/') + 1);
    // slot:<number>[:<mode>[:<r>,<g>,<b>[,<a>]]] and color:<mode>:<r>,<g>,<b>,<a>, with mode alpha (blend and alpha
    // test), alpha-notest, opaque or additive.
    const bool slotted = name.starts_with(SlotPrefix);
    if (slotted || name.starts_with(ColorPrefix))
    {
        std::string_view rest = name.substr(slotted ? SlotPrefix.size() : ColorPrefix.size());
        std::optional<Render::TextureSlot> slot;
        if (slotted)
        {
            const std::size_t colon = rest.find(':');
            const std::string number(rest.substr(0, colon));
            slot = Render::TextureSlot{static_cast<std::uint16_t>(std::strtoul(number.c_str(), nullptr, 0))};
            rest = colon == std::string_view::npos ? std::string_view("alpha") : rest.substr(colon + 1);
        }
        std::string_view mode = rest;
        std::array<float, 4> tint{1.0f, 1.0f, 1.0f, 1.0f};
        if (const std::size_t colon = rest.find(':'); colon != std::string_view::npos)
        {
            const std::string channels(rest.substr(colon + 1));
            mode = rest.substr(0, colon);
            std::sscanf(channels.c_str(), "%f,%f,%f,%f", &tint[0], &tint[1], &tint[2], &tint[3]);
        }
        textureDimensions = Rml::Vector2i(1, 1);
        if (slot)
        {
            const Render::Gl::GlTexture* game = m_textures.Find(*slot);
            if (game == nullptr)
            {
                WriteError("no game texture in", source);
                return 0;
            }
            textureDimensions = Rml::Vector2i(game->Width(), game->Height());
        }
        const Blend blend = mode == "opaque" ? Blend::Opaque : (mode == "additive" ? Blend::Additive : Blend::Alpha);
        return reinterpret_cast<Rml::TextureHandle>(new Texture{
            .name = 0, .slot = slot, .blend = blend, .tint = tint, .alphaTest = mode == "alpha", .yUp = true});
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* decoded = stbi_load(source.c_str(), &width, &height, &channels, 4);
    if (decoded == nullptr)
    {
        WriteError("cannot load", source + " (" + stbi_failure_reason() + ")");
        return 0;
    }
    // RmlUi 6 wants premultiplied alpha.
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (std::size_t i = 0; i < pixels; ++i)
    {
        stbi_uc* pixel = decoded + i * 4;
        const unsigned alpha = pixel[3];
        pixel[0] = static_cast<stbi_uc>((pixel[0] * alpha + 127U) / 255U);
        pixel[1] = static_cast<stbi_uc>((pixel[1] * alpha + 127U) / 255U);
        pixel[2] = static_cast<stbi_uc>((pixel[2] * alpha + 127U) / 255U);
    }
    const std::uint32_t uploaded = Upload(decoded, width, height, true);
    stbi_image_free(decoded);
    textureDimensions = Rml::Vector2i(width, height);
    return reinterpret_cast<Rml::TextureHandle>(new Texture{.name = uploaded, .slot = std::nullopt});
}

Rml::TextureHandle RmlGlRenderer::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i sourceDimensions)
{
    const std::uint32_t uploaded = Upload(source.data(), sourceDimensions.x, sourceDimensions.y, false);
    return reinterpret_cast<Rml::TextureHandle>(new Texture{.name = uploaded, .slot = std::nullopt});
}

void RmlGlRenderer::ReleaseTexture(Rml::TextureHandle texture)
{
    auto* entry = reinterpret_cast<Texture*>(texture);
    if (entry == nullptr)
        return;
    if (!entry->slot && entry->name != 0)
        m_gl.deleteTextures(1, &entry->name);
    delete entry;
    // GL may hand the name out again: the draw cache must not believe it is still bound.
    m_boundTexture = 0;
}

void RmlGlRenderer::EnableScissorRegion(bool enable)
{
    if (enable)
        m_gl.enable(GL_SCISSOR_TEST);
    else
        m_gl.disable(GL_SCISSOR_TEST);
}

void RmlGlRenderer::SetScissorRegion(Rml::Rectanglei region)
{
    // RmlUi's window coordinates start at the top; GL's at the bottom.
    m_gl.scissor(region.Left(), m_height - region.Bottom(), region.Width(), region.Height());
}
} // namespace Client::App::Spike
