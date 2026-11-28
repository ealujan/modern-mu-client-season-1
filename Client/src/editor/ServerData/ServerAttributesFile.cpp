#include "ServerData/ServerAttributesFile.h"

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "Data/Terrain/TerrainGrid.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <span>
#include <vector>

namespace Client::ServerData
{
Core::Expected<std::unique_ptr<ServerAttributesFile>, Data::DataError>
ReadServerAttributesFile(std::span<const std::byte> file)
{
    if (file.size() < ServerAttributesSize)
    {
        return Core::Unexpected(Data::DataError::FileTooShort);
    }
    auto attributes = std::make_unique<ServerAttributesFile>();
    std::ranges::copy(file.first(ServerAttributesHeaderSize), attributes->header.begin());
    const std::span<const std::byte> cells = file.subspan(ServerAttributesHeaderSize, Data::Terrain::TerrainCellCount);
    std::ranges::transform(cells, attributes->cells.begin(),
                           [](std::byte cell) { return std::to_integer<std::uint8_t>(cell); });
    const std::span<const std::byte> tail = file.subspan(ServerAttributesSize);
    attributes->tail.assign(tail.begin(), tail.end());
    return attributes;
}

std::vector<std::byte> WriteServerAttributesFile(const ServerAttributesFile& attributes)
{
    std::vector<std::byte> file(attributes.header.begin(), attributes.header.end());
    file.reserve(ServerAttributesSize + attributes.tail.size());
    std::ranges::transform(attributes.cells, std::back_inserter(file),
                           [](std::uint8_t cell) { return std::byte{cell}; });
    file.insert(file.end(), attributes.tail.begin(), attributes.tail.end());
    return file;
}
} // namespace Client::ServerData
