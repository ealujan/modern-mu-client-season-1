#pragma once

#include "Assets/WorldModels.h"
#include "Core/Expected.h"
#include "Data/DataError.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// The install's bytes in and out of its models: Project reads and writes the files, this parses and writes them.
namespace Client::Document
{
// A file the originals lack is std::nullopt.
struct WorldBytes
{
    std::uint8_t number = 0;
    std::optional<std::vector<std::byte>> mapping;
    std::optional<std::vector<std::byte>> attributes;
    std::optional<std::vector<std::byte>> objects;
    std::optional<std::vector<std::byte>> heights;
    std::optional<std::vector<std::byte>> serverAttributes;
    std::bitset<Assets::WorldModelCount> models;
};

struct InstallBytes
{
    std::vector<WorldBytes> worlds;
    std::vector<std::byte> spawns;
    std::vector<std::byte> serverGates;
    std::vector<std::byte> clientGates;
    std::vector<std::byte> monsterTypes;
};

struct LoadError
{
    DocumentFile file;
    Data::DataError error = Data::DataError::InvalidData;
};

// The first file that does not read, in the order of InstallBytes.
Core::Expected<DocumentState, LoadError> LoadDocumentState(const InstallBytes& bytes);

// Every file the state holds but Monster.txt, which is read only: each world's present layers, then the spawns and
// both gate files.
[[nodiscard]] std::vector<DocumentFile> PresentFiles(const DocumentState& state);

// A present file other than Monster.txt, which is read only. The .obj's int16 count is its DataError.
Core::Expected<std::vector<std::byte>, Data::DataError> WriteDocumentFile(const DocumentState& state,
                                                                          DocumentFile file);
} // namespace Client::Document
