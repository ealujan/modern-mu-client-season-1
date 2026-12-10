#pragma once

#include "Platform/Sdl/GlLoader.h"
#include "Render/Gl/TextureTable.h"

#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <cstddef>
#include <cstdint>
#include <array>
#include <memory>
#include <string>

// Spike (never merged): RmlUi's RenderInterface on OpenGL 3.3 through the client's own function table. RmlUi's own
// colors and textures are premultiplied (RmlUi 6), so their blend is GL_ONE, GL_ONE_MINUS_SRC_ALPHA. A source
// "slot:<n>:<blend>" is the game's own texture of that slot (the same GL texture the ported 2D samples, its buffer size
// reported to RmlUi so the documents' rects are texels of it), drawn with the original's blend: alpha (GL_SRC_ALPHA,
// GL_ONE_MINUS_SRC_ALPHA and glAlphaFunc(GL_GREATER, 0.25)), opaque (no blend) or additive (GL_ONE, GL_ONE). Only the
// eight required functions: no layers, filters, clip masks or transforms.
namespace Client::App::Spike
{
class RmlGlRenderer final : public Rml::RenderInterface
{
public:
    RmlGlRenderer(const Platform::Sdl::GlFunctions& gl, const Render::Gl::TextureTable& textures);
    ~RmlGlRenderer() override;
    RmlGlRenderer(const RmlGlRenderer&) = delete;
    RmlGlRenderer& operator=(const RmlGlRenderer&) = delete;

    // False if the shader did not build (the reason is in Error()).
    [[nodiscard]] bool Ready() const;
    [[nodiscard]] const std::string& Error() const;

    // Around one frame of Context::Render: the GL state saved, set for RmlUi, and put back by EndFrame.
    void BeginFrame(int width, int height);
    void EndFrame();

    // What RenderGeometry drew since the last call: calls and vertices, for the stats line.
    struct DrawCounts
    {
        std::uint64_t calls = 0;
        std::uint64_t vertices = 0;
    };
    [[nodiscard]] DrawCounts TakeDrawCounts();

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;
    Rml::TextureHandle LoadTexture(Rml::Vector2i& textureDimensions, const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i sourceDimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;
    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;

private:
    struct SavedState;
    struct Geometry;
    struct Texture;

    bool BuildProgram();
    [[nodiscard]] Geometry* Compile(const Rml::Vertex* vertices, std::size_t vertexCount, const int* indices,
                                    std::size_t indexCount);
    [[nodiscard]] std::uint32_t Upload(const Rml::byte* pixels, int width, int height, bool mipmaps);

    const Platform::Sdl::GlFunctions& m_gl;
    const Render::Gl::TextureTable& m_textures;
    std::uint32_t m_program = 0;
    int m_transformLocation = -1;
    int m_translationLocation = -1;
    int m_samplerLocation = -1;
    int m_texturedLocation = -1;
    int m_width = 0;
    int m_height = 0;
    std::string m_error;
    std::unique_ptr<SavedState> m_saved;
    // What the program and unit 0 hold inside a frame, so a draw sets only what changed (reset by BeginFrame).
    std::uint32_t m_boundTexture = 0;
    int m_texturedNow = -1;
    int m_alphaTestNow = -1;
    int m_blendNow = -1;
    int m_yUpNow = -1;
    int m_tintLocation = -1;
    std::array<float, 4> m_tintNow{};
    int m_alphaTestLocation = -1;
    // RmlUi's projection (y down) and the ported 2D's (glm::ortho(0, W, 0, H), y up) for the game slots' geometry.
    std::array<float, 16> m_yDown{};
    std::array<float, 16> m_yUp{};
    float m_translationX = 0.0f;
    float m_translationY = 0.0f;
    bool m_translationKnown = false;
    DrawCounts m_counts;
    bool m_ready = false;
};
} // namespace Client::App::Spike
