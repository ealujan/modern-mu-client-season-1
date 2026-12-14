#include "Project/RoundTrip.h"

#include "Core/Ascii.h"
#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Data/DataError.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Project/InstallReader.h"
#include "Project/ProjectError.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/ServerAttributesFile.h"
#include "Tables/GateTableFile.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Client::Project
{
namespace
{
using Bytes = std::vector<std::byte>;
using Rewritten = Core::Expected<Bytes, Data::DataError>;
using Rewrite = Rewritten (*)(std::span<const std::byte>);

constexpr std::uintmax_t ServerAttributesSize = 65'539;

// Reads `bytes` with a reader that returns a pointer or a value and writes them back with `write`.
template <typename Read, typename Write> Rewritten Through(std::span<const std::byte> bytes, Read read, Write write)
{
    auto file = read(bytes);
    if (!file.HasValue())
    {
        return Core::Unexpected(file.Error());
    }
    if constexpr (requires { *file.Value(); })
    {
        return Rewritten(write(*file.Value()));
    }
    else
    {
        return Rewritten(write(file.Value()));
    }
}

Rewritten Mapping(std::span<const std::byte> bytes)
{
    return Through(bytes, Data::Terrain::ReadTerrainMappingFile, Data::Terrain::WriteTerrainMappingFile);
}

Rewritten Attributes(std::span<const std::byte> bytes)
{
    return Through(bytes, Data::Terrain::ReadTerrainAttributesFile, Data::Terrain::WriteTerrainAttributesFile);
}

Rewritten Objects(std::span<const std::byte> bytes)
{
    auto file = Data::Terrain::ReadTerrainObjectsFile(bytes);
    if (!file.HasValue())
    {
        return Core::Unexpected(file.Error());
    }
    return Data::Terrain::WriteTerrainObjectsFile(file.Value());
}

Rewritten Heights(std::span<const std::byte> bytes)
{
    return Through(bytes, Data::Terrain::ReadTerrainHeightsFile, Data::Terrain::WriteTerrainHeightsFile);
}

Rewritten ClientGates(std::span<const std::byte> bytes)
{
    return Through(bytes, Tables::ReadGateTableFile, Tables::WriteGateTableFile);
}

Rewritten ServerAttributes(std::span<const std::byte> bytes)
{
    return Through(bytes, ServerData::ReadServerAttributesFile, ServerData::WriteServerAttributesFile);
}

Rewritten Spawns(std::span<const std::byte> bytes)
{
    return Through(bytes, ServerData::MonsterSetBaseFile::Read,
                   [](const ServerData::MonsterSetBaseFile& file) { return file.Write(); });
}

Rewritten ServerGates(std::span<const std::byte> bytes)
{
    return Through(bytes, ServerData::GateFile::Read, [](const ServerData::GateFile& file) { return file.Write(); });
}

bool StartsWith(std::string_view name, std::string_view prefix)
{
    return name.size() >= prefix.size() && Core::EqualsIgnoringAsciiCase(name.substr(0, prefix.size()), prefix);
}

bool EndsWith(std::string_view name, std::string_view suffix)
{
    return name.size() >= suffix.size() &&
           Core::EqualsIgnoringAsciiCase(name.substr(name.size() - suffix.size()), suffix);
}

// The rewrite of a file of a World* folder, or null for one the editor does not edit.
Rewrite WorldFileRewrite(std::string_view name)
{
    if (Core::EqualsIgnoringAsciiCase(name, "TerrainHeight.OZB"))
    {
        return Heights;
    }
    if (!StartsWith(name, "EncTerrain"))
    {
        return nullptr;
    }
    if (EndsWith(name, ".map"))
    {
        return Mapping;
    }
    if (EndsWith(name, ".att"))
    {
        return Attributes;
    }
    return EndsWith(name, ".obj") ? Objects : nullptr;
}

Rewrite ServerFileRewrite(std::string_view name, std::uintmax_t size)
{
    if (Core::EqualsIgnoringAsciiCase(name, "MonsterSetBase.txt"))
    {
        return Spawns;
    }
    if (Core::EqualsIgnoringAsciiCase(name, "gate.txt"))
    {
        return ServerGates;
    }
    return StartsWith(name, "Terrain") && EndsWith(name, ".att") && size == ServerAttributesSize ? ServerAttributes
                                                                                                 : nullptr;
}

ProjectError NotAFolder(const std::filesystem::path& folder)
{
    return {ProjectErrorKind::NotFound, Core::PathText(folder) + " is not a folder", folder, {}};
}

ProjectError Unlisted(const std::filesystem::path& folder, const std::error_code& error)
{
    return {ProjectErrorKind::Io, "cannot list " + Core::PathText(folder) + ": " + Core::ErrorText(error), folder, {}};
}

struct Candidate
{
    std::string name;
    std::filesystem::path path;
    Rewrite rewrite = nullptr;
};

Core::Expected<std::vector<std::filesystem::directory_entry>, ProjectError>
EntriesOf(const std::filesystem::path& folder)
{
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error))
    {
        return Core::Unexpected(NotAFolder(folder));
    }
    std::vector<std::filesystem::directory_entry> entries;
    for (std::filesystem::directory_iterator entry(folder, error), end; !error && entry != end; entry.increment(error))
    {
        entries.push_back(*entry);
    }
    if (error)
    {
        return Core::Unexpected(Unlisted(folder, error));
    }
    return entries;
}

