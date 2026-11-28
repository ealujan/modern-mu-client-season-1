#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "Data/Terrain/TerrainGrid.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

// The GameServer's Terrain<N>.att, as AttrLoad (0x4455f0) reads it: a byte it ignores, the width, the height and the
// 65,536 cells, plain. The header and the bytes after the cells are kept as they are.
namespace Client::ServerData
{
inline constexpr std::size_t ServerAttributesHeaderSize = 3;
inline constexpr std::size_t ServerAttributesSize = ServerAttributesHeaderSize + Data::Terrain::TerrainCellCount;
static_assert(ServerAttributesSize == 65'539);

struct ServerAttributesFile
{
    std::array<std::byte, ServerAttributesHeaderSize> header{};
    Data::Terrain::TerrainLayer<std::uint8_t> cells{};
    std::vector<std::byte> tail;
};

// Below ServerAttributesSize bytes: DataError::FileTooShort.
Core::Expected<std::unique_ptr<ServerAttributesFile>, Data::DataError>
ReadServerAttributesFile(std::span<const std::byte> file);

[[nodiscard]] std::vector<std::byte> WriteServerAttributesFile(const ServerAttributesFile& attributes);
} // namespace Client::ServerData
