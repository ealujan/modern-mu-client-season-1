#pragma once

#include "Core/Expected.h"
#include "Data/Textures/Texture.h"
#include "Project/ProjectError.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Client::Project
{
struct Origins;

struct WorldTiles
{
    // Both vectors are indexed by the value in a terrain mapping file.
    std::vector<std::string> paths;
    std::vector<std::optional<Data::Textures::Texture>> textures;
};

[[nodiscard]] Core::Expected<WorldTiles, ProjectError> ReadWorldTiles(const Origins& origins, std::uint8_t world);
} // namespace Client::Project