Core::Expected<void, ProjectError> AddClientFiles(const std::filesystem::path& clientData,
                                                  std::vector<Candidate>& candidates)
{
    auto entries = EntriesOf(clientData);
    if (!entries.HasValue())
    {
        return Core::Unexpected(entries.Error());
    }
    for (const std::filesystem::directory_entry& entry : entries.Value())
    {
        const std::string name = Core::PathText(entry.path().filename());
        std::error_code error;
        if (entry.is_regular_file(error) && Core::EqualsIgnoringAsciiCase(name, "Gate.bmd"))
        {
            candidates.push_back({"client/" + name, entry.path(), ClientGates});
        }
        if (!entry.is_directory(error) || !StartsWith(name, "World"))
        {
            continue;
        }
        auto files = EntriesOf(entry.path());
        if (!files.HasValue())
        {
            return Core::Unexpected(files.Error());
        }
        for (const std::filesystem::directory_entry& file : files.Value())
        {
            const std::string fileName = Core::PathText(file.path().filename());
            const Rewrite rewrite = WorldFileRewrite(fileName);
            if (rewrite != nullptr && file.is_regular_file(error))
            {
                candidates.push_back({"client/" + name + "/" + fileName, file.path(), rewrite});
            }
        }
    }
    return {};
}

Core::Expected<void, ProjectError> AddServerFiles(const std::filesystem::path& serverData,
                                                  std::vector<Candidate>& candidates)
{
    auto entries = EntriesOf(serverData);
    if (!entries.HasValue())
    {
        return Core::Unexpected(entries.Error());
    }
    for (const std::filesystem::directory_entry& entry : entries.Value())
    {
        std::error_code error;
        if (!entry.is_regular_file(error))
        {
            continue;
        }
        const std::string name = Core::PathText(entry.path().filename());
        const std::uintmax_t size = entry.file_size(error);
        const Rewrite rewrite = error ? nullptr : ServerFileRewrite(name, size);
        if (rewrite != nullptr)
        {
            candidates.push_back({"server/" + name, entry.path(), rewrite});
        }
    }
    return {};
}
} // namespace

Core::Expected<RoundTripReport, ProjectError> RoundTripFolders(const std::filesystem::path& clientData,
                                                               const std::optional<std::filesystem::path>& serverData)
{
    std::vector<Candidate> candidates;
    if (auto added = AddClientFiles(clientData, candidates); !added.HasValue())
    {
        return Core::Unexpected(added.Error());
    }
    if (serverData)
    {
        if (auto added = AddServerFiles(*serverData, candidates); !added.HasValue())
        {
            return Core::Unexpected(added.Error());
        }
    }
    std::ranges::sort(candidates, {}, &Candidate::name);
    RoundTripReport report;
    for (const Candidate& candidate : candidates)
    {
        auto bytes = ReadBytes(candidate.path);
        if (!bytes.HasValue())
        {
            return Core::Unexpected(bytes.Error());
        }
        const Rewritten written = candidate.rewrite(bytes.Value());
        if (!written.HasValue())
        {
            report.unreadable.emplace_back(candidate.name, written.Error());
            continue;
        }
        const Bytes& original = bytes.Value();
        const auto differs = std::ranges::mismatch(written.Value(), original).in1;
        if (differs == written.Value().end() && written.Value().size() == original.size())
        {
            report.same.push_back(candidate.name);
        }
        else
        {
            report.different.emplace_back(candidate.name,
                                          static_cast<std::size_t>(std::distance(written.Value().begin(), differs)));
        }
    }
    return report;
}
} // namespace Client::Project
