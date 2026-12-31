#pragma once

#include "EngineApi.h"
#include "Render/AlphaTest.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

// The GUI's drawing as data, without RmlUi or a backend: the host writes it, Gl and Gpu draw it. Meshes live until
// released (RmlUi's compiled geometry); commands live until the next flush.
namespace Client::Render
{
// The position is in the document's pixels, y from the top, for GuiBlend::Premultiplied. For the other blends, the
// ported 2D's (UsesSpriteSpace), it is the SpriteBatch's own vertex with y negated, so that its y up survives the
// translation exactly. The color is RGBA floats, premultiplied as RmlUi gives it for Premultiplied (its bytes over 255)
// and straight, the batch's own floats, for the other blends.
struct GuiVertex
{
    glm::vec2 position;
    glm::vec4 color{0.0f};
    glm::vec2 uv;
};

// In window pixels, y from the top.
struct GuiScissor
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;

    friend bool operator==(const GuiScissor&, const GuiScissor&) = default;
};

enum class GuiMeshId : std::uint32_t
{
};

// How a command's pixels go over what is below. Premultiplied is RmlUi's; the others are the ported 2D's
// (Render::SpriteBatch), and take straight vertex colors and textures.
enum class GuiBlend : std::uint8_t
{
    // (ONE, ONE_MINUS_SRC_ALPHA), with no alpha test.
    Premultiplied,
    // BlendMode::Alpha with its alpha test: (SRC_ALPHA, ONE_MINUS_SRC_ALPHA), drawing only alpha above 0.25.
    Alpha,
    // The same blend without the test (SpriteBatch::SetBlendWithoutAlphaTest).
    AlphaNoTest,
    // BlendMode::Opaque: no blend.
    Opaque,
    // BlendMode::Additive: (ONE, ONE).
    Additive,
};

inline constexpr std::size_t GuiBlendCount = 5;
static_assert(static_cast<std::size_t>(GuiBlend::Additive) + 1 == GuiBlendCount, "one count per blend");

// Whether a command's vertices are the ported 2D's (SpriteBatch's, as its y up negated) and are projected as its are:
// with the same orthographic matrix, so that nearest sampling resolves a texel's edge the same way. Premultiplied's are
// RmlUi's, in the document's pixels.
[[nodiscard]] constexpr bool UsesSpriteSpace(GuiBlend blend)
{
    return blend != GuiBlend::Premultiplied;
}

// The alpha a command's pixels must be above to be drawn: glAlphaFunc(GL_GREATER, AlphaTestReference) for Alpha, below
// any alpha for the rest, which draw them all.
[[nodiscard]] constexpr float AlphaReferenceOf(GuiBlend blend)
{
    constexpr float NoAlphaTest = -1.0f;
    return blend == GuiBlend::Alpha ? AlphaTestReference : NoAlphaTest;
}

struct GuiDrawCommand
{
    GuiMeshId mesh{};
    glm::vec2 translation{};
    // None draws the vertex colors alone.
    std::optional<TextureSlot> texture;
    std::optional<GuiScissor> scissor;
    GuiBlend blend = GuiBlend::Premultiplied;
};

class ENGINE_API GuiDrawList
{
public:
    // Ids count up and are never reused, so a stale id finds nothing.
    [[nodiscard]] GuiMeshId AddMesh(std::vector<GuiVertex> vertices, std::vector<std::uint32_t> indices);
    void ReleaseMesh(GuiMeshId mesh);
    void Draw(const GuiDrawCommand& command);
    // Cuts the commands added since there were `first` of them to `box`, inside their own scissor: what a window drew,
    // to the part of the screen it may show in.
    void ClipFrom(std::size_t first, const GuiScissor& box);

    // Empty for an id that is not alive.
    [[nodiscard]] std::span<const GuiVertex> Vertices(GuiMeshId mesh) const;
    [[nodiscard]] std::span<const std::uint32_t> Indices(GuiMeshId mesh) const;
    // The mesh's triangles onto `out`, in index order; an index past the mesh drops its triangle.
    void AppendTriangles(GuiMeshId mesh, std::vector<GuiVertex>& out) const;
    [[nodiscard]] std::span<const GuiDrawCommand> Commands() const;
    // Whether a command since the last ClearCommands draws with `slot`: one whose mesh was released draws nothing.
    [[nodiscard]] bool Uses(TextureSlot slot) const;
    void ClearCommands();

private:
    struct Mesh
    {
        std::vector<GuiVertex> vertices;
        std::vector<std::uint32_t> indices;
    };

    std::map<GuiMeshId, Mesh> m_meshes;
    std::vector<GuiDrawCommand> m_commands;
    std::uint32_t m_next = 0;
};
} // namespace Client::Render
