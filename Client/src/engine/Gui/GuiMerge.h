#pragma once

#include "EngineApi.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

// What a window whose document asks for it (`<body mu-merge="true">`) draws, joined in as few commands as its order
// allows: for the documents with many small things that move every frame (the names and the balloons over the heads),
// where a command each costs more than what it draws. A draw joins the last one of its texture and scissor unless
// something drawn since lies over its place, so every pixel is the one the window draws without it. It needs no
// RmlUi, and joins only RmlUi's own drawing (GuiBlend::Premultiplied).
namespace Client::Gui
{
class ENGINE_API GuiMerge
{
public:
    // One draw: a geometry by its number, which is never another's (so an equal number is an equal geometry), its
    // vertices and indices, alive until DrawInto, and its place on the screen.
    struct Piece
    {
        std::uint64_t geometry = 0;
        std::span<const Render::GuiVertex> vertices;
        std::span<const std::uint32_t> indices;
        // The corners of its vertices' box, from its place.
        glm::vec2 least{};
        glm::vec2 most{};
        glm::vec2 at{};
        std::optional<Render::TextureSlot> texture;
        std::optional<Render::GuiScissor> scissor;
    };

    GuiMerge() = default;
    ~GuiMerge();
    GuiMerge(const GuiMerge&) = delete;
    GuiMerge& operator=(const GuiMerge&) = delete;
    GuiMerge(GuiMerge&&) = delete;
    GuiMerge& operator=(GuiMerge&&) = delete;

    // The window's draws start.
    void Begin();
    void Add(const Piece& piece);
    // What was added since the last call, drawn into `list`. A mesh with the same pieces at the same places as in the
    // last frame is that frame's.
    void DrawInto(Render::GuiDrawList& list);
    // The window's draws end: the meshes that this frame did not need are released.
    void End();
    // Whether `geometry` was added and is still to be drawn.
    [[nodiscard]] bool Holds(std::uint64_t geometry) const;
    // Whether what was added and is still to be drawn has a draw with `texture`.
    [[nodiscard]] bool Uses(Render::TextureSlot texture) const;
    // The list its meshes are in; none without meshes.
    [[nodiscard]] const Render::GuiDrawList* List() const;

private:
    struct Placed
    {
        std::uint64_t geometry = 0;
        glm::vec2 at{};

        friend bool operator==(const Placed&, const Placed&) = default;
    };

    // The pieces of one command, in their order, and the box of them all.
    struct Group
    {
        std::vector<Piece> pieces;
        glm::vec2 least{};
        glm::vec2 most{};
    };

    // A mesh of a frame, with what it was made of.
    struct Kept
    {
        std::vector<Placed> pieces;
        Render::GuiMeshId mesh{};
    };

    [[nodiscard]] static bool LiesOver(const Group& group, const Piece& piece);
    [[nodiscard]] static bool SamePieces(const Kept& kept, const Group& group);
    void Release();

    std::vector<Group> m_groups;
    std::vector<Kept> m_kept;
    // How many of `m_kept` this frame has used.
    std::size_t m_used = 0;
    Render::GuiDrawList* m_list = nullptr;
};
} // namespace Client::Gui
