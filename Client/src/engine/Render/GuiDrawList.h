#pragma once

#include "EngineApi.h"
#include "Render/AlphaTest.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>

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
// Position in the document's pixels; the color is RGBA bytes (r in the lowest byte), premultiplied as RmlUi gives it
// for GuiBlend::Premultiplied and straight for the other blends.
struct GuiVertex
{
    glm::vec2 position;
    std::uint32_t premultipliedRgba = 0;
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

    // Empty for an id that is not alive.
    [[nodiscard]] std::span<const GuiVertex> Vertices(GuiMeshId mesh) const;
    [[nodiscard]] std::span<const std::uint32_t> Indices(GuiMeshId mesh) const;
    [[nodiscard]] std::span<const GuiDrawCommand> Commands() const;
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
