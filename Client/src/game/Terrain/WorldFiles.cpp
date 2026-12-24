#include "Terrain/WorldFiles.h"

#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Data/DataFile.h"
#include "Data/DataPath.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Terrain
{
namespace
{
// More than any TerrainHeight.OZB (1,080 + 65,536 bytes), EncTerrain.map (196,610) or TerrainLight.OZJ of the lab.
constexpr std::uintmax_t MaxWorldFileBytes = std::uintmax_t{16} * 1024 * 1024;
} // namespace

Core::Expected<std::vector<char>, std::string> ReadWorldFile(const std::filesystem::path& dataRoot,
                                                             const std::string& relative)
{
    std::error_code error;
    const std::optional<std::filesystem::path> path = Data::ResolveDataPath(dataRoot, relative, error);
    if (!path.has_value())
    {
        return Core::Unexpected("Data\\" + relative +
                                (error ? " no se puede buscar: " + Core::ErrorText(error) : " no está"));
    }
    Core::Expected<std::vector<char>, std::error_code> bytes = Data::ReadDataFile(*path, MaxWorldFileBytes);
    if (!bytes.HasValue())
    {
        return Core::Unexpected("Data\\" + relative + " no se puede leer: " + Core::ErrorText(bytes.Error()));
    }
    return std::move(bytes).Value();
}
} // namespace Client::Terrain
