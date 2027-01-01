#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The files of an install the editor holds (decision 2 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md):
// five per world folder, the server's three text files and the client's Gate.bmd.
namespace Client::Document
{
enum class FileKind : std::uint8_t
{
    Mapping,
    Attributes,
    Objects,
    Heights,
    ServerAttributes,
    Spawns,
    ServerGates,
    ClientGates,
    MonsterTypes,
};

enum class Side : std::uint8_t
{
    Client,
    Server,
};

struct DocumentFile
{
    FileKind kind = FileKind::Mapping;
    // The world folder's number for the five per-world kinds, 0 otherwise.
    std::uint8_t world = 0;

    friend auto operator<=>(const DocumentFile&, const DocumentFile&) = default;
};

[[nodiscard]] Side SideOf(FileKind kind) noexcept;
// "client" or "server".
[[nodiscard]] std::string_view SideName(Side side) noexcept;

// As the original asks for it, inside its data folder: "World1\EncTerrain1.map" (0x6d12e8's format), "Terrain1.att".
[[nodiscard]] std::string OriginalName(DocumentFile file);

// `name` with the slashes of a path that both systems read.
[[nodiscard]] std::string Slashed(std::string name);

// The maps whose world folder is `world` (Maps::WorldFolderNumber), the selection's and the login's left out.
[[nodiscard]] std::vector<std::uint8_t> MapsOf(std::uint8_t world);
} // namespace Client::Document
