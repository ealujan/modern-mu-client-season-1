#include "Project/InstallReader.h"

#include "Assets/LorenciaModelFiles.h"
#include "Assets/WorldModels.h"
#include "Core/Ascii.h"
#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Data/DataFile.h"
#include "Data/DataPath.h"
#include "Data/Models/ModelFiles.h"
#include "Document/DocumentFile.h"
#include "Document/LoadDocument.h"
#include "Project/ProjectError.h"
#include "Project/ProjectManifest.h"
#include "ServerData/ServerMaps.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <ios>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Project
{
namespace
{
using Document::DocumentFile;
using Document::FileKind;

constexpr std::uintmax_t MaxFileBytes = 64u * 1024u * 1024u;
constexpr std::uint8_t Lorencia = 1;
constexpr std::array<FileKind, 5> WorldKinds{FileKind::Mapping, FileKind::Attributes, FileKind::Objects,
                                             FileKind::Heights, FileKind::ServerAttributes};

std::string Slashed(std::string name)
{
    std::ranges::replace(name, '\\', '/');
    return name;
}

ProjectError MakeError(ProjectErrorKind kind, const std::filesystem::path& path, std::string message)
{
    return {kind, std::move(message), path, {}};
}

std::optional<std::filesystem::path> Resolve(const std::filesystem::path& folder, std::string_view name,
                                             std::error_code& error)
{
    return Data::ResolveDataPath(folder, name, error);
}

// Of the entries named `part` ignoring ASCII case, the one spelled the same, else the lowest in bytes. On Windows
// ResolveDataPath may keep the requested case, and the project and its export keep the install's.
std::optional<std::filesystem::path> OnDiskEntry(const std::filesystem::path& directory,
                                                 const std::filesystem::path& part, std::error_code& error)
{
    const std::string name = Core::PathText(part);
    std::optional<std::filesystem::path> found;
    std::string foundName;
    std::filesystem::directory_iterator entries(directory, error);
    for (const std::filesystem::directory_iterator end; !error && entries != end; entries.increment(error))
    {
        const std::string entryName = Core::PathText(entries->path().filename());
        if (entryName == name)
        {
            return entries->path();
        }
        if (Core::EqualsIgnoringAsciiCase(entryName, name) && (!found || entryName < foundName))
        {
            found = entries->path();
            foundName = entryName;
        }
    }
    if (error)
    {
        return std::nullopt;
    }
    return found;
}

// Whether the original's model file for slot `k` of `world` is there (WorldModels.h: 0x616ec0's names).
std::bitset<Assets::WorldModelCount> ModelsOf(const std::filesystem::path& clientData, std::uint8_t world)
{
    std::bitset<Assets::WorldModelCount> models;
    std::error_code error;
    if (world == Lorencia)
    {
        for (const Data::Models::ModelFile& model : Assets::LorenciaModelFiles())
        {
            const std::string name = std::string(model.folder) + Data::Models::ModelFileName(model.name, model.number);
            if (model.model < Assets::WorldModelCount && Resolve(clientData, name, error))
            {
                models.set(model.model);
            }
        }
        return models;
    }
    const std::string folder = "Object" + std::to_string(world) + "\\";
    for (std::size_t k = 0; k < Assets::WorldModelCount; ++k)
    {
        if (Resolve(clientData, folder + Data::Models::ModelFileName("Object", static_cast<int>(k) + 1), error))
        {
            models.set(k);
        }
    }
    return models;
}

bool IsRequired(FileKind kind)
{
    return kind == FileKind::Spawns || kind == FileKind::ServerGates || kind == FileKind::ClientGates ||
           kind == FileKind::MonsterTypes;
}

const ProjectFile* HeldEntry(std::span<const ProjectFile> held, DocumentFile file)
{
    const auto entry = std::ranges::find(held, file, &ProjectFile::file);
    return entry == held.end() ? nullptr : &*entry;
}

// std::nullopt when an optional file is absent.
Core::Expected<std::optional<std::vector<std::byte>>, ProjectError> ReadFile(const Origins& origins,
                                                                             const std::filesystem::path& copies,
                                                                             std::span<const ProjectFile> held,
                                                                             DocumentFile file)
{
    if (const ProjectFile* entry = HeldEntry(held, file))
    {
        const std::optional<std::filesystem::path> copy = CopyPath(copies, *entry);
        if (!copy)
        {
            return Core::Unexpected(MakeError(ProjectErrorKind::Corrupt, copies, entry->relative + " is not UTF-8"));
        }
        auto bytes = ReadBytes(*copy);
        if (!bytes.HasValue())
        {
            return Core::Unexpected(bytes.Error());
        }
        return std::optional<std::vector<std::byte>>(std::move(bytes).Value());
    }
    auto found = FindOriginal(origins, file);
    if (!found.HasValue())
    {
        return Core::Unexpected(found.Error());
    }
    const std::filesystem::path& folder = SideFolder(origins, Document::SideOf(file.kind));
    if (!found.Value())
    {
        if (IsRequired(file.kind))
        {
            const std::filesystem::path missing = folder / Slashed(Document::OriginalName(file));
            return Core::Unexpected(MakeError(ProjectErrorKind::NotFound, missing,
                                              Document::OriginalName(file) + " is not in the originals"));
        }
        return std::optional<std::vector<std::byte>>();
    }
    auto bytes = ReadBytes(*PathInside(folder, *found.Value()));
    if (!bytes.HasValue())
    {
        return Core::Unexpected(bytes.Error());
    }
    return std::optional<std::vector<std::byte>>(std::move(bytes).Value());
}
} // namespace

std::span<const std::uint8_t> InstallWorlds()
{
    return ServerData::ServerAttributesNumbers;
}

std::vector<DocumentFile> InstallFiles()
{
    std::vector<DocumentFile> files;
    for (const std::uint8_t world : InstallWorlds())
    {
        for (const FileKind kind : WorldKinds)
        {
            files.push_back({kind, world});
        }
    }
    for (const FileKind kind : {FileKind::Spawns, FileKind::ServerGates, FileKind::ClientGates, FileKind::MonsterTypes})
    {
        files.push_back({kind, 0});
    }
    return files;
}

const std::filesystem::path& SideFolder(const Origins& origins, Document::Side side)
{
    return side == Document::Side::Client ? origins.clientData : origins.serverData;
}

std::optional<DocumentFile> FileNamed(Document::Side side, std::string_view relative)
{
    for (const DocumentFile file : InstallFiles())
    {
        if (Document::SideOf(file.kind) == side &&
            Core::EqualsIgnoringAsciiCase(Slashed(Document::OriginalName(file)), relative))
        {
            return file;
        }
    }
    return std::nullopt;
}

std::optional<std::filesystem::path> PathInside(const std::filesystem::path& folder, std::string_view relative)
{
    const std::optional<std::filesystem::path> path = Core::PathFromUtf8(relative);
    if (!path)
    {
        return std::nullopt;
    }
    return folder / *path;
}

Core::Expected<std::optional<std::string>, ProjectError> FindOriginal(const Origins& origins, DocumentFile file)
{
    const std::filesystem::path& folder = SideFolder(origins, Document::SideOf(file.kind));
    std::error_code error;
    const std::optional<std::filesystem::path> found = Resolve(folder, Document::OriginalName(file), error);
    if (error)
    {
        return Core::Unexpected(
            MakeError(ProjectErrorKind::Io, folder, "cannot read the folder: " + Core::ErrorText(error)));
    }
    if (!found)
    {
        return std::optional<std::string>();
    }
    std::string relative;
    std::filesystem::path current = folder;
    for (const std::filesystem::path& part : found->lexically_relative(folder))
    {
        const std::optional<std::filesystem::path> entry = OnDiskEntry(current, part, error);
        if (error)
        {
            return Core::Unexpected(
                MakeError(ProjectErrorKind::Io, current, "cannot read the folder: " + Core::ErrorText(error)));
        }
        if (!entry)
        {
            return std::optional<std::string>();
        }
        current = *entry;
        relative += (relative.empty() ? "" : "/") + Core::PathText(entry->filename());
    }
    return std::optional<std::string>(relative);
}

Core::Expected<void, ProjectError> CheckOutsideTheOriginals(const Origins& origins, const std::filesystem::path& folder)
{
    const auto partsOf = [](const std::filesystem::path& path)
    {
        std::error_code error;
        const std::filesystem::path canonical = std::filesystem::weakly_canonical(path, error);
        std::vector<std::filesystem::path> parts;
        std::ranges::copy_if(error ? path.lexically_normal() : canonical, std::back_inserter(parts),
                             [](const std::filesystem::path& part) { return !part.empty(); });
        return parts;
    };
    const std::vector<std::filesystem::path> inner = partsOf(folder);
    for (const std::filesystem::path& side : {origins.clientData, origins.serverData})
    {
        const std::vector<std::filesystem::path> outer = partsOf(side);
        if (outer.size() <= inner.size() && std::ranges::equal(outer, inner | std::views::take(outer.size())))
        {
            return Core::Unexpected(
                MakeError(ProjectErrorKind::InsideTheOriginals, folder,
                          Core::PathText(folder) + " is in the originals' folder " + Core::PathText(side)));
        }
    }
    return {};
}

Core::Expected<std::vector<std::byte>, ProjectError> ReadBytes(const std::filesystem::path& file)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
    {
        return Core::Unexpected(MakeError(ProjectErrorKind::NotFound, file, Core::PathText(file) + " is not a file"));
    }
    auto read = Data::ReadDataFile(file, MaxFileBytes);
    if (!read.HasValue())
    {
        return Core::Unexpected(MakeError(
            ProjectErrorKind::Io, file, "cannot read " + Core::PathText(file) + ": " + Core::ErrorText(read.Error())));
    }
    const std::vector<char>& chars = read.Value();
    std::vector<std::byte> bytes(chars.size());
    std::ranges::transform(chars, bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

Core::Expected<void, ProjectError> WriteBytes(const std::filesystem::path& file, std::span<const std::byte> bytes)
{
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error)
    {
        return Core::Unexpected(
            MakeError(ProjectErrorKind::Io, file.parent_path(),
                      "cannot create " + Core::PathText(file.parent_path()) + ": " + Core::ErrorText(error)));
    }
    std::filesystem::path temporary = file;
    temporary += ".muworld-new";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        stream.close();
        if (!stream)
        {
            std::filesystem::remove(temporary, error);
            return Core::Unexpected(
                MakeError(ProjectErrorKind::Io, temporary, "cannot write " + Core::PathText(temporary)));
        }
    }
    std::filesystem::rename(temporary, file, error);
    if (error)
    {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return Core::Unexpected(MakeError(ProjectErrorKind::Io, file,
                                          "cannot replace " + Core::PathText(file) + ": " + Core::ErrorText(error)));
    }
    return {};
}

