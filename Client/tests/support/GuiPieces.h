#pragma once

#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"

#include <cstdint>
#include <optional>
#include <set>
#include <vector>

// What a GUI host drew into a Render::GuiDrawList, kept to be drawn again through a backend's frame (the parity tests).
namespace Client::Tests
{
// A GUI command with its mesh, to draw again into another list.
struct GuiPiece
{
    Render::GuiDrawCommand command;
    std::vector<Render::GuiVertex> vertices;
    std::vector<std::uint32_t> indices;
};

inline std::vector<GuiPiece> PiecesOf(const Render::GuiDrawList& list)
{
    std::vector<GuiPiece> pieces;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        const auto indices = list.Indices(command.mesh);
        pieces.push_back(GuiPiece{.command = command,
                                  .vertices = {vertices.begin(), vertices.end()},
                                  .indices = {indices.begin(), indices.end()}});
    }
    return pieces;
}

// `pieces` drawn at the GUI's point of the frame, their meshes released after it.
inline void DrawAtTheGuisPoint(const std::vector<GuiPiece>& pieces, Render::Frame::SceneCanvas& canvas)
{
    std::vector<Render::GuiMeshId> meshes;
    for (const GuiPiece& piece : pieces)
    {
        Render::GuiDrawCommand command = piece.command;
        command.mesh = canvas.gui.AddMesh(piece.vertices, piece.indices);
        meshes.push_back(command.mesh);
        canvas.gui.Draw(command);
    }
    canvas.flushGui();
    for (const Render::GuiMeshId mesh : meshes)
    {
        canvas.gui.ReleaseMesh(mesh);
    }
}

// The textures the GUI host uploaded to `store` and kept: its art and its texts.
inline std::vector<Data::Textures::LoadedTexture> UploadedTo(const FakeTextureStore& store)
{
    std::vector<Data::Textures::LoadedTexture> textures;
    std::set<std::uint16_t> seen;
    for (const std::uint16_t slot : store.loaded)
    {
        const std::optional<Data::Textures::LoadedTexture> texture = store.Find(Render::TextureSlot{slot});
        if (texture.has_value() && seen.insert(slot).second)
        {
            textures.push_back(*texture);
        }
    }
    return textures;
}
} // namespace Client::Tests
