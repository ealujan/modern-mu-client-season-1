#pragma once

#include "Core/Log.h"
#include "Data/Textures/Sampling.h"
#include "Gui/ExactColors.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiMerge.h"
#include "Gui/GuiTextures.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Span.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <glm/ext/matrix_float2x2.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

// RmlUi's drawing as a Render::GuiDrawList (RmlUi 6: premultiplied vertex colors and textures, indexed triangles).
// Geometry becomes a mesh of the list it is first drawn into, kept until RmlUi releases it; each draw is a command in
// screen pixels: the window's canvas offset is added to its translation and its scissor, and the blend set last is its
// blend. RCSS's transform is taken in the plane: a move goes in the translation, and a turn or a scale in a mesh of its
// own, made again when it changes. Textures are GuiTextures' slots, the slot number being the handle. A list is drawn
// after the windows have written into it, and RmlUi releases a font's page as soon as it has made it again: a released
// slot is given back once no command still in a list draws with it.
namespace Client::Gui
{
class GuiRenderInterface final : public Rml::RenderInterface
{
public:
    GuiRenderInterface(GuiTextures& textures, Core::Log& log);

    // The window the next calls into RmlUi are for: the textures it loads are its own (TakeSources). With a list, its
    // geometry is drawn there, `offset` pixels from the screen's top left.
    void Enter(WindowId window, Render::GuiDrawList* list = nullptr, glm::ivec2 offset = {});
    // Until Leave, what is drawn into the list is joined in as few commands as its order allows (GuiMerge), for a
    // window whose document asks for it.
    void MergeTheDraws();
    void Leave();
    // `window` is closed or does not join its draws: what was kept of them is released.
    void ForgetTheMerge(WindowId window);
    // The list the geometry is being drawn into, between Enter and Leave: none outside, or for an Enter without one.
    [[nodiscard]] const Render::GuiDrawList* Filling() const;
    // How the textures RmlUi generates from now on are sampled: Linear unless a caller asks for Nearest around its own
    // generating (mu-text's letters, which sit on whole pixels as the game's text does).
    void SetGeneratedFilter(Data::Textures::Filter filter);
    // The blend of the geometry rendered until the next call: Premultiplied, RmlUi's, unless a season1 element sets the
    // ported 2D's around its own geometry (RmlUi renders an element's geometry as it renders the element) and sets
    // Premultiplied back.
    void SetBlend(Render::GuiBlend blend);
    // The colors, in floats, of the vertices of the geometry that RmlUi compiles from now until ColorsDone: its
    // vertex type holds bytes, which cannot hold the ported 2D's colors (0.95 is 242.25 of 255), so a geometry made of
    // a batch's quads keeps its own. A geometry whose vertex count is not `colors`' compiles with its bytes, and the
    // mismatch is logged as a warning, once. The span must outlive the geometry's compile.
    void ColorsOfNextGeometry(std::span<const Render::Color> colors);
    void ColorsDone();
    // The sources of the textures `window` loaded, forgotten here: the host gives them back to RmlUi on Close.
    [[nodiscard]] std::vector<std::string> TakeSources(WindowId window);
    // The sources of the textures `window` loaded, still its own.
    [[nodiscard]] std::vector<std::string> SourcesOf(WindowId window) const;
    // The skin's art whose last load failed. Each holds an empty texel in its place, so RmlUi gives it up when its
    // source is released (RmlUi never asks again for one it got no texture for), and is read again.
    [[nodiscard]] const std::set<std::string>& Failed() const;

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
    // Of what is rendered until the next call. What is not in the plane (perspective, a turn about x or y) is dropped,
    // and the ported 2D's blends, which count y from the screen's bottom, take a move alone.
    void SetTransform(const Rml::Matrix4f* transform) override;

private:
    // A geometry's mesh as `turn` leaves it.
    struct TurnedMesh
    {
        Render::GuiMeshId mesh{};
        glm::mat2 turn{1.0f};
    };

    // RmlUi keeps the vertices and indices alive until it releases the geometry.
    struct Geometry
    {
        Rml::Span<const Rml::Vertex> vertices;
        Rml::Span<const int> indices;
        // The vertices' own colors if ColorsOfNextGeometry gave them, else empty (the bytes are used).
        std::vector<Render::Color> colors;
        Render::GuiDrawList* list = nullptr;
        Render::GuiMeshId mesh{};
        // In `list` too: the one of the last turn it was drawn with.
        std::optional<TurnedMesh> turned{};
        // For a window that joins its draws: the vertices and indices as a list's, and their box.
        std::vector<Render::GuiVertex> joinedVertices{};
        std::vector<std::uint32_t> joinedIndices{};
        glm::vec2 least{};
        glm::vec2 most{};
    };

    // The texel that stands for `source`, which did not load, after telling RmlUi's log what RmlUi would have.
    [[nodiscard]] std::optional<GuiTexture> EmptyTexel(const Rml::String& source);
    // Gives back the released slots that no list has still to draw.
    void ReleaseDrawn();
    // Whether a list of the live geometry uses `slot` (GuiDrawList::Uses).
    [[nodiscard]] bool StillToDraw(Render::TextureSlot slot) const;
    void MoveTo(Render::GuiDrawList& list, Geometry& geometry);
    static void ReleaseMeshes(Geometry& geometry);
    // The mesh of `geometry`, which is in a list, as m_turn leaves it.
    [[nodiscard]] Render::GuiMeshId Turned(Geometry& geometry) const;
    // `geometry` at `at`, to be joined with the others of its window.
    void AddToTheMerge(std::uint64_t handle, Geometry& geometry, glm::vec2 at,
                       std::optional<Render::TextureSlot> texture);
    [[nodiscard]] std::optional<Render::GuiScissor> Scissor() const;

    GuiTextures& m_textures;
    ExactColors m_exact;
    Data::Textures::Filter m_generatedFilter = Data::Textures::Filter::Linear;
    Render::GuiBlend m_blend = Render::GuiBlend::Premultiplied;
    std::span<const Render::Color> m_colors;
    // Handles count up from 1 (0 is RmlUi's failure) and are never reused.
    std::map<Rml::CompiledGeometryHandle, Geometry> m_geometry;
    Rml::CompiledGeometryHandle m_nextGeometry = 1;
    std::optional<WindowId> m_window;
    Render::GuiDrawList* m_list = nullptr;
    glm::ivec2 m_offset{};
    // The joined draws of each window that asks for them, and the one being drawn.
    std::map<WindowId, GuiMerge> m_merges;
    GuiMerge* m_merge = nullptr;
    // RCSS's transform in the plane: a point p goes to m_turn * p + m_shift.
    glm::mat2 m_turn{1.0f};
    glm::vec2 m_shift{};
    bool m_scissorEnabled = false;
    Rml::Rectanglei m_scissor;
    // Which window loaded each file texture, by RmlUi's source.
    std::map<std::string, WindowId> m_sources;
    std::set<std::string> m_failed;
    // Released by RmlUi, and not given back yet.
    std::vector<Render::TextureSlot> m_released;
};
} // namespace Client::Gui