Core::Expected<Document::InstallBytes, ProjectError>
ReadInstall(const Origins& origins, const std::filesystem::path& copies, std::span<const ProjectFile> held)
{
    Document::InstallBytes install;
    for (const std::uint8_t number : InstallWorlds())
    {
        Document::WorldBytes world;
        world.number = number;
        const std::array<std::optional<std::vector<std::byte>>*, WorldKinds.size()> layers{
            &world.mapping, &world.attributes, &world.objects, &world.heights, &world.serverAttributes};
        for (std::size_t layer = 0; layer < WorldKinds.size(); ++layer)
        {
            auto bytes = ReadFile(origins, copies, held, {WorldKinds[layer], number});
            if (!bytes.HasValue())
            {
                return Core::Unexpected(bytes.Error());
            }
            *layers[layer] = std::move(bytes).Value();
        }
        world.models = ModelsOf(origins.clientData, number);
        install.worlds.push_back(std::move(world));
    }
    const std::array<std::pair<FileKind, std::vector<std::byte>*>, 4> required{{
        {FileKind::Spawns, &install.spawns},
        {FileKind::ServerGates, &install.serverGates},
        {FileKind::ClientGates, &install.clientGates},
        {FileKind::MonsterTypes, &install.monsterTypes},
    }};
    for (const auto& [kind, target] : required)
    {
        auto bytes = ReadFile(origins, copies, held, {kind, 0});
        if (!bytes.HasValue())
        {
            return Core::Unexpected(bytes.Error());
        }
        *target = *std::move(bytes).Value();
    }
    return install;
}

std::optional<std::filesystem::path> CopyPath(const std::filesystem::path& copies, const ProjectFile& file)
{
    const char* side = Document::SideOf(file.file.kind) == Document::Side::Client ? "client" : "server";
    return PathInside(copies / side, file.relative);
}
} // namespace Client::Project
