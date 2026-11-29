#include "Project/ProjectManifest.h"

#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Document/DocumentFile.h"
#include "Project/InstallReader.h"
#include "Project/ProjectError.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Project
{
namespace
{
using nlohmann::json;

constexpr int IndentSpaces = 2;

ProjectError Corrupt(std::string message)
{
    return {ProjectErrorKind::Corrupt, "project.json: " + std::move(message), {}, {}};
}

json SideOf(const std::filesystem::path& data, const std::vector<ProjectFile>& files, Document::Side side)
{
    json listed = json::object();
    for (const ProjectFile& file : files)
    {
        if (Document::SideOf(file.file.kind) == side)
        {
            listed[file.relative] = file.originalSha256;
        }
    }
    return {{"data", Core::PathText(data)}, {"files", std::move(listed)}};
}

// Each member's type is checked before it is read: nothing here throws.
Core::Expected<std::filesystem::path, ProjectError> ReadSide(const json& manifest, const char* name,
                                                             Document::Side side, std::vector<ProjectFile>& files)
{
    const auto member = manifest.find(name);
    if (member == manifest.end() || !member->is_object())
    {
        return Core::Unexpected(Corrupt(std::string("no \"") + name + "\" object"));
    }
    const auto data = member->find("data");
    const auto listed = member->find("files");
    if (data == member->end() || !data->is_string() || listed == member->end() || !listed->is_object())
    {
        return Core::Unexpected(Corrupt(std::string("\"") + name + "\" needs \"data\" and \"files\""));
    }
    const std::optional<std::filesystem::path> folder = Core::PathFromUtf8(data->get_ref<const std::string&>());
    if (!folder)
    {
        return Core::Unexpected(Corrupt(std::string("\"") + name + ".data\" is not UTF-8"));
    }
    for (const auto& [relative, hash] : listed->items())
    {
        const std::optional<Document::DocumentFile> file = FileNamed(side, relative);
        if (!file || !hash.is_string())
        {
            return Core::Unexpected(Corrupt("\"" + relative + "\" is no file of the install with its SHA-256"));
        }
        files.push_back({*file, relative, hash.get<std::string>()});
    }
    return *folder;
}
} // namespace

std::string WriteManifest(const ProjectManifest& manifest)
{
    const json written{
        {"schema", ManifestSchema},
        {"client", SideOf(manifest.origins.clientData, manifest.files, Document::Side::Client)},
        {"server", SideOf(manifest.origins.serverData, manifest.files, Document::Side::Server)},
    };
    return written.dump(IndentSpaces, ' ', false, json::error_handler_t::replace) + "\n";
}

Core::Expected<ProjectManifest, ProjectError> ReadManifest(std::string_view text)
{
    const json manifest = json::parse(text, nullptr, false);
    if (manifest.is_discarded() || !manifest.is_object())
    {
        return Core::Unexpected(Corrupt("not a JSON object"));
    }
    const auto schema = manifest.find("schema");
    if (schema == manifest.end() || !schema->is_number_integer() || schema->get<long long>() != ManifestSchema)
    {
        return Core::Unexpected(Corrupt("\"schema\" is not " + std::to_string(ManifestSchema)));
    }
    ProjectManifest read;
    auto client = ReadSide(manifest, "client", Document::Side::Client, read.files);
    if (!client.HasValue())
    {
        return Core::Unexpected(client.Error());
    }
    auto server = ReadSide(manifest, "server", Document::Side::Server, read.files);
    if (!server.HasValue())
    {
        return Core::Unexpected(server.Error());
    }
    read.origins = {std::move(client).Value(), std::move(server).Value()};
    std::ranges::sort(read.files, {}, &ProjectFile::file);
    if (std::ranges::adjacent_find(read.files, {}, &ProjectFile::file) != read.files.end())
    {
        return Core::Unexpected(Corrupt("a file is listed twice"));
    }
    return read;
}
} // namespace Client::Project
